// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// USB mass-storage host (TinyUSB) + FatFs disk I/O glue (core 0).
#include "storage.h"

#include "board.h"
#include "ff.h"
#include "diskio.h"   // needs ff.h first
#include "hardware/gpio.h"
#include "health.h"
#include "pico/stdlib.h"
#include "tusb.h"

#define IO_TIMEOUT_MS      3000
#define OC_TRIP_MS         500      // FLG low this long -> switch VBUS off
#define OC_RETRY_MS        5000

static FATFS fs;
static volatile uint8_t msc_addr;       // 0 = no device
static volatile bool pending_mount, pending_umount;
static bool mounted, changed;
static storage_err_t err;
static volatile bool busy, io_ok;
static uint32_t oc_since_ms, oc_retry_ms;
static bool oc_tripped;

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

void storage_init(void) {
    gpio_init(PIN_VBUS_FLG);
    gpio_set_dir(PIN_VBUS_FLG, GPIO_IN);
    gpio_pull_up(PIN_VBUS_FLG);
    gpio_init(PIN_VBUS_EN);
    gpio_set_dir(PIN_VBUS_EN, GPIO_OUT);
    gpio_put(PIN_VBUS_EN, 1);            // power the USB stick
    tuh_init(BOARD_TUH_RHPORT);
}

bool storage_ready(void) { return mounted; }
storage_err_t storage_error(void) { return err; }
bool storage_overcurrent(void) { return oc_tripped || !gpio_get(PIN_VBUS_FLG); }

bool storage_changed(void) {
    bool c = changed;
    changed = false;
    return c;
}

// AP2171 limits the current itself; if the fault persists, switch the port
// off and retry later instead of cycling in thermal shutdown.
static void overcurrent_service(void) {
    uint32_t now = now_ms();
    if (oc_tripped) {
        if ((int32_t)(now - oc_retry_ms) >= 0) {
            oc_tripped = false;
            oc_since_ms = 0;
            gpio_put(PIN_VBUS_EN, 1);
        }
        return;
    }
    if (gpio_get(PIN_VBUS_FLG)) { oc_since_ms = 0; return; }
    if (!oc_since_ms) oc_since_ms = now ? now : 1;
    else if (now - oc_since_ms > OC_TRIP_MS) {
        gpio_put(PIN_VBUS_EN, 0);
        oc_tripped = true;
        oc_retry_ms = now + OC_RETRY_MS;
        err = STORAGE_ERR_OVERCURRENT;
    }
}

void storage_task(void) {
    tuh_task();
    overcurrent_service();
    if (pending_mount) {
        pending_mount = false;
        uint32_t bs = tuh_msc_get_block_size(msc_addr, 0);
        if (bs != 512) {
            err = STORAGE_ERR_BLOCKSIZE;          // FatFs is built for 512-byte sectors
            mounted = false;
        } else {
            FRESULT r = f_mount(&fs, "0:", 1);
            mounted = r == FR_OK;
            err = mounted ? STORAGE_OK : STORAGE_ERR_NOFS;
        }
        changed = true;
    }
    if (pending_umount) {
        pending_umount = false;
        f_unmount("0:");
        mounted = false;
        changed = true;
    }
}

// ------------------------------------------------------------------ TinyUSB callbacks
void tuh_msc_mount_cb(uint8_t dev_addr) {
    msc_addr = dev_addr;
    pending_mount = true;
}

void tuh_msc_umount_cb(uint8_t dev_addr) {
    (void)dev_addr;
    msc_addr = 0;
    busy = false;
    io_ok = false;
    pending_umount = true;
}

// ------------------------------------------------------------------ FatFs disk I/O
static bool io_done(uint8_t dev_addr, tuh_msc_complete_data_t const *d) {
    (void)dev_addr;
    io_ok = d && d->csw && d->csw->status == MSC_CSW_STATUS_PASSED && d->csw->data_residue == 0;
    busy = false;
    return true;
}

static DRESULT wait_io(void) {
    absolute_time_t until = make_timeout_time_ms(IO_TIMEOUT_MS);
    while (busy) {
        tuh_task();
        health_service();
        if (!msc_addr) return RES_NOTRDY;
        if (time_reached(until)) {
            busy = false;
            return RES_ERROR;
        }
    }
    return io_ok ? RES_OK : RES_ERROR;
}

DSTATUS disk_status(BYTE pdrv) {
    (void)pdrv;
    return msc_addr && tuh_msc_mounted(msc_addr) ? 0 : STA_NODISK;
}

DSTATUS disk_initialize(BYTE pdrv) { return disk_status(pdrv); }

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    (void)pdrv;
    if (!msc_addr) return RES_NOTRDY;
    if (count > 0xFFFF) return RES_PARERR;
    busy = true;
    io_ok = false;
    if (!tuh_msc_read10(msc_addr, 0, buff, (uint32_t)sector, (uint16_t)count, io_done, 0)) {
        busy = false;
        return RES_ERROR;
    }
    return wait_io();
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    (void)pdrv;
    if (!msc_addr) return RES_NOTRDY;
    if (count > 0xFFFF) return RES_PARERR;
    busy = true;
    io_ok = false;
    if (!tuh_msc_write10(msc_addr, 0, buff, (uint32_t)sector, (uint16_t)count, io_done, 0)) {
        busy = false;
        return RES_ERROR;
    }
    return wait_io();
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    (void)pdrv;
    switch (cmd) {
    // Every WRITE(10) above has completed with a good CSW before FatFs gets
    // here.  USB sticks do not expose a volatile write cache to the host, so
    // there is nothing further to flush; safe removal is still "eject first".
    case CTRL_SYNC: return msc_addr ? RES_OK : RES_NOTRDY;
    case GET_SECTOR_COUNT: *(LBA_t *)buff = tuh_msc_get_block_count(msc_addr, 0); return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)buff = (WORD)tuh_msc_get_block_size(msc_addr, 0); return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
    default: return RES_PARERR;
    }
}

DWORD get_fattime(void) {
    return ((DWORD)(2026 - 1980) << 25) | (1u << 21) | (1u << 16);
}

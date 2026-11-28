// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// USB mass-storage host (TinyUSB) + microSD + FatFs disk I/O glue (core 0).
#include "storage.h"

#include "board.h"
#include "ff.h"
#include "diskio.h"   // needs ff.h first
#include "hardware/gpio.h"
#include "health.h"
#include "pico/stdlib.h"
#include "sd.h"
#include "tusb.h"

#define IO_TIMEOUT_MS      3000
#define OC_TRIP_MS         500      // FLG low this long -> switch VBUS off
#define OC_RETRY_MS        5000
#define SD_RETRY_MS        3000     // probe for a card this often while none is mounted

enum { PD_USB = 0, PD_SD = 1 };     // FatFs physical drives = volumes "0:" / "1:"

static FATFS fs_usb, fs_sd;
static volatile uint8_t msc_addr;   // 0 = no device
static volatile bool pending_mount, pending_umount;
static bool usb_mounted, sd_mounted, sd_failed;
static source_t active = SRC_NONE, forced = SRC_NONE;
static bool changed;
static storage_err_t err;
static volatile bool busy, io_ok;
static uint32_t oc_since_ms, oc_retry_ms, sd_retry_ms;
static bool oc_tripped;

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

void storage_init(void) {
    gpio_init(PIN_VBUS_FLG);
    gpio_set_dir(PIN_VBUS_FLG, GPIO_IN);
    gpio_pull_up(PIN_VBUS_FLG);
    gpio_init(PIN_VBUS_EN);
    gpio_set_dir(PIN_VBUS_EN, GPIO_OUT);
    gpio_put(PIN_VBUS_EN, 1);            // power the USB stick
    sd_power_off();
    tuh_init(BOARD_TUH_RHPORT);
}

source_t storage_source(void) { return active; }
bool storage_ready(void) { return active != SRC_NONE; }
const char *storage_root(void) { return active == SRC_USB ? "0:" : active == SRC_SD ? "1:" : NULL; }
const char *storage_source_name(source_t s) { return s == SRC_USB ? "USB" : s == SRC_SD ? "SD" : "-"; }
bool storage_mounted(source_t s) { return s == SRC_USB ? usb_mounted : s == SRC_SD ? sd_mounted : false; }
storage_err_t storage_error(void) { return err; }
bool storage_overcurrent(void) { return oc_tripped || !gpio_get(PIN_VBUS_FLG); }
uint32_t storage_sd_mb(void) { return sd_mounted ? sd_sectors() / 2048 : 0; }

bool storage_changed(void) {
    bool c = changed;
    changed = false;
    return c;
}

bool storage_select(source_t s) {
    if (!storage_mounted(s)) return false;
    forced = s;
    return true;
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

static void usb_service(void) {
    if (pending_mount) {
        pending_mount = false;
        uint32_t bs = tuh_msc_get_block_size(msc_addr, 0);
        if (bs != 512) {
            err = STORAGE_ERR_BLOCKSIZE;          // FatFs is built for 512-byte sectors
            usb_mounted = false;
        } else {
            usb_mounted = f_mount(&fs_usb, "0:", 1) == FR_OK;
            err = usb_mounted ? STORAGE_OK : STORAGE_ERR_NOFS;
        }
    }
    if (pending_umount) {
        pending_umount = false;
        f_unmount("0:");
        usb_mounted = false;
    }
}

static void sd_service(void) {
    if (sd_mounted && sd_failed) {                // card gone or broken: drop it
        f_unmount("1:");
        sd_mounted = false;
        sd_power_off();
        sd_retry_ms = now_ms() + SD_RETRY_MS;
    }
    if (sd_mounted || (int32_t)(now_ms() - sd_retry_ms) < 0) return;
    sd_failed = false;
    if (sd_init()) {
        sd_mounted = f_mount(&fs_sd, "1:", 1) == FR_OK;
        if (!sd_mounted) sd_power_off();          // no FAT/exFAT on the card
    }
    sd_retry_ms = now_ms() + SD_RETRY_MS;
}

void storage_task(void) {
    tuh_task();
    overcurrent_service();
    bool had_usb = usb_mounted, had_sd = sd_mounted;
    usb_service();
    sd_service();
    if (had_usb != usb_mounted || had_sd != sd_mounted) forced = SRC_NONE;   // back to automatic
    source_t want = forced != SRC_NONE && storage_mounted(forced) ? forced
                  : usb_mounted ? SRC_USB : sd_mounted ? SRC_SD : SRC_NONE;
    if (want != active) {
        active = want;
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

// ------------------------------------------------------------------ USB disk I/O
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

static DRESULT usb_rw(BYTE *buff, LBA_t sector, UINT count, bool write) {
    if (!msc_addr) return RES_NOTRDY;
    if (count > 0xFFFF) return RES_PARERR;
    busy = true;
    io_ok = false;
    bool ok = write ? tuh_msc_write10(msc_addr, 0, buff, (uint32_t)sector, (uint16_t)count, io_done, 0)
                    : tuh_msc_read10(msc_addr, 0, buff, (uint32_t)sector, (uint16_t)count, io_done, 0);
    if (!ok) {
        busy = false;
        return RES_ERROR;
    }
    return wait_io();
}

// ------------------------------------------------------------------ FatFs glue
DSTATUS disk_status(BYTE pdrv) {
    if (pdrv == PD_USB) return msc_addr && tuh_msc_mounted(msc_addr) ? 0 : STA_NODISK;
    if (pdrv == PD_SD) return sd_ready() ? 0 : STA_NODISK;
    return STA_NOINIT;
}

DSTATUS disk_initialize(BYTE pdrv) { return disk_status(pdrv); }

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv == PD_USB) return usb_rw(buff, sector, count, false);
    if (pdrv != PD_SD || !sd_ready()) return RES_NOTRDY;
    if (sd_read(buff, (uint32_t)sector, count)) return RES_OK;
    sd_failed = true;
    return RES_ERROR;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv == PD_USB) return usb_rw((BYTE *)buff, sector, count, true);
    if (pdrv != PD_SD || !sd_ready()) return RES_NOTRDY;
    if (sd_write(buff, (uint32_t)sector, count)) return RES_OK;
    sd_failed = true;
    return RES_ERROR;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    bool usb = pdrv == PD_USB;
    if (usb ? !msc_addr : !sd_ready()) return RES_NOTRDY;
    switch (cmd) {
    // every write above completed (USB: good CSW, SD: card no longer busy)
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT:
        *(LBA_t *)buff = usb ? tuh_msc_get_block_count(msc_addr, 0) : sd_sectors();
        return RES_OK;
    case GET_SECTOR_SIZE:
        *(WORD *)buff = usb ? (WORD)tuh_msc_get_block_size(msc_addr, 0) : 512;
        return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
    default: return RES_PARERR;
    }
}

DWORD get_fattime(void) {
    return ((DWORD)(2026 - 1980) << 25) | (1u << 21) | (1u << 16);
}

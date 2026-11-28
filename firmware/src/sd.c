// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// microSD in SPI mode (SD Physical Layer Simplified Specification, ch. 7).
// CLK = SPI1 SCK, CMD = SPI1 TX, DAT0 = SPI1 RX, DAT3 = chip select (GPIO).
// The card is powered through P-FET Q7; while it is off every SD pin is
// left floating so the card is never powered through the MCU pins.
#include "sd.h"

#include "board.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "health.h"
#include "pico/stdlib.h"

#define SD_INIT_HZ   400000
#define SD_FAST_HZ   24000000
#define T_INIT_MS    1000       // ACMD41 loop
#define T_READ_MS    200        // data token
#define T_WRITE_MS   500        // busy after a block

static bool ready;
static bool block_addr;         // SDHC/SDXC: sector addresses, SDSC: byte addresses
static uint32_t sectors;

bool sd_ready(void) { return ready; }
uint32_t sd_sectors(void) { return ready ? sectors : 0; }

// ------------------------------------------------------------------ low level
static inline void cs(bool active) { gpio_put(PIN_SD_DAT3, !active); }

static uint8_t xfer(uint8_t v) {
    uint8_t r;
    spi_write_read_blocking(SD_SPI, &v, &r, 1);
    return r;
}

static void release(void) {
    cs(false);
    xfer(0xFF);                 // one more byte so the card lets go of DAT0
}

static bool wait_ready(uint32_t ms) {
    absolute_time_t until = make_timeout_time_ms(ms);
    do {
        if (xfer(0xFF) == 0xFF) return true;
    } while (!time_reached(until));
    return false;
}

// send a command, return R1 (0xFF on timeout); CS stays asserted
static uint8_t cmd(uint8_t idx, uint32_t arg) {
    if (idx & 0x80) {                         // ACMD = CMD55 + CMD
        uint8_t r = cmd(55, 0);
        release();
        if (r > 1) return r;
        idx &= 0x7F;
    }
    cs(true);
    if (idx != 0 && !wait_ready(500)) return 0xFF;
    uint8_t crc = idx == 0 ? 0x95 : idx == 8 ? 0x87 : 0x01;   // CRC only checked for CMD0/8
    uint8_t f[6] = {(uint8_t)(0x40 | idx), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16),
                    (uint8_t)(arg >> 8), (uint8_t)arg, crc};
    spi_write_blocking(SD_SPI, f, 6);
    if (idx == 12) xfer(0xFF);                // skip the stuff byte after STOP
    uint8_t r = 0xFF;
    for (int i = 0; i < 10 && (r & 0x80); i++) r = xfer(0xFF);
    return r;
}

#define ACMD(n) (0x80 | (n))

static bool rx_block(uint8_t *buf, uint32_t n) {
    absolute_time_t until = make_timeout_time_ms(T_READ_MS);
    uint8_t t;
    do {
        t = xfer(0xFF);
    } while (t == 0xFF && !time_reached(until));
    if (t != 0xFE) return false;              // data start token
    uint8_t ff[64];
    for (int i = 0; i < 64; i++) ff[i] = 0xFF;
    for (uint32_t i = 0; i < n; i += 64)
        spi_write_read_blocking(SD_SPI, ff, buf + i, n - i < 64 ? n - i : 64);
    xfer(0xFF);                               // CRC (not checked)
    xfer(0xFF);
    return true;
}

static bool tx_block(const uint8_t *buf, uint8_t token) {
    if (!wait_ready(T_WRITE_MS)) return false;
    xfer(token);
    if (token == 0xFD) return true;           // stop token: no data
    spi_write_blocking(SD_SPI, buf, 512);
    xfer(0xFF);                               // dummy CRC
    xfer(0xFF);
    return (xfer(0xFF) & 0x1F) == 0x05;       // data accepted
}

// ------------------------------------------------------------------ power
static void pins_float(void) {
    const uint p[] = {PIN_SD_CLK, PIN_SD_CMD, PIN_SD_DAT0, PIN_SD_DAT1, PIN_SD_DAT2, PIN_SD_DAT3};
    for (unsigned i = 0; i < sizeof p / sizeof p[0]; i++) {
        gpio_init(p[i]);
        gpio_set_dir(p[i], GPIO_IN);
        gpio_disable_pulls(p[i]);             // pull-ups are on the switched card rail
    }
}

void sd_power_off(void) {
    ready = false;
    spi_deinit(SD_SPI);
    pins_float();
    gpio_init(PIN_SD_PWR_N);
    gpio_put(PIN_SD_PWR_N, 1);
    gpio_set_dir(PIN_SD_PWR_N, GPIO_OUT);
}

static void power_on(void) {
    sd_power_off();
    sleep_ms(20);                             // card fully discharged
    gpio_put(PIN_SD_PWR_N, 0);
    sleep_ms(10);                             // supply ramp + 1 ms (spec 6.4.1)
    spi_init(SD_SPI, SD_INIT_HZ);
    spi_set_format(SD_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(PIN_SD_CLK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SD_CMD, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SD_DAT0, GPIO_FUNC_SPI);
    gpio_init(PIN_SD_DAT3);
    gpio_set_dir(PIN_SD_DAT3, GPIO_OUT);
    cs(false);
}

// ------------------------------------------------------------------ init
static uint32_t csd_sectors(const uint8_t *csd) {
    if ((csd[0] >> 6) == 1) {                 // CSD v2 (SDHC/SDXC): (C_SIZE + 1) * 512 KiB
        uint32_t c = ((uint32_t)(csd[7] & 0x3F) << 16) | (csd[8] << 8) | csd[9];
        return (c + 1) * 1024;
    }
    // CSD v1 (SDSC)
    uint32_t c = ((uint32_t)(csd[6] & 0x03) << 10) | (csd[7] << 2) | (csd[8] >> 6);
    uint32_t mult = ((csd[9] & 0x03) << 1) | (csd[10] >> 7);
    uint32_t bl = csd[5] & 0x0F;
    return (c + 1) << (mult + 2 + bl - 9);
}

bool sd_init(void) {
    power_on();
    uint8_t ff[10];
    for (int i = 0; i < 10; i++) ff[i] = 0xFF;
    spi_write_blocking(SD_SPI, ff, sizeof ff);   // >= 74 clocks with CS high

    uint8_t r = 0xFF;
    for (int i = 0; i < 10 && r != 0x01; i++) {  // CMD0: go idle (SPI mode)
        r = cmd(0, 0);
        release();
    }
    if (r != 0x01) goto fail;                     // no card

    bool v2 = false;
    r = cmd(8, 0x1AA);                            // CMD8: interface condition
    if (r == 0x01) {
        uint8_t r7[4];
        for (int i = 0; i < 4; i++) r7[i] = xfer(0xFF);
        if (r7[2] != 0x01 || r7[3] != 0xAA) { release(); goto fail; }
        v2 = true;
    }
    release();

    absolute_time_t until = make_timeout_time_ms(T_INIT_MS);
    do {                                          // ACMD41 until the card leaves idle
        r = cmd(ACMD(41), v2 ? 0x40000000u : 0);
        release();
        health_service();
    } while (r == 0x01 && !time_reached(until));
    if (r != 0x00) goto fail;

    block_addr = false;
    if (v2) {
        if (cmd(58, 0) != 0x00) { release(); goto fail; }   // OCR: CCS bit
        uint8_t ocr[4];
        for (int i = 0; i < 4; i++) ocr[i] = xfer(0xFF);
        release();
        block_addr = (ocr[0] & 0x40) != 0;
    }
    if (!block_addr) {
        r = cmd(16, 512);                         // SDSC: 512-byte blocks
        release();
        if (r != 0x00) goto fail;
    }

    uint8_t csd[16];
    bool ok = cmd(9, 0) == 0x00 && rx_block(csd, 16);
    release();
    if (!ok) goto fail;
    sectors = csd_sectors(csd);

    spi_set_baudrate(SD_SPI, SD_FAST_HZ);
    ready = true;
    return true;

fail:
    sd_power_off();
    return false;
}

// ------------------------------------------------------------------ data
bool sd_read(uint8_t *buf, uint32_t sector, uint32_t count) {
    if (!ready || !count) return false;
    uint32_t a = block_addr ? sector : sector * 512;
    bool ok;
    if (count == 1) {
        ok = cmd(17, a) == 0x00 && rx_block(buf, 512);
    } else {
        ok = cmd(18, a) == 0x00;
        for (uint32_t i = 0; ok && i < count; i++) ok = rx_block(buf + i * 512, 512);
        cmd(12, 0);                           // stop transmission
        wait_ready(T_WRITE_MS);
    }
    release();
    return ok;
}

bool sd_write(const uint8_t *buf, uint32_t sector, uint32_t count) {
    if (!ready || !count) return false;
    uint32_t a = block_addr ? sector : sector * 512;
    bool ok;
    if (count == 1) {
        ok = cmd(24, a) == 0x00 && tx_block(buf, 0xFE);
    } else {
        ok = cmd(25, a) == 0x00;
        for (uint32_t i = 0; ok && i < count; i++) ok = tx_block(buf + i * 512, 0xFC);
        tx_block(NULL, 0xFD);                 // stop token
    }
    ok = wait_ready(T_WRITE_MS) && ok;        // card busy while programming
    release();
    return ok;
}

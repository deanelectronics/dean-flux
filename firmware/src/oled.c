// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
#include "oled.h"

#include <string.h>

#include "board.h"
#include "font5x7.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "pico/stdlib.h"

#define ADDR 0x3C
#define I2C_TIMEOUT_US 20000        // a stuck bus must not stall core 0
#define RETRY_MS 3000
static uint8_t fb[4][128];
static bool present;
static uint32_t retry_at_ms;

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

static bool wr(const uint8_t *b, int n) {
    if (i2c_write_timeout_us(OLED_I2C, ADDR, b, (size_t)n, false, I2C_TIMEOUT_US) == n) return true;
    present = false;                 // re-initialised after RETRY_MS (hot-plug, glitch)
    retry_at_ms = now_ms() + RETRY_MS;
    return false;
}

static bool cmd(const uint8_t *c, int n) {
    uint8_t buf[8];
    buf[0] = 0x00;
    memcpy(buf + 1, c, n);
    return wr(buf, n + 1);
}

static bool init_display(void) {
    static const uint8_t init[][3] = {
        {1, 0xAE},       {2, 0xD5, 0x80}, {2, 0xA8, 0x1F}, {2, 0xD3, 0x00}, {1, 0x40},
        {2, 0x8D, 0x14}, {2, 0x20, 0x00}, {1, 0xA1},       {1, 0xC8},       {2, 0xDA, 0x02},
        {2, 0x81, 0x8F}, {2, 0xD9, 0xF1}, {2, 0xDB, 0x40}, {1, 0xA4},       {1, 0xA6},
        {1, 0xAF},
    };
    present = true;
    for (unsigned i = 0; i < sizeof init / sizeof init[0]; i++)
        if (!cmd(&init[i][1], init[i][0])) return false;
    return true;
}

bool oled_init(void) {
    i2c_init(OLED_I2C, 400 * 1000);
    gpio_set_function(PIN_OLED_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_OLED_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_OLED_SDA);
    gpio_pull_up(PIN_OLED_SCL);
    init_display();
    oled_clear();
    oled_flush();
    return present;
}

void oled_clear(void) { memset(fb, 0, sizeof fb); }

// decode one UTF-8 code point (falls back to Latin-1 bytes)
static unsigned next_cp(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    unsigned c = *s++;
    if ((c & 0xE0) == 0xC0 && (*s & 0xC0) == 0x80) c = ((c & 0x1F) << 6) | (*s++ & 0x3F);
    *p = (const char *)s;
    return c;
}

void oled_text(int row, const char *s, bool inv) {
    if (row < 0 || row > 3) return;
    memset(fb[row], inv ? 0xFF : 0, 128);
    for (int col = 0; col < OLED_COLS && *s; col++) {
        unsigned c = next_cp(&s);
        if (c < 32 || c > 255) c = '?';
        const uint8_t *g = font5x7[c - 32];
        for (int x = 0; x < 5; x++) fb[row][col * 6 + x + 1] = inv ? ~g[x] : g[x];
    }
}

void oled_flush(void) {
    if (!present) {
        if ((int32_t)(now_ms() - retry_at_ms) < 0 || !init_display()) return;
    }
    static const uint8_t win[] = {0x21, 0, 127, 0x22, 0, 3};
    cmd(win, 3);
    cmd(win + 3, 3);
    uint8_t buf[129];
    buf[0] = 0x40;
    for (int p = 0; p < 4; p++) {
        memcpy(buf + 1, fb[p], 128);
        if (!wr(buf, sizeof buf)) return;
    }
}

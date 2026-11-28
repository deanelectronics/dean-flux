// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// DeanFlux firmware: floppy drive emulator for the DeanFlux DF1 board (RP2354B).
// core 0: USB host + microSD (FatFs), image cache, front panel, jumpers, watchdog
// core 1: floppy bus engine (floppy.c)
#include <stdio.h>

#include "board.h"
#include "config.h"
#include "drive_logic.h"
#include "floppy.h"
#include "hardware/adc.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/watchdog.h"
#include "health.h"
#include "image.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "psram.h"
#include "storage.h"
#include "ui.h"

#define WATCHDOG_MS 5000            // > the 3 s USB I/O timeout
#define JUMPER_POLL_MS 500

static bool wd_reset;
static uint32_t last_hb;
static floppy_cfg_t file_cfg;       // configuration from DEANFLUX.CFG (or defaults)
static unsigned jumpers = 0xFF;     // last J7 code applied

// ------------------------------------------------------------------ health
void health_init(void) {
    wd_reset = watchdog_enable_caused_reboot();
    adc_init();
    adc_gpio_init(PIN_VSENSE);
    adc_select_input(PIN_VSENSE - 40);          // RP2350B: GPIO40..47 = ADC0..7
    watchdog_enable(WATCHDOG_MS, true);
}

// feed the watchdog only while core 1 is alive
void health_service(void) {
    uint32_t hb = drive.heartbeat;
    if (hb != last_hb) {
        last_hb = hb;
        watchdog_update();
    }
}

bool health_watchdog_reset(void) { return wd_reset; }

float health_5v(void) {
    return adc_read() * (3.3f / 4096.0f) * VSENSE_RATIO;
}

// ------------------------------------------------------------------ jumpers
static void jumpers_init(void) {
    const uint p[] = {PIN_JMP_D0, PIN_JMP_D1, PIN_JMP_M0, PIN_JMP_M1};
    for (unsigned i = 0; i < 4; i++) {
        gpio_init(p[i]);
        gpio_set_dir(p[i], GPIO_IN);
        gpio_pull_up(p[i]);                    // jumper to GND = 1
    }
    sleep_us(100);
}

static unsigned jumpers_sample(void) {
    // bit3 = M1, bit2 = M0, bit1 = D1, bit0 = D0
    return (unsigned)!gpio_get(PIN_JMP_D0) | (unsigned)!gpio_get(PIN_JMP_D1) << 1 |
           (unsigned)!gpio_get(PIN_JMP_M0) << 2 | (unsigned)!gpio_get(PIN_JMP_M1) << 3;
}

static unsigned jumpers_read(void) {
    unsigned a, b;
    do {                                        // same value twice = stable
        a = jumpers_sample();
        sleep_us(50);
        b = jumpers_sample();
    } while (a != b);
    return a;
}

// file configuration + jumper override -> core 1
static void apply_config(void) {
    floppy_cfg_t c = file_cfg;
    drive_apply_jumpers(&c, jumpers);
    floppy_set_config(&c);
}

// ------------------------------------------------------------------ sources
static void source_changed(void) {
    int vol = image_volume();
    source_t now = storage_source();
    if (vol >= 0 && vol != (int)now) {
        if (storage_mounted((source_t)vol)) {
            // the image's source is still there (e.g. a USB stick was plugged
            // in while running from SD): save and eject it cleanly
            if (!image_eject()) ui_message("SAVE FAILED - kept");
        } else {
            image_media_lost();                 // its source vanished
        }
    }
    config_load(&file_cfg, storage_root());     // defaults when no source
    apply_config();
    ui_rescan();
    if (storage_ready()) ui_message(now == SRC_USB ? "Source: USB stick" : "Source: SD card");
}

void app_background(void) {
    health_service();
    storage_task();
    image_poll();
}

// ------------------------------------------------------------------ main
int main(void) {
    // 144 MHz: exact integer PIO dividers for 2 us (DD) and 1 us (HD) cells
    set_sys_clock_khz(144000, true);
    // optional PSRAM on U9: probe before core 1 starts and before USB/UI;
    // the result gates the advanced image formats (formats.c)
    psram_init();

    floppy_init_shared();
    jumpers_init();
    jumpers = jumpers_read();
    config_defaults(&file_cfg, IF_PC);
    apply_config();

    ui_init();
    storage_init();
    multicore_launch_core1(floppy_core1_main);
    health_init();

    uint32_t next_jmp = 0;
    for (;;) {
        health_service();
        storage_task();
        if (storage_changed()) source_changed();
        uint32_t now = to_ms_since_boot(get_absolute_time());
        if ((int32_t)(now - next_jmp) >= 0) {
            next_jmp = now + JUMPER_POLL_MS;
            unsigned j = jumpers_read();
            if (j != jumpers) {
                jumpers = j;
                apply_config();
                ui_message(j >> 2 ? "Jumpers changed" : "Jumpers: use config");
            }
        }
        image_poll();
        ui_task();
    }
}

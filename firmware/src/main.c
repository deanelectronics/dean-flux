// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// DeanFlux firmware: floppy drive emulator for the DeanFlux DF1 board (RP2354B).
// core 0: USB host (TinyUSB MSC + FatFs), image cache, front panel, watchdog
// core 1: floppy bus engine (floppy.c)
#include "config.h"
#include "floppy.h"
#include "hardware/adc.h"
#include "hardware/clocks.h"
#include "hardware/watchdog.h"
#include "board.h"
#include "health.h"
#include "image.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "psram.h"
#include "storage.h"
#include "ui.h"

#define WATCHDOG_MS 5000            // > the 3 s USB I/O timeout

static bool wd_reset;
static uint32_t last_hb;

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

int main(void) {
    // 144 MHz: exact integer PIO dividers for 2 us (DD) and 1 us (HD) cells
    set_sys_clock_khz(144000, true);
    // optional PSRAM on U9: probe before core 1 starts and before USB/UI;
    // the result gates the advanced image formats (formats.c)
    psram_init();

    floppy_init_shared();
    floppy_cfg_t c;
    config_defaults(&c, IF_PC);
    floppy_set_config(&c);

    ui_init();
    storage_init();
    multicore_launch_core1(floppy_core1_main);
    health_init();

    for (;;) {
        health_service();
        storage_task();
        if (storage_changed()) {
            if (storage_ready()) {
                config_load(&c);
                floppy_set_config(&c);
            } else {
                image_media_lost();
            }
            ui_rescan();
        }
        image_poll();
        ui_task();
    }
}

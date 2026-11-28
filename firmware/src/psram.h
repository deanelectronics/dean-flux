// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Optional QSPI PSRAM on U9 (APS6404L / ESP-PSRAM64H, QMI chip select 1 on GPIO47).
//
// psram_init() runs once at boot, before core 1 starts and before anything
// else uses the QMI.  It reads the chip ID, switches the chip to QPI mode,
// maps it at PSRAM_BASE and verifies every address line with a write/read
// test.  Only a chip that passes all steps is enabled; otherwise GPIO47 is
// released and the firmware runs without PSRAM (advanced formats disabled).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PSRAM_BASE         ((volatile uint8_t *)0x11000000u)   // QMI M1, cached
#define PSRAM_BASE_NOCACHE ((volatile uint8_t *)0x15000000u)   // QMI M1, uncached

typedef enum {
    PSRAM_ABSENT = 0,     // no chip answered (normal when U9 is not fitted)
    PSRAM_OK,             // detected, configured and tested
    PSRAM_FAILED,         // a chip answered but failed the memory test
} psram_state_t;

psram_state_t psram_init(void);
psram_state_t psram_state(void);
size_t        psram_size(void);     // bytes, 0 unless PSRAM_OK
uint8_t       psram_eid(void);      // raw EID byte of the chip (diagnostics)

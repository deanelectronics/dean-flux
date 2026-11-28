// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Image format registry and the PSRAM feature gate.
//
// Basic formats (sector images) work on every board.  Advanced formats
// (flux/bitstream images such as HFE or SCP) need the optional PSRAM on U9:
// they are only listed and accepted when psram_init() found a working chip.
#pragma once
#include <stdbool.h>

typedef struct {
    const char *ext;          // lower case, without the dot
    const char *name;
    bool advanced;            // needs PSRAM
    bool implemented;         // handled by this firmware version
} format_t;

const format_t *format_lookup(const char *filename);   // NULL if unknown
bool formats_advanced_enabled(void);                    // PSRAM present and tested
bool format_usable(const char *filename);               // listed in the browser / insertable

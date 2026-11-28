// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
#include "formats.h"

#include <string.h>
#include <strings.h>

#include "psram.h"

static const format_t formats[] = {
    {"adf", "Amiga ADF", false, true},
    {"img", "IBM sector image", false, true},
    {"ima", "IBM sector image", false, true},
    {"st",  "Atari ST sector image", false, true},
    {"dsk", "raw sector image", false, true},
    // advanced formats: gated on PSRAM, decoders not written yet
    {"hfe", "HxC HFE bitstream", true, false},
    {"scp", "SuperCard Pro flux", true, false},
};

const format_t *format_lookup(const char *filename) {
    const char *dot = strrchr(filename, '.');
    if (!dot) return NULL;
    for (unsigned i = 0; i < sizeof formats / sizeof formats[0]; i++)
        if (!strcasecmp(dot + 1, formats[i].ext)) return &formats[i];
    return NULL;
}

bool formats_advanced_enabled(void) { return psram_state() == PSRAM_OK; }

bool format_usable(const char *filename) {
    const format_t *f = format_lookup(filename);
    return f && f->implemented && (!f->advanced || formats_advanced_enabled());
}

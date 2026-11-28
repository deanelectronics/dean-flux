// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Host test of the format registry and the PSRAM feature gate.
//   cc -Wall -Ifirmware/src firmware/test/test_formats.c firmware/src/formats.c -o test_formats
#include <stdio.h>
#include "formats.h"
#include "psram.h"
static psram_state_t st;
psram_state_t psram_state(void) { return st; }
int main(void) {
    const char *f[] = {"GAME.ADF", "dos.img", "x.st", "demo.HFE", "flux.scp", "readme.txt", "noext"};
    int fail = 0;
    for (int s = 0; s < 3; s++) {
        st = (psram_state_t)s;
        for (int i = 0; i < 7; i++) {
            int usable = format_usable(f[i]);
            int expect = i < 3;              /* advanced formats are not implemented yet */
            if (usable != expect) { printf("FAIL state %d %s\n", s, f[i]); fail++; }
        }
        printf("state %d: advanced gate %s\n", s, formats_advanced_enabled() ? "OPEN" : "closed");
    }
    printf(fail ? "FAIL\n" : "formats OK\n");
    return fail;
}

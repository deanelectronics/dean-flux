// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
#include "config.h"

#include <ctype.h>
#include <string.h>
#include <strings.h>

#include "ff.h"

const char *config_iface_name(iface_t i) {
    return i == IF_AMIGA ? "Amiga" : i == IF_SHUGART ? "Shugart" : "PC";
}

void config_defaults(floppy_cfg_t *c, iface_t iface) {
    memset(c, 0, sizeof *c);
    c->iface = iface;
    c->select = SEL_S1;
    switch (iface) {
    case IF_PC:      c->pin2 = PINF_DENS_IN; c->pin34 = PINF_CHG; break;
    case IF_SHUGART: c->pin2 = PINF_CHG;     c->pin34 = PINF_RDY; c->select = SEL_S0; break;
    case IF_AMIGA:   c->pin2 = PINF_CHG;     c->pin34 = PINF_RDY; c->select = SEL_S0; break;
    }
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

static pinfunc_t pinf(const char *v, pinfunc_t def) {
    if (!strcasecmp(v, "nc")) return PINF_NC;
    if (!strcasecmp(v, "chg")) return PINF_CHG;
    if (!strcasecmp(v, "rdy")) return PINF_RDY;
    return def;
}

static bool yes(const char *v) { return !strcasecmp(v, "yes") || !strcmp(v, "1") || !strcasecmp(v, "on"); }

void config_load(floppy_cfg_t *c) {
    config_defaults(c, IF_PC);
    FIL f;
    // DEANFLUX.CFG; GOTEK.CFG (same syntax) is accepted for existing sticks
    if (f_open(&f, "0:/DEANFLUX.CFG", FA_READ) != FR_OK &&
        f_open(&f, "0:/GOTEK.CFG", FA_READ) != FR_OK)
        return;
    char line[96];
    // pass 1: interface (sets defaults), pass 2: overrides
    for (int pass = 0; pass < 2; pass++) {
        f_lseek(&f, 0);
        while (f_gets(line, sizeof line, &f)) {
            char *h = strchr(line, '#');
            if (h) *h = 0;
            char *eq = strchr(line, '=');
            if (!eq) continue;
            *eq = 0;
            char *k = trim(line), *v = trim(eq + 1);
            if (pass == 0) {
                if (!strcasecmp(k, "interface"))
                    config_defaults(c, !strcasecmp(v, "amiga") ? IF_AMIGA
                                       : !strcasecmp(v, "shugart") ? IF_SHUGART : IF_PC);
                continue;
            }
            if (!strcasecmp(k, "select")) {
                c->select = !strcasecmp(v, "s0") ? SEL_S0 : !strcasecmp(v, "s2") ? SEL_S2
                          : !strcasecmp(v, "any") ? SEL_ANY : SEL_S1;
            } else if (!strcasecmp(k, "pin2")) {
                c->pin2 = pinf(v, c->pin2);
            } else if (!strcasecmp(k, "pin34")) {
                c->pin34 = pinf(v, c->pin34);
            } else if (!strcasecmp(k, "index-needs-motor")) {
                c->index_needs_motor = yes(v);
            } else if (!strcasecmp(k, "write-protect")) {
                c->write_protect = yes(v);
            }
        }
    }
    f_close(&f);
}

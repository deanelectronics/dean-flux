// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
#include "config.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "drive_logic.h"
#include "ff.h"

const char *config_iface_name(iface_t i) {
    return i == IF_AMIGA ? "Amiga" : i == IF_SHUGART ? "Shugart" : "PC";
}

void config_defaults(floppy_cfg_t *c, iface_t iface) { drive_cfg_defaults(c, iface); }

const char *config_select_name(const floppy_cfg_t *c) {
    static const char *pc[] = {"DS0", "DS1", "DS2", "DS3", "ANY"};
    static const char *amiga[] = {"DF0", "DF1", "DF2", "DF3", "ANY"};
    return (c->iface == IF_AMIGA ? amiga : pc)[c->select <= SEL_ANY ? c->select : SEL_ANY];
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

void config_load(floppy_cfg_t *c, const char *root) {
    config_defaults(c, IF_PC);
    if (!root) return;
    FIL f;
    char path[24];
    // DEANFLUX.CFG; GOTEK.CFG (same syntax) is accepted for existing sticks
    snprintf(path, sizeof path, "%s/DEANFLUX.CFG", root);
    if (f_open(&f, path, FA_READ) != FR_OK) {
        snprintf(path, sizeof path, "%s/GOTEK.CFG", root);
        if (f_open(&f, path, FA_READ) != FR_OK) return;
    }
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
                          : !strcasecmp(v, "s3") ? SEL_S3 : !strcasecmp(v, "any") ? SEL_ANY : SEL_S1;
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

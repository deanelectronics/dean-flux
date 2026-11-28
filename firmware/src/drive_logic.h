// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Hardware-independent drive logic, shared by the firmware and the host tests:
// interface defaults, the J7 drive-select jumpers and the Amiga drive ID.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "floppy.h"

// Defaults for an interface profile (select line, meaning of pins 2 and 34).
static inline void drive_cfg_defaults(floppy_cfg_t *c, iface_t iface) {
    memset(c, 0, sizeof *c);
    c->iface = iface;
    switch (iface) {
    case IF_PC:      c->select = SEL_S1; c->pin2 = PINF_DENS_IN; c->pin34 = PINF_CHG; break;
    case IF_SHUGART: c->select = SEL_S0; c->pin2 = PINF_CHG;     c->pin34 = PINF_RDY; break;
    case IF_AMIGA:   c->select = SEL_S0; c->pin2 = PINF_CHG;     c->pin34 = PINF_RDY; break;
    }
}

// J7 jumper code: bit3 = M1, bit2 = M0, bit1 = D1, bit0 = D0 (fitted = 1).
//   M1 M0: 00 = leave the configuration (file/defaults) untouched
//          01 = PC, 10 = Shugart, 11 = Amiga (profile defaults)
//   D1 D0: drive number 0..3 -> select line DS0..DS3 (bus pins 10, 12, 14, 6)
// With a machine selected, the file's interface/select/pin2/pin34 are
// replaced; write-protect and index-needs-motor from the file are kept.
// Returns true when the jumpers took over.
static inline bool drive_apply_jumpers(floppy_cfg_t *c, unsigned code) {
    unsigned m = (code >> 2) & 3, d = code & 3;
    if (!m) {
        c->from_jumpers = false;
        return false;
    }
    bool wp = c->write_protect, inm = c->index_needs_motor;
    drive_cfg_defaults(c, m == 1 ? IF_PC : m == 2 ? IF_SHUGART : IF_AMIGA);
    c->select = (selmode_t)d;                    // SEL_S0..SEL_S3
    c->write_protect = wp;
    c->index_needs_motor = inm;
    c->from_jumpers = true;
    return true;
}

// ---- Amiga drive identification ---------------------------------------
// The Amiga reads a 32-bit ID from each drive with the motor off: it turns
// the motor on and off (each latched on a SEL assertion), which resets the
// drive's shift register, then clocks 32 bits out by asserting SEL and
// sampling /RDY (pin 34), MSB first; an asserted /RDY is a 1 bit.
#define AMIGA_ID_DD 0xFFFFFFFFu     // 3.5" double density
#define AMIGA_ID_HD 0xAAAAAAAAu     // 3.5" high density (150 rpm)

typedef struct {
    bool    motor;                  // motor state latched on the last SEL assertion
    uint8_t pos;                    // next ID bit (0 = MSB)
    bool    bit;                    // ID bit presented on /RDY while the motor is off
} amiga_drive_t;

// call on every SEL assertion (Amiga mode) with the MTR line state
static inline void amiga_select(amiga_drive_t *a, bool mtr_on, uint32_t id) {
    bool was_on = a->motor;
    a->motor = mtr_on;
    if (mtr_on) return;
    if (was_on) {                   // motor just switched off: restart the ID
        a->pos = 0;
        return;
    }
    a->bit = (id >> (31 - (a->pos & 31))) & 1;
    a->pos++;
}

// /RDY level (true = asserted) for an Amiga drive
static inline bool amiga_rdy(const amiga_drive_t *a, bool inserted) {
    return a->motor ? inserted : a->bit;
}

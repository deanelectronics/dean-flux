// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Host test of the drive-select jumpers and the Amiga drive ID.
//   cc -Wall -Wextra -Ifirmware/src firmware/test/test_logic.c -o test_logic
#include <stdio.h>

#include "drive_logic.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

// host side of the Amiga ID protocol: motor on, motor off, 32 x (SEL, read RDY)
static uint32_t amiga_read_id(amiga_drive_t *a, uint32_t id, bool inserted) {
    amiga_select(a, true, id);          // SEL with MTR asserted: motor on
    amiga_select(a, false, id);         // SEL with MTR released: motor off, reset
    uint32_t v = 0;
    for (int i = 0; i < 32; i++) {
        amiga_select(a, false, id);
        v = v << 1 | amiga_rdy(a, inserted);
    }
    return v;
}

int main(void) {
    floppy_cfg_t c;

    // no machine jumpers: the configuration stays as loaded
    drive_cfg_defaults(&c, IF_SHUGART);
    c.select = SEL_S2;
    c.write_protect = true;
    CHECK(!drive_apply_jumpers(&c, 0x3) && c.iface == IF_SHUGART && c.select == SEL_S2 && !c.from_jumpers,
          "M=00 must not change the config");

    // every machine/drive combination
    const iface_t m[] = {IF_PC, IF_SHUGART, IF_AMIGA};
    for (unsigned mm = 1; mm <= 3; mm++)
        for (unsigned d = 0; d < 4; d++) {
            drive_cfg_defaults(&c, IF_PC);
            c.write_protect = true;
            c.index_needs_motor = true;
            bool r = drive_apply_jumpers(&c, mm << 2 | d);
            CHECK(r && c.from_jumpers, "code %u%u not applied", mm, d);
            CHECK(c.iface == m[mm - 1], "code %u%u wrong interface", mm, d);
            CHECK(c.select == (selmode_t)d, "code %u%u wrong select", mm, d);
            CHECK(c.write_protect && c.index_needs_motor, "code %u%u lost file settings", mm, d);
            if (m[mm - 1] == IF_PC) CHECK(c.pin34 == PINF_CHG && c.pin2 == PINF_DENS_IN, "PC pins");
            else CHECK(c.pin34 == PINF_RDY && c.pin2 == PINF_CHG, "Shugart/Amiga pins");
        }

    // Amiga drive ID
    amiga_drive_t a = {0};
    CHECK(amiga_read_id(&a, AMIGA_ID_DD, true) == AMIGA_ID_DD, "DD id");
    CHECK(amiga_read_id(&a, AMIGA_ID_HD, true) == AMIGA_ID_HD, "HD id");
    CHECK(amiga_read_id(&a, AMIGA_ID_DD, false) == AMIGA_ID_DD, "DD id without a disk");
    // a second read restarts at the MSB
    CHECK(amiga_read_id(&a, AMIGA_ID_HD, true) == AMIGA_ID_HD, "repeated HD id");
    // motor on: RDY means "disk spinning"
    amiga_select(&a, true, AMIGA_ID_DD);
    CHECK(amiga_rdy(&a, true) && !amiga_rdy(&a, false), "RDY with motor on");

    printf(fails ? "FAILURES: %d\n" : "logic OK\n", fails);
    return fails != 0;
}

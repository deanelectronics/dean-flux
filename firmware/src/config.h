// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// DEANFLUX.CFG on the USB stick root (GOTEK.CFG accepted as fallback),
// simple "key = value" lines:
//   interface = pc | shugart | amiga      (default pc)
//   select    = s0 | s1 | s2 | s3 | any   (default s1 for PC, s0 for Shugart/Amiga)
// The J7 jumpers override interface and select when a machine is set there.
//   pin2      = nc | chg | rdy            (default by interface)
//   pin34     = nc | chg | rdy            (default by interface)
//   index-needs-motor = yes | no          (default no)
//   write-protect = yes | no              (default no)
#pragma once
#include "floppy.h"

void config_defaults(floppy_cfg_t *c, iface_t iface);
void config_load(floppy_cfg_t *c, const char *root);  // <root>/DEANFLUX.CFG (or GOTEK.CFG)
const char *config_iface_name(iface_t i);
const char *config_select_name(const floppy_cfg_t *c); // "DS1", "DF0", ...

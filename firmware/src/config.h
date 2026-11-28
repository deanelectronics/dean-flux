// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// DEANFLUX.CFG on the USB stick root (GOTEK.CFG accepted as fallback),
// simple "key = value" lines:
//   interface = pc | shugart | amiga      (default pc)
//   select    = s0 | s1 | s2 | any        (default s1: PC twisted cable / drive at end)
//   pin2      = nc | chg | rdy            (default by interface)
//   pin34     = nc | chg | rdy            (default by interface)
//   index-needs-motor = yes | no          (default no)
//   write-protect = yes | no              (default no)
#pragma once
#include "floppy.h"

void config_defaults(floppy_cfg_t *c, iface_t iface);
void config_load(floppy_cfg_t *c);          // reads 0:/DEANFLUX.CFG (or GOTEK.CFG) if present
const char *config_iface_name(iface_t i);

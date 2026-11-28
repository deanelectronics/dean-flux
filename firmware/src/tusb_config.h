// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// TinyUSB configuration: host only, one mass-storage device on the native port
#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

#ifndef CFG_TUSB_MCU
#error CFG_TUSB_MCU must be defined
#endif

#define CFG_TUSB_OS             OPT_OS_PICO
#define CFG_TUSB_DEBUG          0
#define CFG_TUSB_RHPORT0_MODE   OPT_MODE_HOST

#define CFG_TUH_ENABLED         1
#define BOARD_TUH_RHPORT        0
#define CFG_TUH_MAX_SPEED       OPT_MODE_FULL_SPEED
#define CFG_TUH_ENUMERATION_BUFSIZE 256
#define CFG_TUH_HUB             1      // allow a stick behind a small hub
#define CFG_TUH_DEVICE_MAX      (CFG_TUH_HUB ? 4 : 1)
#define CFG_TUH_MSC             1
#define CFG_TUH_MSC_MAXLUN      1

#define CFG_TUH_MEM_SECTION
#define CFG_TUH_MEM_ALIGN       __attribute__((aligned(4)))

#endif

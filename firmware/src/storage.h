// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Image sources (core 0): USB stick (TinyUSB MSC, FatFs volume "0:") and the
// internal microSD card (volume "1:").  The active source is the USB stick
// when one is mounted, otherwise the SD card; the menu can pick the other one
// while both are present (until a source appears or disappears).
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { SRC_NONE = -1, SRC_USB = 0, SRC_SD = 1 } source_t;

typedef enum {
    STORAGE_OK = 0,
    STORAGE_ERR_NOFS,        // no FAT/exFAT volume
    STORAGE_ERR_BLOCKSIZE,   // logical sector size is not 512 bytes
    STORAGE_ERR_OVERCURRENT, // port switched off after a persistent overcurrent
} storage_err_t;

void          storage_init(void);
void          storage_task(void);         // call often from the main loop
bool          storage_changed(void);      // true once after the active source changed
source_t      storage_source(void);       // active source
bool          storage_ready(void);        // an active source exists
const char   *storage_root(void);         // "0:" / "1:" of the active source, NULL if none
const char   *storage_source_name(source_t s);   // "USB" / "SD"
bool          storage_mounted(source_t s);
bool          storage_select(source_t s); // menu: browse the other source
uint32_t      storage_sd_mb(void);        // SD card size in MiB (0 if none)
bool          storage_overcurrent(void);
storage_err_t storage_error(void);        // USB stick problem

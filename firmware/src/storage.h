// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// USB mass-storage host + FatFs (core 0)
#pragma once
#include <stdbool.h>

typedef enum {
    STORAGE_OK = 0,
    STORAGE_ERR_NOFS,        // no FAT/exFAT volume
    STORAGE_ERR_BLOCKSIZE,   // logical sector size is not 512 bytes
    STORAGE_ERR_OVERCURRENT, // port switched off after a persistent overcurrent
} storage_err_t;

void storage_init(void);
void storage_task(void);        // call often from the main loop
bool storage_ready(void);       // a FAT volume is mounted
bool storage_changed(void);     // true once after mount/unmount
bool storage_overcurrent(void);
storage_err_t storage_error(void);

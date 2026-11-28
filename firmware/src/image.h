// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Disk image access + cylinder cache management (core 0).
#pragma once
#include <stdbool.h>
#include <stdint.h>

bool        image_insert(const char *path);   // false if unsupported / open failed
bool        image_eject(void);                // false if unsaved data could not be written
void        image_media_lost(void);           // USB stick vanished: drop the image
void        image_poll(void);                 // load requested cylinders, flush writes
bool        image_is_inserted(void);
int         image_volume(void);               // 0 = USB, 1 = SD, -1 = none
bool        image_flush(void);                // write back now; false on error
const char *image_name(void);
const char *image_desc(void);                 // e.g. "IBM 720K", "Amiga 880K RO"
bool        image_has_dirty(void);
uint32_t    image_flush_errors(void);         // failed write-backs (data kept, retried)
uint32_t    image_load_errors(void);          // failed cylinder reads (retried)
uint32_t    image_lost(void);                 // cylinders lost by USB removal

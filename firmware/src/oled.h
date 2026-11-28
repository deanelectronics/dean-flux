// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// SSD1306 128x32 (0.91") / 128x64 (0.96") over I2C, 5x7 text (Latin-1).
#pragma once
#include <stdbool.h>

#define OLED_COLS 21
bool oled_init(void);                                  // false if no display found
void oled_clear(void);
void oled_text(int row, const char *s, bool invert);   // row 0..3, UTF-8 or Latin-1
void oled_flush(void);

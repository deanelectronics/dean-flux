// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Front panel: rotary encoder + OLED.  TURN = move, PUSH = OK, HOLD = menu/back.
#pragma once
void ui_init(void);
void ui_task(void);
void ui_rescan(void);           // re-read the image list (after a source change)
void ui_message(const char *m); // short message on the bottom line

// provided by main.c: keeps USB, the image cache and the watchdog serviced
// during long front-panel operations (copying)
void app_background(void);

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Front panel: rotary encoder + OLED.  Turn = browse images, press = insert,
// long press (>1 s) = eject.
#pragma once
void ui_init(void);
void ui_task(void);
void ui_rescan(void);       // re-read the image list (after USB mount)

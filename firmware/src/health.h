// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Watchdog + system health (core 0).  health_service() feeds the watchdog
// only while core 1 keeps making progress; call it from every loop that may
// wait for a long time on core 0.
#pragma once
#include <stdbool.h>
#include <stdint.h>

void     health_init(void);
void     health_service(void);
bool     health_watchdog_reset(void);   // last reset was caused by the watchdog
float    health_5v(void);               // floppy +5V, volts (ADC, VSENSE divider)

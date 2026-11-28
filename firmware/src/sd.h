// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// microSD card on J8 in SPI mode (SPI1).  The socket has no card-detect
// switch: presence is found by trying to initialise the card.
#pragma once
#include <stdbool.h>
#include <stdint.h>

bool     sd_init(void);                 // power up + initialise; false if no usable card
void     sd_power_off(void);            // release the bus and switch the card off
bool     sd_ready(void);
uint32_t sd_sectors(void);              // capacity in 512-byte sectors
bool     sd_read(uint8_t *buf, uint32_t sector, uint32_t count);
bool     sd_write(const uint8_t *buf, uint32_t sector, uint32_t count);

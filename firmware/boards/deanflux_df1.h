// Board definition for the DeanFlux DF1 PCB (RP2354B: RP2350B die + 2 MB in-package flash)
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
#ifndef _BOARDS_DEANFLUX_DF1_H
#define _BOARDS_DEANFLUX_DF1_H

pico_board_cmake_set(PICO_PLATFORM, rp2350)

#define DEANFLUX_DF1_REV_A
#define PICO_RP2350A 0                 // 80-pin "B" package, 48 GPIO

// No debug UART is wired; I2C1 is the OLED (see src/board.h)
#ifndef PICO_DEFAULT_I2C
#define PICO_DEFAULT_I2C 1
#endif
#ifndef PICO_DEFAULT_I2C_SDA_PIN
#define PICO_DEFAULT_I2C_SDA_PIN 34
#endif
#ifndef PICO_DEFAULT_I2C_SCL_PIN
#define PICO_DEFAULT_I2C_SCL_PIN 35
#endif
#ifndef PICO_DEFAULT_LED_PIN
#define PICO_DEFAULT_LED_PIN 39
#endif

#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1
#ifndef PICO_FLASH_SPI_CLKDIV
#define PICO_FLASH_SPI_CLKDIV 2
#endif
pico_board_cmake_set_default(PICO_FLASH_SIZE_BYTES, (2 * 1024 * 1024))
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (2 * 1024 * 1024)
#endif

// 12 MHz ABM8-272-T3 crystal, slow start-up margin
#ifndef PICO_XOSC_STARTUP_DELAY_MULTIPLIER
#define PICO_XOSC_STARTUP_DELAY_MULTIPLIER 64
#endif

pico_board_cmake_set_default(PICO_RP2350_A2_SUPPORTED, 1)
#ifndef PICO_RP2350_A2_SUPPORTED
#define PICO_RP2350_A2_SUPPORTED 1
#endif

#endif

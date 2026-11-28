// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Pin map for the DeanFlux DF1 PCB rev A (must match hardware/gen/design.py)
#pragma once

// ---- floppy bus, MCU side.  All inputs pass through SN74LVC14 (inverting):
//      MCU reads 1 when the bus line is ASSERTED (low).
//      Outputs drive BSS138 open-drain FETs: MCU writes 1 to ASSERT (pull low).
#define PIN_PIN2_IN     4   // bus pin 2  (DENSEL on PC hosts)
#define PIN_PIN2_OUT    5   // bus pin 2  (DSKCHG on Shugart/Amiga)
#define PIN_INDEX       6   // bus pin 8
#define PIN_SEL0        7   // bus pin 10
#define PIN_SEL1        8   // bus pin 12
#define PIN_SEL2        9   // bus pin 14
#define PIN_MOTOR      10   // bus pin 16
#define PIN_DIR        11   // bus pin 18
#define PIN_STEP       12   // bus pin 20
#define PIN_WDATA      13   // bus pin 22
#define PIN_WGATE      14   // bus pin 24
#define PIN_TRK00      15   // bus pin 26
#define PIN_WPT        16   // bus pin 28
#define PIN_RDATA      17   // bus pin 30
#define PIN_SIDE       18   // bus pin 32
#define PIN_PIN34      19   // bus pin 34  (DSKCHG on PC, RDY on Shugart/Amiga)
#define PIN_SEL3       22   // bus pin 6   (DS3), spare LVC14 gate

// ---- USB host VBUS switch (AP2171)
#define PIN_VBUS_EN     0
#define PIN_VBUS_FLG    1   // active low over-current flag

// ---- front panel
#define PIN_OLED_SDA   34   // I2C1
#define PIN_OLED_SCL   35
#define OLED_I2C       i2c1
#define PIN_ROT_A      36   // Bourns PEC09 on the PCB, 10k pull-up + RC filter
#define PIN_ROT_B      37
#define PIN_ROT_SW     38
// PEC09-2320F-S0015: 30 detents / 15 pulses -> 2 quadrature transitions per click
#define ENC_TRANSITIONS_PER_DETENT 2
#define ENC_REVERSE    0    // set to 1 if turning clockwise moves the list backwards

#define PIN_LED        39
#define PIN_VSENSE     40   // ADC0: 5V * 47k/147k
#define PIN_PSRAM_CS   47   // optional PSRAM (QMI CS1), not fitted by default

// ---- drive-select jumpers J7 (rear edge): jumper fitted = pin at 0 V = bit 1
#define PIN_JMP_D0      2
#define PIN_JMP_D1      3
#define PIN_JMP_M0     20
#define PIN_JMP_M1     21

// ---- debug UART on the TX/RX test pads (not enabled by default)
#define PIN_DBG_TX     24   // UART1
#define PIN_DBG_RX     25

// ---- microSD (J8): SPI1 now, DAT0..3 consecutive for a later PIO SDIO driver
#define SD_SPI         spi1
#define PIN_SD_CLK     26   // SPI1 SCK (22R series)
#define PIN_SD_CMD     27   // SPI1 TX  (MOSI)
#define PIN_SD_DAT0    28   // SPI1 RX  (MISO)
#define PIN_SD_DAT1    29
#define PIN_SD_DAT2    30
#define PIN_SD_DAT3    31   // chip select in SPI mode
#define PIN_SD_PWR_N   32   // card power, active low (P-FET Q7)

#define VSENSE_RATIO   (147.0f / 47.0f)

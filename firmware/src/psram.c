// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// QSPI PSRAM detection and setup on QMI chip select 1 (see psram.h).
//
// The sequence follows the APS6404L datasheet and the RP2350 QMI chapter:
// direct mode -> exit QPI (0xF5, harmless if already in SPI mode) -> read ID
// (0x9F: MFID, KGD, EID) -> reset enable/reset (0x66/0x99) -> enter QPI
// (0x35) -> memory window M1 with quad fast read (0xEB, 6 dummy clocks) and
// quad write (0x38).  The whole firmware runs from RAM (copy_to_ram), so
// taking the QMI into direct mode does not disturb code execution; the
// functions are still kept out of flash explicitly.
#include "psram.h"

#include "board.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/structs/qmi.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/sync.h"
#include "pico/platform.h"

#define PSRAM_KGD_PASS   0x5D          // "known good die" byte of AP Memory / Espressif PSRAM
#define PSRAM_MAX_HZ     133000000     // APS6404L quad read limit
#define DIRECT_CLKDIV    30            // slow, safe clock for the ID commands

static psram_state_t state;
static size_t size_bytes;
static uint8_t eid_byte;

psram_state_t psram_state(void) { return state; }
size_t psram_size(void) { return state == PSRAM_OK ? size_bytes : 0; }
uint8_t psram_eid(void) { return eid_byte; }

static inline void wait_idle(void) {
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) tight_loop_contents();
}

// one command byte on CS1 in direct mode (quad = send on all four lines)
static void __no_inline_not_in_flash_func(direct_cmd)(uint8_t cmd, bool quad) {
    qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
    qmi_hw->direct_tx = (quad ? QMI_DIRECT_TX_OE_BITS |
                                QMI_DIRECT_TX_IWIDTH_VALUE_Q << QMI_DIRECT_TX_IWIDTH_LSB : 0) | cmd;
    wait_idle();
    (void)qmi_hw->direct_rx;
    qmi_hw->direct_csr &= ~QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
    for (int i = 0; i < 20; i++) __asm volatile("nop");   // CS high time
}

// returns the size in bytes, 0 if no PSRAM answered with a valid ID
static size_t __no_inline_not_in_flash_func(read_id)(void) {
    qmi_hw->direct_csr = DIRECT_CLKDIV << QMI_DIRECT_CSR_CLKDIV_LSB | QMI_DIRECT_CSR_EN_BITS;
    wait_idle();                       // cool-down of the last XIP access
    direct_cmd(0xF5, true);            // exit QPI mode (if a previous boot entered it)

    qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
    uint8_t kgd = 0, eid = 0;
    // 0x9F, 3 address bytes, then MFID, KGD, EID
    for (int i = 0; i < 7; i++) {
        qmi_hw->direct_tx = i == 0 ? 0x9F : 0xFF;
        while (!(qmi_hw->direct_csr & QMI_DIRECT_CSR_TXEMPTY_BITS)) tight_loop_contents();
        wait_idle();
        uint8_t v = (uint8_t)qmi_hw->direct_rx;
        if (i == 5) kgd = v;
        if (i == 6) eid = v;
    }
    qmi_hw->direct_csr &= ~(QMI_DIRECT_CSR_ASSERT_CS1N_BITS | QMI_DIRECT_CSR_EN_BITS);

    eid_byte = eid;
    if (kgd != PSRAM_KGD_PASS) return 0;
    // EID[7:5] density: 0 = 16 Mbit, 1 = 32 Mbit, 2 = 64 Mbit (0x26 is a 64 Mbit part too)
    switch (eid >> 5) {
    case 0: return 2u << 20;
    case 1: return 4u << 20;
    default: return 8u << 20;
    }
}

static void __no_inline_not_in_flash_func(configure)(void) {
    qmi_hw->direct_csr = DIRECT_CLKDIV << QMI_DIRECT_CSR_CLKDIV_LSB | QMI_DIRECT_CSR_EN_BITS;
    wait_idle();
    direct_cmd(0x66, false);           // reset enable
    direct_cmd(0x99, false);           // reset
    direct_cmd(0x35, false);           // enter QPI mode
    qmi_hw->direct_csr &= ~(QMI_DIRECT_CSR_ASSERT_CS1N_BITS | QMI_DIRECT_CSR_EN_BITS);

    // timing from the system clock (144 MHz -> divider 2 = 72 MHz)
    uint32_t sys_hz = clock_get_hz(clk_sys);
    uint32_t div = (sys_hz + PSRAM_MAX_HZ - 1) / PSRAM_MAX_HZ;
    if (div == 1 && sys_hz > 100000000) div = 2;
    uint32_t rxdelay = div + (sys_hz / div > 100000000 ? 1 : 0);
    uint64_t period_fs = 1000000000000000ull / sys_hz;
    uint32_t max_select = (uint32_t)((125ull * 1000000) / period_fs);   // tCEM 8 us, in 64-clock units
    uint32_t min_deselect = (uint32_t)((18ull * 1000000 + period_fs - 1) / period_fs) - (div + 1) / 2;
    qmi_hw->m[1].timing = 1u << QMI_M1_TIMING_COOLDOWN_LSB |
                          QMI_M1_TIMING_PAGEBREAK_VALUE_1024 << QMI_M1_TIMING_PAGEBREAK_LSB |
                          max_select << QMI_M1_TIMING_MAX_SELECT_LSB |
                          min_deselect << QMI_M1_TIMING_MIN_DESELECT_LSB |
                          rxdelay << QMI_M1_TIMING_RXDELAY_LSB |
                          div << QMI_M1_TIMING_CLKDIV_LSB;
    qmi_hw->m[1].rfmt = QMI_M1_RFMT_PREFIX_WIDTH_VALUE_Q << QMI_M1_RFMT_PREFIX_WIDTH_LSB |
                        QMI_M1_RFMT_ADDR_WIDTH_VALUE_Q << QMI_M1_RFMT_ADDR_WIDTH_LSB |
                        QMI_M1_RFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M1_RFMT_SUFFIX_WIDTH_LSB |
                        QMI_M1_RFMT_DUMMY_WIDTH_VALUE_Q << QMI_M1_RFMT_DUMMY_WIDTH_LSB |
                        QMI_M1_RFMT_DUMMY_LEN_VALUE_24 << QMI_M1_RFMT_DUMMY_LEN_LSB |
                        QMI_M1_RFMT_DATA_WIDTH_VALUE_Q << QMI_M1_RFMT_DATA_WIDTH_LSB |
                        QMI_M1_RFMT_PREFIX_LEN_VALUE_8 << QMI_M1_RFMT_PREFIX_LEN_LSB |
                        QMI_M1_RFMT_SUFFIX_LEN_VALUE_NONE << QMI_M1_RFMT_SUFFIX_LEN_LSB;
    qmi_hw->m[1].rcmd = 0xEBu << QMI_M1_RCMD_PREFIX_LSB;
    qmi_hw->m[1].wfmt = QMI_M1_WFMT_PREFIX_WIDTH_VALUE_Q << QMI_M1_WFMT_PREFIX_WIDTH_LSB |
                        QMI_M1_WFMT_ADDR_WIDTH_VALUE_Q << QMI_M1_WFMT_ADDR_WIDTH_LSB |
                        QMI_M1_WFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M1_WFMT_SUFFIX_WIDTH_LSB |
                        QMI_M1_WFMT_DUMMY_WIDTH_VALUE_Q << QMI_M1_WFMT_DUMMY_WIDTH_LSB |
                        QMI_M1_WFMT_DUMMY_LEN_VALUE_NONE << QMI_M1_WFMT_DUMMY_LEN_LSB |
                        QMI_M1_WFMT_DATA_WIDTH_VALUE_Q << QMI_M1_WFMT_DATA_WIDTH_LSB |
                        QMI_M1_WFMT_PREFIX_LEN_VALUE_8 << QMI_M1_WFMT_PREFIX_LEN_LSB |
                        QMI_M1_WFMT_SUFFIX_LEN_VALUE_NONE << QMI_M1_WFMT_SUFFIX_LEN_LSB;
    qmi_hw->m[1].wcmd = 0x38u << QMI_M1_WCMD_PREFIX_LSB;
}

// walking-address test through the uncached window: catches open/shorted
// data and address lines and a wrong size (address wrap-around)
static bool memtest(size_t size) {
    volatile uint32_t *m = (volatile uint32_t *)PSRAM_BASE_NOCACHE;
    size_t words = size / 4;
    uint32_t pat = 0x5A3C96E1u;
    m[0] = ~pat;
    for (size_t off = 1; off < words; off <<= 1) m[off] = pat ^ (uint32_t)off;
    if (m[0] != ~pat) return false;
    for (size_t off = 1; off < words; off <<= 1)
        if (m[off] != (pat ^ (uint32_t)off)) return false;
    // all data bits, both polarities
    for (uint32_t v = 1; v; v <<= 1) {
        m[words / 3] = v;
        m[words / 3 + 1] = ~v;
        if (m[words / 3] != v || m[words / 3 + 1] != ~v) return false;
    }
    return true;
}

psram_state_t psram_init(void) {
    gpio_set_function(PIN_PSRAM_CS, GPIO_FUNC_XIP_CS1);
    uint32_t irq = save_and_disable_interrupts();
    size_t sz = read_id();
    if (sz) configure();
    restore_interrupts(irq);

    if (!sz) {
        state = PSRAM_ABSENT;
    } else {
        hw_set_bits(&xip_ctrl_hw->ctrl, XIP_CTRL_WRITABLE_M1_BITS);
        state = memtest(sz) ? PSRAM_OK : PSRAM_FAILED;
        if (state != PSRAM_OK) hw_clear_bits(&xip_ctrl_hw->ctrl, XIP_CTRL_WRITABLE_M1_BITS);
    }
    size_bytes = state == PSRAM_OK ? sz : 0;
    if (state != PSRAM_OK) gpio_set_function(PIN_PSRAM_CS, GPIO_FUNC_NULL);
    return state;
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "board.h"
#include "config.h"
#include "ff.h"
#include "floppy.h"
#include "formats.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "health.h"
#include "image.h"
#include "oled.h"
#include "pico/stdlib.h"
#include "psram.h"
#include "storage.h"

#define MAX_FILES 200
#define NAME_LEN  64
#define DEBOUNCE_MS 25
#define LONG_PRESS_MS 1000

static char files[MAX_FILES][NAME_LEN];
static int nfiles, cursor, skipped;
static volatile int enc_count;
static volatile uint8_t enc_state;
static bool browsing;
static uint32_t last_input_ms, last_draw_ms;
static char msg[OLED_COLS + 1];
static uint32_t msg_until;
// button debounce
static bool btn_stable, btn_raw_last, long_done;
static uint32_t btn_change_ms, btn_down_ms;
// error counters already reported
static uint32_t seen_flush_err, seen_load_err, seen_lost, seen_wr_err;

// ------------------------------------------------------------------ encoder
static void enc_isr(uint gpio, uint32_t ev) {
    (void)gpio; (void)ev;
    // full quadrature state machine, counts every valid transition
    static const int8_t tbl[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
    uint8_t s = (uint8_t)(gpio_get(PIN_ROT_A) << 1 | gpio_get(PIN_ROT_B));
    enc_state = (uint8_t)(((enc_state << 2) | s) & 0x0F);
    enc_count += tbl[enc_state];
}

static int enc_take(void) {                // whole detents since last call
    uint32_t irq = save_and_disable_interrupts();
    int det = enc_count / ENC_TRANSITIONS_PER_DETENT;
    enc_count -= det * ENC_TRANSITIONS_PER_DETENT;
    restore_interrupts(irq);
    return ENC_REVERSE ? -det : det;
}

// ------------------------------------------------------------------ file list
static bool supported(const char *n) { return format_usable(n); }

static const char *psram_msg(void) {
    static char b[32];                       // the display shows the first 21 characters
    switch (psram_state()) {
    case PSRAM_OK:
        snprintf(b, sizeof b, "PSRAM %uMB: adv. fmt", (unsigned)(psram_size() >> 20));
        return b;
    case PSRAM_FAILED: return "PSRAM TEST FAILED";
    default: return "No PSRAM: basic fmt";
    }
}

static int cmp(const void *a, const void *b) { return strcasecmp(a, b); }

void ui_rescan(void) {
    nfiles = 0;
    cursor = 0;
    skipped = 0;
    browsing = false;
    if (!storage_ready()) return;
    DIR d;
    FILINFO fi;
    if (f_opendir(&d, "0:/") != FR_OK) return;
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        health_service();
        if (fi.fattrib & (AM_DIR | AM_HID | AM_SYS)) continue;
        if (!supported(fi.fname)) continue;
        if (nfiles >= MAX_FILES || strlen(fi.fname) >= NAME_LEN) { skipped++; continue; }
        memcpy(files[nfiles], fi.fname, strlen(fi.fname) + 1);
        nfiles++;
    }
    f_closedir(&d);
    qsort(files, (size_t)nfiles, NAME_LEN, cmp);
}

static void flash_msg(const char *m, uint32_t ms) {
    strncpy(msg, m, OLED_COLS);
    msg[OLED_COLS] = 0;
    msg_until = to_ms_since_boot(get_absolute_time()) + ms;
}

// ------------------------------------------------------------------ drawing
static const char *storage_msg(void) {
    if (storage_overcurrent()) return "USB OVERCURRENT!";
    switch (storage_error()) {
    case STORAGE_ERR_NOFS: return "No FAT/exFAT volume";
    case STORAGE_ERR_BLOCKSIZE: return "Stick: sector != 512";
    default: return "Insert USB stick";
    }
}

static void draw(uint32_t now) {
    char l[4][48];
    if (!storage_ready()) {
        snprintf(l[0], sizeof l[0], "DEANFLUX DF1 v%s", DEANFLUX_FW_VERSION);
        snprintf(l[1], sizeof l[1], "%s", storage_msg());
        snprintf(l[2], sizeof l[2], "IF:%s SEL:%s 5V:%.2f", config_iface_name(drive.cfg.iface),
                 (const char *[]){"S0", "S1", "S2", "ANY"}[drive.cfg.select], (double)health_5v());
        snprintf(l[3], sizeof l[3], "%s", image_lost() ? "UNSAVED DATA LOST!"
                 : health_watchdog_reset() ? "(watchdog reset)" : psram_msg());
    } else if (browsing && nfiles) {
        for (int r = 0; r < 3; r++) {
            int i = cursor - 1 + r;
            if (i >= 0 && i < nfiles) snprintf(l[r], sizeof l[r], "%c%s", r == 1 ? '>' : ' ', files[i]);
            else l[r][0] = 0;
        }
        snprintf(l[3], sizeof l[3], "%d/%d%s push=insert", cursor + 1, nfiles, skipped ? "+" : "");
    } else {
        snprintf(l[0], sizeof l[0], "%s", image_is_inserted() ? image_name() : "- no disk -");
        snprintf(l[1], sizeof l[1], "T:%02u H:%u %s", drive.cyl, drive.side, image_desc());
        snprintf(l[2], sizeof l[2], "%s%s%s%s", drive.selected ? "SEL " : "", drive.motor ? "MOT " : "",
                 drive.writing ? "WR " : "", image_has_dirty() ? "SAVE" : "");
        if (image_flush_errors())
            snprintf(l[3], sizeof l[3], "SAVE FAILED x%lu", (unsigned long)image_flush_errors());
        else if (image_load_errors())
            snprintf(l[3], sizeof l[3], "READ ERROR x%lu", (unsigned long)image_load_errors());
        else
            snprintf(l[3], sizeof l[3], "W:%lu E:%lu %s", (unsigned long)fl_sectors_written,
                     (unsigned long)fl_write_errors, nfiles ? "" : "no images");
    }
    if ((int32_t)(now - msg_until) < 0) snprintf(l[3], sizeof l[3], "%s", msg);
    oled_clear();
    for (int r = 0; r < 4; r++) oled_text(r, l[r], browsing && nfiles && r == 1);
    oled_flush();
}

// ------------------------------------------------------------------ init / task
void ui_init(void) {
    const uint pins[] = {PIN_ROT_A, PIN_ROT_B, PIN_ROT_SW};
    for (int i = 0; i < 3; i++) {
        gpio_init(pins[i]);
        gpio_set_dir(pins[i], GPIO_IN);
        // no internal pull: the PCB has 10k pull-ups at the contacts and 10k
        // series resistors, so an internal pull-up would form a divider and
        // lift the "low" level towards VIL
        gpio_disable_pulls(pins[i]);
    }
    gpio_init(PIN_LED);
    gpio_set_dir(PIN_LED, GPIO_OUT);
    enc_state = (uint8_t)(gpio_get(PIN_ROT_A) << 1 | gpio_get(PIN_ROT_B));
    btn_stable = btn_raw_last = !gpio_get(PIN_ROT_SW);
    gpio_set_irq_enabled_with_callback(PIN_ROT_A, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true, enc_isr);
    gpio_set_irq_enabled(PIN_ROT_B, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);
    oled_init();
    flash_msg(psram_msg(), 3000);
}

static void do_eject(void) {
    if (!image_is_inserted()) return;
    flash_msg(image_eject() ? "Ejected" : "SAVE FAILED - kept", 2000);
}

static void on_click(void) {
    if (browsing && nfiles) {
        char path[NAME_LEN + 4];
        snprintf(path, sizeof path, "0:/%s", files[cursor]);
        if (image_has_dirty() && !image_eject()) {
            flash_msg("SAVE FAILED - kept", 2000);
        } else {
            flash_msg(image_insert(path) ? "Inserted" : "Unsupported image!", 1500);
        }
        browsing = false;
    } else if (nfiles) {
        browsing = true;
    }
}

static void report_errors(void) {
    if (image_flush_errors() != seen_flush_err) { seen_flush_err = image_flush_errors(); flash_msg("SAVE FAILED, retrying", 2000); }
    if (image_load_errors() != seen_load_err) { seen_load_err = image_load_errors(); flash_msg("READ ERROR, retrying", 2000); }
    if (image_lost() != seen_lost) { seen_lost = image_lost(); flash_msg("USB REMOVED: DATA LOST", 4000); }
    if (fl_write_errors != seen_wr_err) { seen_wr_err = fl_write_errors; flash_msg("Write error (host)", 1000); }
}

void ui_task(void) {
    uint32_t now = to_ms_since_boot(get_absolute_time());

    int det = enc_take();
    if (det && nfiles) {
        if (!browsing) {
            browsing = true;
            // start browsing at the inserted image
            for (int i = 0; i < nfiles; i++)
                if (!strcmp(files[i], image_name())) cursor = i;
        } else {
            cursor = (cursor + det) % nfiles;
            if (cursor < 0) cursor += nfiles;
        }
        last_input_ms = now;
    }

    // button: a level counts only after it has been stable for DEBOUNCE_MS
    bool raw = !gpio_get(PIN_ROT_SW);
    if (raw != btn_raw_last) { btn_raw_last = raw; btn_change_ms = now; }
    if (raw != btn_stable && now - btn_change_ms >= DEBOUNCE_MS) {
        btn_stable = raw;
        if (raw) {
            btn_down_ms = now;
            long_done = false;
        } else if (!long_done) {
            on_click();
        }
        last_input_ms = now;
    }
    if (btn_stable && !long_done && now - btn_down_ms > LONG_PRESS_MS) {
        long_done = true;                // eject while still held: immediate feedback
        do_eject();
    }

    if (browsing && now - last_input_ms > 8000) browsing = false;
    report_errors();

    gpio_put(PIN_LED, drive.writing || (drive.selected && drive.motor));

    if (now - last_draw_ms > 100) {
        last_draw_ms = now;
        draw(now);
    }
}

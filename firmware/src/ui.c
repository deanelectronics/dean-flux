// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Front panel: rotary encoder + 128x32 OLED (4 lines x 21 characters).
//
// One rule everywhere: TURN = move, PUSH = OK, HOLD (> 1 s) = menu / back.
//
//   Home     turn or push -> image list;  hold -> menu
//   List     turn = select image, push = insert, hold -> menu
//   Menu     Eject disk | Browse SD card / Browse USB stick | Copy to SD card |
//            Info | Back          (items appear only when they apply)
//   Copy     pick an image or "[All images]" from the USB stick; existing
//            files on the SD card are never overwritten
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

#define MAX_FILES     200
#define NAME_LEN      64
#define DEBOUNCE_MS   25
#define HOLD_MS       1000
#define IDLE_MS       10000   // back to the home screen after this long without input

typedef enum { UI_HOME, UI_LIST, UI_MENU, UI_COPY, UI_INFO } ui_mode_t;
typedef enum { MI_EJECT, MI_SOURCE, MI_COPY, MI_INFO, MI_BACK } item_t;

static char files[MAX_FILES][NAME_LEN];
static int nfiles, skipped;
static ui_mode_t mode = UI_HOME;
static int cursor;                        // list / menu / copy cursor
static item_t items[6];
static int nitems;

static volatile int enc_count;
static volatile uint8_t enc_state;
static uint32_t last_input_ms, last_draw_ms;
static char msg[OLED_COLS + 1];
static uint32_t msg_until;
static bool btn_stable, btn_raw_last, hold_done;
static uint32_t btn_change_ms, btn_down_ms;
static uint32_t seen_flush_err, seen_load_err, seen_lost, seen_wr_err;

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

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

// ------------------------------------------------------------------ messages
static void flash_msg(const char *m, uint32_t ms) {
    strncpy(msg, m, OLED_COLS);
    msg[OLED_COLS] = 0;
    msg_until = now_ms() + ms;
}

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

static const char *storage_msg(void) {
    if (storage_overcurrent()) return "USB OVERCURRENT!";
    switch (storage_error()) {
    case STORAGE_ERR_NOFS: return "USB: no FAT/exFAT";
    case STORAGE_ERR_BLOCKSIZE: return "USB: sector != 512";
    default: return "Insert USB or SD card";
    }
}

// "PC DS1 cfg", "Amiga DF0 jmp"
static const char *drive_line(void) {
    static char b[32];
    snprintf(b, sizeof b, "%s %s %s", config_iface_name(drive.cfg.iface), config_select_name(&drive.cfg),
             drive.cfg.from_jumpers ? "jmp" : "cfg");
    return b;
}

// ------------------------------------------------------------------ file list
static int cmp(const void *a, const void *b) { return strcasecmp(a, b); }

void ui_rescan(void) {
    nfiles = 0;
    skipped = 0;
    cursor = 0;
    if (mode != UI_INFO) mode = UI_HOME;
    const char *root = storage_root();
    if (!root) return;
    DIR d;
    FILINFO fi;
    char dir[4];
    snprintf(dir, sizeof dir, "%s/", root);
    if (f_opendir(&d, dir) != FR_OK) return;
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        health_service();
        if (fi.fattrib & (AM_DIR | AM_HID | AM_SYS)) continue;
        if (!format_usable(fi.fname)) continue;
        if (nfiles >= MAX_FILES || strlen(fi.fname) >= NAME_LEN) { skipped++; continue; }
        memcpy(files[nfiles], fi.fname, strlen(fi.fname) + 1);
        nfiles++;
    }
    f_closedir(&d);
    qsort(files, (size_t)nfiles, NAME_LEN, cmp);
}

// ------------------------------------------------------------------ menu
static bool copy_possible(void) {
    return storage_source() == SRC_USB && storage_mounted(SRC_SD) && nfiles;
}

static void build_menu(void) {
    nitems = 0;
    if (image_is_inserted()) items[nitems++] = MI_EJECT;
    if (storage_mounted(SRC_USB) && storage_mounted(SRC_SD)) items[nitems++] = MI_SOURCE;
    if (copy_possible()) items[nitems++] = MI_COPY;
    items[nitems++] = MI_INFO;
    items[nitems++] = MI_BACK;
}

static const char *item_text(item_t it) {
    switch (it) {
    case MI_EJECT: return "Eject disk";
    case MI_SOURCE: return storage_source() == SRC_USB ? "Browse SD card" : "Browse USB stick";
    case MI_COPY: return "Copy to SD card";
    case MI_INFO: return "Info";
    default: return "Back";
    }
}

static void go(ui_mode_t m) {
    mode = m;
    cursor = 0;
    if (m == UI_MENU) build_menu();
    if (m == UI_LIST)                         // start at the inserted image
        for (int i = 0; i < nfiles; i++)
            if (!strcmp(files[i], image_name())) cursor = i;
}

// ------------------------------------------------------------------ copy
static uint8_t copy_buf[4096];

static void draw_copy(int n, int total, const char *name, int pct) {
    char l0[32], l3[32];
    snprintf(l0, sizeof l0, "Copying %d/%d", n, total);
    snprintf(l3, sizeof l3, "%d%%", pct);
    oled_clear();
    oled_text(0, l0, false);
    oled_text(1, name, false);
    oled_text(3, l3, false);
    oled_flush();
}

typedef enum { CP_OK, CP_EXISTS, CP_FAIL } cp_t;

static cp_t copy_one(const char *name, int n, int total) {
    char src[NAME_LEN + 4], dst[NAME_LEN + 4];
    snprintf(src, sizeof src, "0:/%s", name);
    snprintf(dst, sizeof dst, "1:/%s", name);
    FILINFO fi;
    if (f_stat(dst, &fi) == FR_OK) return CP_EXISTS;      // never overwrite the library
    FIL in, out;
    if (f_open(&in, src, FA_READ) != FR_OK) return CP_FAIL;
    if (f_open(&out, dst, FA_WRITE | FA_CREATE_NEW) != FR_OK) {
        f_close(&in);
        return CP_FAIL;
    }
    FSIZE_t size = f_size(&in), done = 0;
    bool ok = true;
    uint32_t t = 0;
    draw_copy(n, total, name, 0);
    while (ok && done < size) {
        UINT br = 0, bw = 0;
        ok = f_read(&in, copy_buf, sizeof copy_buf, &br) == FR_OK && br > 0 &&
             f_write(&out, copy_buf, br, &bw) == FR_OK && bw == br;
        done += br;
        app_background();                     // keep the emulated drive and USB alive
        if (now_ms() - t > 150) {
            t = now_ms();
            draw_copy(n, total, name, size ? (int)(done * 100 / size) : 100);
        }
    }
    ok = f_close(&out) == FR_OK && ok;
    f_close(&in);
    if (!ok) f_unlink(dst);                   // no half-copied images on the card
    return ok ? CP_OK : CP_FAIL;
}

static void do_copy(int index) {              // index -1 = all images
    image_flush();                            // copy what the host has written so far
    int first = index < 0 ? 0 : index, last = index < 0 ? nfiles - 1 : index;
    int copied = 0, exists = 0, failed = 0, total = last - first + 1;
    for (int i = first; i <= last; i++) {
        cp_t r = copy_one(files[i], i - first + 1, total);
        copied += r == CP_OK;
        exists += r == CP_EXISTS;
        failed += r == CP_FAIL;
        if (r == CP_FAIL && (!storage_mounted(SRC_SD) || !storage_mounted(SRC_USB))) break;
    }
    char b[32];
    if (failed) snprintf(b, sizeof b, "COPY FAILED: %d", failed);
    else if (total == 1) snprintf(b, sizeof b, exists ? "Already on SD card" : "Copied to SD card");
    else snprintf(b, sizeof b, "Copied %d, skipped %d", copied, exists);
    flash_msg(b, 3000);
}

// ------------------------------------------------------------------ actions
static void do_eject(void) {
    if (!image_is_inserted()) return;
    flash_msg(image_eject() ? "Ejected" : "SAVE FAILED - kept", 2000);
}

static void on_push(void) {
    switch (mode) {
    case UI_HOME:
        go(nfiles ? UI_LIST : UI_MENU);
        break;
    case UI_LIST: {
        if (!nfiles || !storage_root()) { go(UI_HOME); break; }
        char path[NAME_LEN + 4];
        snprintf(path, sizeof path, "%s/%s", storage_root(), files[cursor]);
        if (image_has_dirty() && !image_eject()) flash_msg("SAVE FAILED - kept", 2000);
        else flash_msg(image_insert(path) ? "Inserted" : "Unsupported image!", 1500);
        go(UI_HOME);
        break;
    }
    case UI_MENU:
        switch (items[cursor]) {
        case MI_EJECT: do_eject(); go(UI_HOME); break;
        case MI_SOURCE:
            storage_select(storage_source() == SRC_USB ? SRC_SD : SRC_USB);
            go(UI_HOME);              // the main loop rescans once the source changed
            break;
        case MI_COPY: go(UI_COPY); break;
        case MI_INFO: go(UI_INFO); break;
        default: go(UI_HOME); break;
        }
        break;
    case UI_COPY:
        if (copy_possible()) do_copy(cursor - 1);   // entry 0 = all images
        go(UI_HOME);
        break;
    case UI_INFO:
        go(UI_HOME);
        break;
    }
}

static void on_hold(void) {
    go(mode == UI_HOME || mode == UI_LIST ? UI_MENU : UI_HOME);
}

static void on_turn(int det) {
    if (mode == UI_HOME) {
        if (nfiles) go(UI_LIST);
        return;
    }
    int n = mode == UI_LIST ? nfiles : mode == UI_MENU ? nitems : mode == UI_COPY ? nfiles + 1 : 0;
    if (n <= 0) return;
    cursor = ((cursor + det) % n + n) % n;
}

// ------------------------------------------------------------------ drawing
static void draw_list(char l[4][48], int n, const char *(*get)(int), const char *footer) {
    for (int r = 0; r < 3; r++) {
        int i = cursor - 1 + r;
        if (n > 0 && i >= 0 && i < n) snprintf(l[r], 48, "%c%s", r == 1 ? '>' : ' ', get(i));
        else l[r][0] = 0;
    }
    snprintf(l[3], 48, "%s", footer);
}

static const char *file_at(int i) { return files[i]; }
static const char *menu_at(int i) { return item_text(items[i]); }
static const char *copy_at(int i) { return i == 0 ? "[All images]" : files[i - 1]; }

static void draw(uint32_t now) {
    char l[4][48];
    bool invert_mid = false;
    switch (mode) {
    case UI_LIST: {
        char f[32];
        snprintf(f, sizeof f, "%d/%d%s %s", cursor + 1, nfiles, skipped ? "+" : "",
                 storage_source_name(storage_source()));
        draw_list(l, nfiles, file_at, f);
        invert_mid = nfiles > 0;
        break;
    }
    case UI_MENU:
        draw_list(l, nitems, menu_at, "push=OK  hold=back");
        invert_mid = true;
        break;
    case UI_COPY:
        draw_list(l, nfiles + 1, copy_at, "Copy to SD: push=OK");
        invert_mid = true;
        break;
    case UI_INFO:
        snprintf(l[0], 48, "DEANFLUX DF1 v%s", DEANFLUX_FW_VERSION);
        snprintf(l[1], 48, "%s", drive_line());
        if (storage_mounted(SRC_SD)) snprintf(l[2], 48, "SD card %lu MB", (unsigned long)storage_sd_mb());
        else snprintf(l[2], 48, "No SD card");
        snprintf(l[3], 48, "%s", psram_msg());
        break;
    default:                                  // UI_HOME
        if (!storage_ready()) {
            snprintf(l[0], 48, "DEANFLUX DF1 v%s", DEANFLUX_FW_VERSION);
            snprintf(l[1], 48, "%s", storage_msg());
            snprintf(l[2], 48, "%s %.2fV", drive_line(), (double)health_5v());
            snprintf(l[3], 48, "%s", image_lost() ? "UNSAVED DATA LOST!"
                     : health_watchdog_reset() ? "(watchdog reset)" : psram_msg());
        } else {
            snprintf(l[0], 48, "%s", image_is_inserted() ? image_name() : "- no disk -");
            snprintf(l[1], 48, "T:%02u H:%u %s", drive.cyl, drive.side, image_desc());
            snprintf(l[2], 48, "%-3s %s%s%s%s", storage_source_name(storage_source()),
                     drive.selected ? "SEL " : "", drive.motor ? "MOT " : "",
                     drive.writing ? "WR " : "", image_has_dirty() ? "SAVE" : "");
            if (image_flush_errors())
                snprintf(l[3], 48, "SAVE FAILED x%lu", (unsigned long)image_flush_errors());
            else if (image_load_errors())
                snprintf(l[3], 48, "READ ERROR x%lu", (unsigned long)image_load_errors());
            else if (!nfiles)
                snprintf(l[3], 48, "No images found");
            else
                snprintf(l[3], 48, "%s", drive_line());
        }
        break;
    }
    if ((int32_t)(now - msg_until) < 0) snprintf(l[3], 48, "%s", msg);
    oled_clear();
    for (int r = 0; r < 4; r++) oled_text(r, l[r], invert_mid && r == 1);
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

void ui_message(const char *m) { flash_msg(m, 2000); }

static void report_errors(void) {
    if (image_flush_errors() != seen_flush_err) { seen_flush_err = image_flush_errors(); flash_msg("SAVE FAILED, retrying", 2000); }
    if (image_load_errors() != seen_load_err) { seen_load_err = image_load_errors(); flash_msg("READ ERROR, retrying", 2000); }
    if (image_lost() != seen_lost) { seen_lost = image_lost(); flash_msg("SOURCE LOST: DATA LOST", 4000); }
    if (fl_write_errors != seen_wr_err) { seen_wr_err = fl_write_errors; flash_msg("Write error (host)", 1000); }
}

void ui_task(void) {
    uint32_t now = now_ms();

    int det = enc_take();
    if (det) {
        on_turn(det);
        last_input_ms = now;
    }

    // button: a level counts only after it has been stable for DEBOUNCE_MS
    bool raw = !gpio_get(PIN_ROT_SW);
    if (raw != btn_raw_last) { btn_raw_last = raw; btn_change_ms = now; }
    if (raw != btn_stable && now - btn_change_ms >= DEBOUNCE_MS) {
        btn_stable = raw;
        if (raw) {
            btn_down_ms = now;
            hold_done = false;
        } else if (!hold_done) {
            on_push();
        }
        last_input_ms = now;
    }
    if (btn_stable && !hold_done && now - btn_down_ms > HOLD_MS) {
        hold_done = true;                     // act while still held: immediate feedback
        on_hold();
    }

    if (mode != UI_HOME && now - last_input_ms > IDLE_MS) go(UI_HOME);
    report_errors();

    gpio_put(PIN_LED, drive.writing || (drive.selected && drive.motor));

    if (now - last_draw_ms > 100) {
        last_draw_ms = now;
        draw(now);
    }
}

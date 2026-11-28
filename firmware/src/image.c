// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Disk image file + cylinder cache (core 0).
//
// Data-integrity rules:
//  * a slot is published `valid` only after a complete, successful read;
//  * `dirty` is cleared only after seek + full write + sync succeeded AND the
//    host did not write the slot again meanwhile (slot.wver unchanged);
//  * eject first waits until core 1 has stopped streaming/writing (media
//    handshake), then flushes; a failed flush keeps the image open so the
//    data stays in RAM and can be retried (UI shows "SAVE FAILED");
//  * if the USB stick disappears, unsaved data is reported as lost.
#include "image.h"

#include <stdio.h>
#include <string.h>

#include "ff.h"
#include "floppy.h"
#include "formats.h"
#include "pico/stdlib.h"

#define FLUSH_DELAY_MS   300
#define RETRY_DELAY_MS   2000

static FIL file;
static bool open_;
static int vol_ = -1;                   // FatFs volume of the open image (0 USB, 1 SD)
static char name_[80];
static char desc_[24];
static uint32_t bytes_per_cyl;
static uint32_t flush_errors, load_errors, lost_cyls;
static uint32_t retry_after_ms;

bool image_is_inserted(void) { return open_; }
int image_volume(void) { return open_ ? vol_ : -1; }
const char *image_name(void) { return open_ ? name_ : ""; }
const char *image_desc(void) { return open_ ? desc_ : ""; }
uint32_t image_flush_errors(void) { return flush_errors; }
uint32_t image_load_errors(void) { return load_errors; }
uint32_t image_lost(void) { return lost_cyls; }

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

static const char *ext_of(const char *p) {
    const char *d = strrchr(p, '.');
    return d ? d + 1 : "";
}

// write one dirty slot back; true if it is clean afterwards
static bool flush_slot(int i) {
    cyl_slot_t *s = &drive.slot[i];
    uint32_t st = cache_lock();
    bool need = s->dirty && s->valid && s->cyl >= 0;
    uint32_t ver = s->wver;
    int cyl = s->cyl;
    cache_unlock(st);
    if (!need) return true;
    UINT bw = 0;
    bool ok = f_lseek(&file, (FSIZE_t)cyl * bytes_per_cyl) == FR_OK &&
              f_write(&file, s->data, bytes_per_cyl, &bw) == FR_OK && bw == bytes_per_cyl &&
              f_sync(&file) == FR_OK;
    if (!ok) {
        flush_errors++;
        retry_after_ms = now_ms() + RETRY_DELAY_MS;
        return false;
    }
    st = cache_lock();
    if (s->wver == ver) s->dirty = false;   // else: written again, flush again later
    bool clean = !s->dirty;
    cache_unlock(st);
    return clean;
}

static bool flush_all(void) {
    bool ok = true;
    for (int i = 0; i < CACHE_SLOTS; i++) ok &= flush_slot(i);
    return ok;
}

bool image_flush(void) { return !open_ || flush_all(); }

bool image_has_dirty(void) {
    for (int i = 0; i < CACHE_SLOTS; i++)
        if (drive.slot[i].dirty) return true;
    return false;
}

static void clear_cache(void) {
    uint32_t st = cache_lock();
    for (int i = 0; i < CACHE_SLOTS; i++) {
        drive.slot[i].valid = false;
        drive.slot[i].dirty = false;
        drive.slot[i].cyl = -1;
    }
    cache_unlock(st);
}

// take the disk away from core 1 and wait until it has let go
static void detach(void) {
    drive.inserted = false;
    floppy_media_changed();
    floppy_wait_media_ack(200);
}

bool image_eject(void) {
    if (!open_) return true;
    if (drive.inserted) detach();
    if (!flush_all()) return false;           // keep data + file, caller shows error
    f_close(&file);
    open_ = false;
    clear_cache();
    return true;
}

void image_media_lost(void) {
    if (!open_) return;
    detach();
    for (int i = 0; i < CACHE_SLOTS; i++)
        if (drive.slot[i].dirty) lost_cyls++;
    open_ = false;                            // the volume is gone; FIL is invalid
    clear_cache();
}

bool image_insert(const char *path) {
    if (!image_eject()) return false;
    if (!format_usable(path)) return false;
    FILINFO fi;
    if (f_stat(path, &fi) != FR_OK) return false;
    geometry_t g;
    if (!geometry_from_size((uint64_t)fi.fsize, ext_of(path), &g)) return false;
    bool ro = (fi.fattrib & AM_RDO) != 0;
    if (f_open(&file, path, FA_READ | (ro ? 0 : FA_WRITE)) != FR_OK) return false;
    open_ = true;
    vol_ = path[0] >= '0' && path[0] <= '9' && path[1] == ':' ? path[0] - '0' : 0;
    const char *base = strrchr(path, '/');
    strncpy(name_, base ? base + 1 : path, sizeof name_ - 1);
    name_[sizeof name_ - 1] = 0;
    snprintf(desc_, sizeof desc_, "%s %uK%s", g.layout == LAYOUT_AMIGA ? "Amiga" : "IBM",
             (unsigned)(fi.fsize / 1024), ro ? " RO" : "");
    bytes_per_cyl = (uint32_t)g.heads * g.spt * SECTOR_SIZE;
    clear_cache();
    load_errors = flush_errors = 0;
    retry_after_ms = 0;
    drive.geom = g;
    drive.file_ro = ro;
    drive.inserted = true;
    floppy_media_changed();
    return true;
}

// choose a slot to (re)use: empty, else the clean slot farthest from the head
// that core 1 is not using (head, requested and pinned cylinders are kept)
static int pick_victim(void) {
    int best = -1, bestd = -1;
    for (int i = 0; i < CACHE_SLOTS; i++) {
        cyl_slot_t *s = &drive.slot[i];
        if (s->cyl < 0) return i;
        if (s->dirty || s->cyl == drive.cyl || s->cyl == drive.want_cyl || s->cyl == drive.busy_cyl)
            continue;
        int d = s->cyl > drive.cyl ? s->cyl - drive.cyl : drive.cyl - s->cyl;
        if (d > bestd) { bestd = d; best = i; }
    }
    return best;
}

static bool load_cyl(int c) {
    if (c < 0 || c >= drive.geom.cyls) return false;
    uint32_t st = cache_lock();
    int have = cache_find(c);
    if (have >= 0) { cache_unlock(st); return true; }
    int i = pick_victim();
    if (i < 0) { cache_unlock(st); return false; }
    drive.slot[i].valid = false;
    drive.slot[i].dirty = false;
    drive.slot[i].cyl = (int16_t)c;
    cache_unlock(st);

    UINT br = 0;
    bool ok = f_lseek(&file, (FSIZE_t)c * bytes_per_cyl) == FR_OK &&
              f_read(&file, drive.slot[i].data, bytes_per_cyl, &br) == FR_OK && br == bytes_per_cyl;
    st = cache_lock();
    if (ok) drive.slot[i].valid = true;
    else drive.slot[i].cyl = -1;              // free it; retried after a delay
    cache_unlock(st);
    if (!ok) {
        load_errors++;
        retry_after_ms = now_ms() + RETRY_DELAY_MS;
    }
    return ok;
}

void image_poll(void) {
    if (!open_) return;
    uint32_t now = now_ms();
    if ((int32_t)(now - retry_after_ms) < 0) return;    // backing off after an I/O error
    // 1. what core 1 needs right now
    int want = drive.want_cyl;
    if (want >= 0 && !load_cyl(want)) return;
    // 2. prefetch neighbours of the head position
    int c = drive.cyl;
    static const int8_t nb[] = {0, 1, -1, 2, -2};
    for (unsigned k = 0; k < sizeof nb; k++) {
        if (drive.want_cyl >= 0 && drive.want_cyl != c) break;   // urgent request pending
        if (!load_cyl(c + nb[k]) && c + nb[k] >= 0 && c + nb[k] < drive.geom.cyls) break;
    }
    // 3. write back dirty cylinders once the host has stopped writing
    for (int i = 0; i < CACHE_SLOTS; i++) {
        cyl_slot_t *s = &drive.slot[i];
        if (s->dirty && !drive.writing && now - s->dirty_ms > FLUSH_DELAY_MS)
            if (!flush_slot(i)) break;
    }
}

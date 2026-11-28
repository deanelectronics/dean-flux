// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Floppy bus emulation engine (runs on core 1).
//
// Ownership between the cores:
//   core 0 writes: inserted, file_ro, geom, cfg (via floppy_set_config), the
//                  cache slots' data/valid/cyl (under cache_lock), media_gen
//   core 1 writes: head/select/motor state, writing, want_cyl, busy_cyl,
//                  media_ack, slot data/dirty/wver of the cylinder being written
// Media changes are a handshake: core 0 updates geom/inserted, then calls
// floppy_media_changed() (bumps media_gen) and floppy_wait_media_ack() before
// it touches the file again.  Core 1 stops streaming, aborts any write and
// only then acknowledges.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "mfm.h"

typedef enum { IF_PC = 0, IF_SHUGART = 1, IF_AMIGA = 2 } iface_t;
typedef enum { PINF_NC = 0, PINF_CHG, PINF_RDY, PINF_DENS_IN } pinfunc_t;
typedef enum { SEL_S0 = 0, SEL_S1 = 1, SEL_S2 = 2, SEL_S3 = 3, SEL_ANY = 4 } selmode_t;

typedef struct {
    iface_t   iface;
    selmode_t select;
    pinfunc_t pin2, pin34;
    bool      index_needs_motor;
    bool      write_protect;      // global (DEANFLUX.CFG); see also drive.file_ro
    bool      from_jumpers;       // interface/select set by J7, not by the file
} floppy_cfg_t;

// ---- cylinder cache shared with core 0 (image.c fills it)
#define CACHE_SLOTS 5
#define MAX_CYL_BYTES (2 * 22 * SECTOR_SIZE)

typedef struct {
    volatile int16_t  cyl;        // -1 = empty
    volatile bool     valid;      // data[] holds cylinder `cyl`
    volatile bool     dirty;      // host wrote to it, not yet saved
    volatile uint32_t dirty_ms;   // time of the last host write
    volatile uint32_t wver;       // bumped on every host write (flush race check)
    uint8_t data[MAX_CYL_BYTES];  // [head][sector][512]
} cyl_slot_t;

typedef struct {
    // ---- written by core 0
    volatile bool      inserted;
    volatile bool      file_ro;      // image file is read-only
    geometry_t         geom;
    floppy_cfg_t       cfg;
    volatile uint32_t  cfg_gen;      // bumped after cfg changes
    volatile uint32_t  media_gen;    // bumped after insert/eject
    cyl_slot_t         slot[CACHE_SLOTS];
    // ---- written by core 1
    volatile uint32_t  media_ack;    // == media_gen once core 1 applied it
    volatile uint8_t   cyl;          // head position
    volatile uint8_t   side;
    volatile bool      selected, motor, writing;
    volatile int16_t   want_cyl;     // core1 -> core0: please load this cylinder
    volatile int16_t   busy_cyl;     // cylinder core 1 is encoding/streaming: never evict
    volatile uint32_t  writes, steps;
    volatile uint32_t  heartbeat;    // incremented by the core 1 main loop
    volatile bool      dskchg;       // disk-change latch (set by core 0, cleared by STEP)
} drive_t;

extern drive_t drive;

void floppy_init_shared(void);          // core 0, before launching core 1
void floppy_core1_main(void);           // entry point for core 1
void floppy_set_config(const floppy_cfg_t *c);   // core 0
void floppy_media_changed(void);        // core 0: after insert/eject
bool floppy_wait_media_ack(uint32_t timeout_ms); // core 0
int      cache_find(int cyl);           // slot index or -1 (caller holds lock)
uint32_t cache_lock(void);
void     cache_unlock(uint32_t saved);

// statistics for the UI
extern volatile uint32_t fl_sectors_written, fl_write_errors;

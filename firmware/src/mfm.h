// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// MFM track encoder / decoder for IBM (PC/Atari) and Amiga sector layouts.
// Pure C, no hardware dependencies (unit-tested on the host, see test/).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SECTOR_SIZE 512

typedef enum { LAYOUT_IBM = 0, LAYOUT_AMIGA = 1 } layout_t;

typedef struct {
    layout_t layout;
    uint8_t  cyls;          // e.g. 80
    uint8_t  heads;         // 1 or 2
    uint8_t  spt;           // sectors per track
    uint8_t  first_sector;  // IBM: 1, Amiga: 0
    uint8_t  gap3;          // IBM gap3 length
    uint32_t track_cells;   // MFM cells per revolution (100000 DD, 200000 HD)
    uint16_t cell_ns;       // 2000 DD, 1000 HD
    uint32_t rev_us;        // one revolution: 200000 (300 rpm) or 400000 (150 rpm)
} geometry_t;

// Where each sector's data field starts in the cell stream (for writes
// that are not preceded by an ID field, e.g. IBM sector writes).
typedef struct {
    uint32_t data_cell[32]; // cell offset of first sync cell of the data mark
    uint8_t  n;
} track_map_t;

// Encode one track into `out` (MSB-first cells, track_cells/32 words).
// `data` = spt * 512 bytes for this cylinder/head.
void mfm_encode_track(const geometry_t *g, uint8_t cyl, uint8_t head,
                      const uint8_t *data, uint32_t *out, track_map_t *map);

// Re-encode sector index `s` (0-based) of an already encoded track in place,
// e.g. after the host wrote it.  The result is bit-identical to encoding the
// whole track again with the new data, but takes ~1/spt of the time.
void mfm_patch_sector(const geometry_t *g, uint8_t cyl, uint8_t head, int s,
                      const uint8_t *data, uint32_t *out, const track_map_t *map);

// ------------------------------------------------------------------ decoder
// Streaming decoder fed with flux intervals measured in MFM cells (2..4 valid
// for clean MFM).  Completed sectors are reported via the callback.  `ok` is
// only true when every check passed: IBM data CRC and (if an ID field was
// seen) ID CRC + C/H/N matching cyl/head/512 bytes; Amiga format byte, track
// number, sector range, header checksum and data checksum.  A data field that
// follows a bad or foreign ID field is reported with sector MFM_SECTOR_BAD.
#define MFM_SECTOR_BAD 0xFF
typedef void (*mfm_sector_cb)(void *ctx, uint8_t sector, const uint8_t *data, bool ok);

typedef struct {
    layout_t layout;
    uint8_t  cyl, head;
    uint32_t shift;         // last 32 cells
    uint32_t cells_seen;
    int      state;
    int      count;
    int      expect_sector; // IBM: sector from ID field, -1 if unknown, -2 bad ID
    int      default_sector;// IBM: sector predicted from rotational position
    uint16_t crc;
    uint8_t  mark;
    uint8_t  id[6];
    int      nbytes;        // IBM: bytes collected in current field
    int      a_cells;       // Amiga: cells collected of current 32-cell long
    int      a_li;          // Amiga: long index within sector body
    uint8_t  spt;           // sectors per track (range check)
    uint32_t a_info[2];     // Amiga: info long odd/even (masked)
    uint32_t a_hsum;        // Amiga: running header checksum (info + label)
    uint32_t a_hchk[2];     // Amiga: header checksum odd/even (masked)
    uint32_t a_dchk[2];     // Amiga: data checksum odd/even (masked)
    uint32_t a_chk;         // Amiga: running data checksum
    uint32_t a_odd[128];    // Amiga: data odd longs (masked)
    uint8_t  buf[SECTOR_SIZE + 2];
    mfm_sector_cb cb;
    void    *ctx;
} mfm_decoder_t;

void mfm_decoder_init(mfm_decoder_t *d, layout_t layout, uint8_t cyl, uint8_t head,
                      uint8_t spt, int default_sector, mfm_sector_cb cb, void *ctx);
void mfm_decoder_feed_cells(mfm_decoder_t *d, uint32_t cells, int n); // n cells, MSB first
void mfm_decoder_feed_flux(mfm_decoder_t *d, int interval_cells);     // one flux transition

// Digital PLL: converts raw flux intervals (timer ticks) into MFM cell counts,
// tracking both phase (edge jitter) and frequency (host clock offset).
typedef struct {
    float nominal, clock, residual;
} mfm_pll_t;
void mfm_pll_init(mfm_pll_t *p, float ticks_per_cell);
int  mfm_pll_cells(mfm_pll_t *p, uint32_t ticks);

uint16_t crc16_ccitt(uint16_t crc, const uint8_t *p, int n);

// Geometry helpers.  Supported: ADF 880K (DD) and 1760K (HD, 150 rpm like a
// real Amiga HD drive); raw IBM sector images 720K/800K (DD) and 1.44M (HD),
// 78..84 cylinders, two sides.
bool geometry_from_size(uint64_t bytes, const char *ext, geometry_t *g);

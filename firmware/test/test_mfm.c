// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Host unit tests for the MFM layer and the WDATA capture arithmetic.
//   cc -O2 -Wall -Wextra -Ifirmware/src firmware/test/test_mfm.c firmware/src/mfm.c -o test_mfm
//
//  1. encode -> flux (host clock offset + jitter, timing derived from the
//     format's cell length at 144 MHz) -> PLL -> decode, all formats
//  2. in-place sector patch is bit-identical to re-encoding the whole track
//  3. negative tests: foreign/corrupt IBM ID, wrong Amiga track, corrupt
//     Amiga header checksum, deleted-data mark -> must be rejected
//  4. cycle-accurate model of the PIO "wdata" program: the firmware formula
//     ticks = 2 * ~x + 3 must reproduce the real edge-to-edge interval
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mfm.h"

#define SYS_HZ 144000000.0

static uint8_t got[32][SECTOR_SIZE];
static int got_ok[32], got_bad, got_n;

static void cb(void *ctx, uint8_t sec, const uint8_t *data, bool ok) {
    (void)ctx;
    got_n++;
    if (!ok || sec >= 32) { got_bad++; return; }
    memcpy(got[sec], data, SECTOR_SIZE);
    got_ok[sec] = 1;
}

static int bit_at(const uint32_t *t, uint32_t c) { return (t[c >> 5] >> (31 - (c & 31))) & 1; }

// feed one encoded track through flux timing + PLL into a decoder
static void decode_track(const geometry_t *g, const uint32_t *trk, uint8_t cyl, uint8_t head,
                         int jitter_pct) {
    mfm_decoder_t d;
    memset(got_ok, 0, sizeof got_ok);
    got_bad = got_n = 0;
    mfm_decoder_init(&d, g->layout, cyl, head, g->spt, -1, cb, NULL);
    const double tpc = SYS_HZ * g->cell_ns / 1e9;          // 288 DD, 144 HD
    double host = jitter_pct ? tpc * 1.015 : tpc, last_edge = 0;
    mfm_pll_t pll;
    mfm_pll_init(&pll, (float)tpc);
    for (uint32_t c = 0; c < g->track_cells; c++) {
        if (!bit_at(trk, c)) continue;
        double edge = (c + 1) * host + host * ((rand() % (2 * jitter_pct + 1)) - jitter_pct) / 100.0;
        uint32_t ticks = (uint32_t)(edge - last_edge + 0.5);
        last_edge = edge;
        mfm_decoder_feed_flux(&d, mfm_pll_cells(&pll, ticks));
    }
}

static int check(const char *name, const geometry_t *g, const uint8_t *data, int cyl, int head) {
    int fails = 0;
    for (int s = 0; s < g->spt; s++) {
        int sec = s + g->first_sector;
        if (got_ok[sec] != 1 || memcmp(got[sec], data + s * SECTOR_SIZE, SECTOR_SIZE)) {
            fails++;
            printf("  %s c%d h%d sector %d: %s\n", name, cyl, head, sec,
                   got_ok[sec] ? "data mismatch" : "missing/rejected");
        }
    }
    if (got_bad) { printf("  %s c%d h%d: %d sectors rejected\n", name, cyl, head, got_bad); fails++; }
    return fails;
}

static int run(const char *name, uint32_t size, const char *ext, int jitter_pct) {
    geometry_t g;
    if (!geometry_from_size(size, ext, &g)) { printf("%s: geometry FAIL\n", name); return 1; }
    uint8_t *data = malloc(g.spt * SECTOR_SIZE);
    uint32_t *trk = calloc(g.track_cells / 32 + 1, 4);
    uint32_t *ref = calloc(g.track_cells / 32 + 1, 4);
    track_map_t map, map2;
    int fails = 0;
    for (int cyl = 0; cyl < g.cyls; cyl += 39) for (int head = 0; head < 2; head++) {
        for (int i = 0; i < g.spt * SECTOR_SIZE; i++) data[i] = rand();
        mfm_encode_track(&g, cyl, head, data, trk, &map);
        decode_track(&g, trk, cyl, head, jitter_pct);
        fails += check(name, &g, data, cyl, head);

        // in-place patch of three sectors == full re-encode
        int ps[3] = {0, g.spt / 2, g.spt - 1};
        for (int k = 0; k < 3; k++) {
            for (int i = 0; i < SECTOR_SIZE; i++) data[ps[k] * SECTOR_SIZE + i] = rand();
            mfm_patch_sector(&g, cyl, head, ps[k], data + ps[k] * SECTOR_SIZE, trk, &map);
        }
        mfm_encode_track(&g, cyl, head, data, ref, &map2);
        if (memcmp(trk, ref, g.track_cells / 32 * 4)) { printf("  %s c%d h%d: patch != re-encode\n", name, cyl, head); fails++; }
        decode_track(&g, trk, cyl, head, jitter_pct);
        fails += check(name, &g, data, cyl, head);

        // the decoder must refuse the same track presented as another cyl/head
        decode_track(&g, trk, cyl ^ 1, head, 0);
        int accepted = 0;
        for (int s = 0; s < 32; s++) accepted += got_ok[s] == 1;
        if (accepted) { printf("  %s: %d sectors accepted for the wrong cylinder\n", name, accepted); fails++; }
    }
    printf("%-14s spt=%2d cells=%6u cell=%uns rev=%ums  %s\n", name, g.spt, g.track_cells, g.cell_ns,
           g.rev_us / 1000, fails ? "FAIL" : "OK");
    free(data); free(trk); free(ref);
    return fails;
}

// flip one encoded data bit (and fix nothing) at cell offset `c` of a field
static void flip_data_cell(uint32_t *t, uint32_t c) { t[c >> 5] ^= 0x80000000u >> (c & 31); }

static int negative(void) {
    int fails = 0;
    geometry_t g;
    uint8_t data[18 * SECTOR_SIZE];
    for (unsigned i = 0; i < sizeof data; i++) data[i] = rand();
    uint32_t *trk = calloc(200000 / 32 + 1, 4);
    track_map_t map;

    // IBM: corrupt the C byte of sector index 3's ID field
    geometry_from_size(1474560, "img", &g);
    mfm_encode_track(&g, 10, 1, data, trk, &map);
    // ID field = 3 sync + FE C H R N + CRC (10 bytes), then gap2 (22) and 12 zero bytes
    uint32_t id3 = map.data_cell[3] - (10 + 22 + 12) * 16;     // start of ID sync
    flip_data_cell(trk, id3 + 48 + 16 + 1);                     // data cell in C byte
    decode_track(&g, trk, 10, 1, 0);
    if (got_ok[4] == 1 || got_bad < 1) { printf("  IBM corrupt ID not rejected\n"); fails++; }

    // IBM: deleted data mark (F8) must be rejected
    mfm_encode_track(&g, 10, 1, data, trk, &map);
    {   // rewrite mark byte of sector index 5: FB -> F8 by re-encoding that byte
        uint32_t c = map.data_cell[5] + 48;
        for (int i = 0; i < 16; i++) trk[(c + i) >> 5] &= ~(0x80000000u >> ((c + i) & 31));
        int last = 1, v = 0xF8;   // previous data bit = last bit of A1 = 1
        for (int b = 7, k = 0; b >= 0; b--, k += 2) {
            int d = (v >> b) & 1, clk = !(last | d);
            if (clk) trk[(c + k) >> 5] |= 0x80000000u >> ((c + k) & 31);
            if (d) trk[(c + k + 1) >> 5] |= 0x80000000u >> ((c + k + 1) & 31);
            last = d;
        }
    }
    decode_track(&g, trk, 10, 1, 0);
    if (got_ok[6] == 1) { printf("  IBM deleted-data mark accepted\n"); fails++; }

    // Amiga: wrong track and corrupt header checksum
    geometry_from_size(901120, "adf", &g);
    mfm_encode_track(&g, 20, 0, data, trk, &map);
    decode_track(&g, trk, 21, 0, 0);
    int acc = 0;
    for (int s = 0; s < 32; s++) acc += got_ok[s] == 1;
    if (acc) { printf("  Amiga wrong track accepted (%d)\n", acc); fails++; }
    // label area of sector 2 (2 zero bytes + 2 syncs + info = 32+32+64 cells), data cell
    flip_data_cell(trk, map.data_cell[2] + 128 + 1);
    decode_track(&g, trk, 20, 0, 0);
    if (got_ok[2] == 1) { printf("  Amiga corrupt header accepted\n"); fails++; }
    if (got_ok[1] != 1 || got_ok[3] != 1) { printf("  Amiga neighbours lost\n"); fails++; }

    printf("%-14s %s\n", "negative", fails ? "FAIL" : "OK");
    free(trk);
    return fails;
}

// Cycle-accurate model of floppy.pio "wdata" (1 instruction per clock):
//   0: mov x, ~null      1: jmp x-- 2        2: jmp pin 1
//   3: jmp pin 5         4: jmp x-- 3        5: in x, 32  (then wrap to 0)
static int pio_wdata(void) {
    int fails = 0;
    const int pulse = 40;                                   // ~280 ns high pulse
    for (int trial = 0; trial < 2000; trial++) {
        int n = 6;
        long edges[6], t = 100;
        for (int i = 0; i < n; i++) { edges[i] = t; t += 250 + rand() % 900; }
        uint32_t x = 0, pushed[8];
        int np = 0, pc = 3;                                 // SM waits in the low loop
        for (long cyc = 0; cyc < t + 50 && np < 8; cyc++) {
            int pin = 0;
            for (int i = 0; i < n; i++) if (cyc >= edges[i] && cyc < edges[i] + pulse) pin = 1;
            switch (pc) {
            case 0: x = 0xFFFFFFFFu; pc = 1; break;
            case 1: pc = 2; x--; break;                     // jmp x-- always lands on 2
            case 2: pc = pin ? 1 : 3; break;
            case 3: pc = pin ? 5 : 4; break;
            case 4: x--; pc = 3; break;
            case 5: pushed[np++] = x; pc = 0; break;
            }
        }
        // first push is the partial interval before edge 0; then edge-to-edge
        for (int i = 1; i < np && i < n; i++) {
            uint32_t ticks = 2 * ~pushed[i] + 3;            // formula used in floppy.c
            long real = edges[i] - edges[i - 1];
            if (labs((long)ticks - real) > 2) {
                if (fails < 5) printf("  pio: interval %ld measured %u\n", real, ticks);
                fails++;
            }
        }
    }
    printf("%-14s %s\n", "pio wdata", fails ? "FAIL" : "OK");
    return fails;
}

int main(void) {
    int f = 0;
    srand(1);
    f += run("PC 720K", 737280, "img", 0);
    f += run("PC 1.44M", 1474560, "img", 0);
    f += run("Atari 800K", 819200, "st", 0);
    f += run("Amiga DD", 901120, "adf", 0);
    f += run("Amiga HD", 1802240, "adf", 0);
    f += run("PC 720K jit", 737280, "img", 15);
    f += run("PC 1.44M jit", 1474560, "img", 20);
    f += run("Amiga DD jit", 901120, "adf", 20);
    f += run("Amiga HD jit", 1802240, "adf", 20);
    f += negative();
    f += pio_wdata();
    geometry_t g;
    if (geometry_from_size(5000000000ull, "img", &g)) { printf("huge file accepted\n"); f++; }
    uint16_t k = crc16_ccitt(0xFFFF, (const uint8_t *)"123456789", 9);
    printf("%-14s 0x%04X %s\n", "crc", k, k == 0x29B1 ? "OK" : "FAIL");
    f += k != 0x29B1;
    printf(f ? "\nFAILURES: %d\n" : "\nALL TESTS PASSED\n", f);
    return f != 0;
}

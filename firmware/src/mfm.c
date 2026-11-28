// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
#include "mfm.h"
#include <string.h>
#include <strings.h>

// ===================================================================== CRC
uint16_t crc16_ccitt(uint16_t crc, const uint8_t *p, int n) {
    while (n--) {
        crc ^= (uint16_t)(*p++) << 8;
        for (int i = 0; i < 8; i++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

// ================================================================= encoder
typedef struct {
    uint32_t *out;
    uint32_t pos, max;
    int last;               // last data bit written
    int overwrite;          // clear each cell before setting it (in-place patch)
} enc_t;

static inline void cell(enc_t *e, int b) {
    if (e->pos < e->max) {
        uint32_t m = 0x80000000u >> (e->pos & 31);
        if (e->overwrite) e->out[e->pos >> 5] &= ~m;
        if (b) e->out[e->pos >> 5] |= m;
        e->pos++;
    }
}

static inline void data_bit(enc_t *e, int d) {
    cell(e, !(e->last | d));
    cell(e, d);
    e->last = d;
}

static void byte(enc_t *e, uint8_t v) {
    for (int i = 7; i >= 0; i--) data_bit(e, (v >> i) & 1);
}

static void bytes(enc_t *e, uint8_t v, int n) {
    while (n--) byte(e, v);
}

static void raw16(enc_t *e, uint16_t w, int lastdata) {
    for (int i = 15; i >= 0; i--) cell(e, (w >> i) & 1);
    e->last = lastdata;
}

// 16 data bits taken from bit positions 30,28,..,0 of a pre-masked long
static void masked_long(enc_t *e, uint32_t m) {
    for (int i = 30; i >= 0; i -= 2) data_bit(e, (m >> i) & 1);
}

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

// sync + data mark + 512 bytes + CRC (starts at track_map_t.data_cell)
static void ibm_data_field(enc_t *e, const uint8_t *d) {
    static const uint8_t a1[3] = {0xA1, 0xA1, 0xA1};
    for (int i = 0; i < 3; i++) raw16(e, 0x4489, 1);
    uint8_t mark = 0xFB;
    uint16_t crc = crc16_ccitt(crc16_ccitt(crc16_ccitt(0xFFFF, a1, 3), &mark, 1), d, SECTOR_SIZE);
    byte(e, mark);
    for (int i = 0; i < SECTOR_SIZE; i++) byte(e, d[i]);
    byte(e, crc >> 8);
    byte(e, crc & 0xFF);
}

static void encode_ibm(enc_t *e, const geometry_t *g, uint8_t cyl, uint8_t head,
                       const uint8_t *data, track_map_t *map) {
    static const uint8_t a1[3] = {0xA1, 0xA1, 0xA1};
    bytes(e, 0x4E, 80);                         // gap 4a
    bytes(e, 0x00, 12);
    for (int i = 0; i < 3; i++) raw16(e, 0x5224, 0);   // C2* index mark
    byte(e, 0xFC);
    bytes(e, 0x4E, 50);                         // gap 1
    for (int s = 0; s < g->spt; s++) {
        uint8_t id[5] = {0xFE, cyl, head, (uint8_t)(s + g->first_sector), 2};
        uint16_t crc = crc16_ccitt(crc16_ccitt(0xFFFF, a1, 3), id, 5);
        bytes(e, 0x00, 12);
        for (int i = 0; i < 3; i++) raw16(e, 0x4489, 1);
        for (int i = 0; i < 5; i++) byte(e, id[i]);
        byte(e, crc >> 8);
        byte(e, crc & 0xFF);
        bytes(e, 0x4E, 22);                     // gap 2
        bytes(e, 0x00, 12);
        if (map && s < 32) map->data_cell[s] = e->pos;
        ibm_data_field(e, data + s * SECTOR_SIZE);
        bytes(e, 0x4E, g->gap3);
    }
    if (map) map->n = g->spt;
    while (e->pos + 16 <= e->max) byte(e, 0x4E);  // gap 4b to end of track
}

// one complete Amiga sector (starts at track_map_t.data_cell)
static void amiga_sector(enc_t *e, const geometry_t *g, uint8_t cyl, uint8_t head, int s,
                         const uint8_t *d) {
    uint8_t track = (uint8_t)(cyl * 2 + head);
    {
        uint32_t info = 0xFF000000u | (uint32_t)track << 16 | (uint32_t)s << 8 | (uint32_t)(g->spt - s);
        uint32_t io = (info >> 1) & 0x55555555u, ie = info & 0x55555555u;
        uint32_t hchk = io ^ ie;                // label is all zero
        uint32_t dchk = 0;
        for (int i = 0; i < 128; i++) {
            uint32_t v = be32(d + 4 * i);
            dchk ^= ((v >> 1) & 0x55555555u) ^ (v & 0x55555555u);
        }
        bytes(e, 0x00, 2);
        raw16(e, 0x4489, 1);
        raw16(e, 0x4489, 1);
        masked_long(e, io);
        masked_long(e, ie);
        for (int i = 0; i < 8; i++) masked_long(e, 0);           // label odd+even
        masked_long(e, (hchk >> 1) & 0x55555555u);
        masked_long(e, hchk & 0x55555555u);
        masked_long(e, (dchk >> 1) & 0x55555555u);
        masked_long(e, dchk & 0x55555555u);
        for (int i = 0; i < 128; i++) masked_long(e, (be32(d + 4 * i) >> 1) & 0x55555555u);
        for (int i = 0; i < 128; i++) masked_long(e, be32(d + 4 * i) & 0x55555555u);
    }
}

static void encode_amiga(enc_t *e, const geometry_t *g, uint8_t cyl, uint8_t head,
                         const uint8_t *data, track_map_t *map) {
    for (int s = 0; s < g->spt; s++) {
        if (map && s < 32) map->data_cell[s] = e->pos;
        amiga_sector(e, g, cyl, head, s, data + s * SECTOR_SIZE);
    }
    if (map) map->n = g->spt;
    while (e->pos + 16 <= e->max) byte(e, 0x00);  // track gap
}

void mfm_encode_track(const geometry_t *g, uint8_t cyl, uint8_t head,
                      const uint8_t *data, uint32_t *out, track_map_t *map) {
    enc_t e = {.out = out, .pos = 0, .max = g->track_cells, .last = 0};
    memset(out, 0, (g->track_cells + 31) / 32 * 4);
    if (g->layout == LAYOUT_AMIGA)
        encode_amiga(&e, g, cyl, head, data, map);
    else
        encode_ibm(&e, g, cyl, head, data, map);
}

void mfm_patch_sector(const geometry_t *g, uint8_t cyl, uint8_t head, int s,
                      const uint8_t *data, uint32_t *out, const track_map_t *map) {
    if (s < 0 || s >= g->spt || s >= map->n || s >= 32) return;
    enc_t e = {.out = out, .pos = map->data_cell[s], .max = g->track_cells, .overwrite = 1};
    if (e.pos) e.last = (int)(out[(e.pos - 1) >> 5] >> (31 - ((e.pos - 1) & 31))) & 1;
    if (g->layout == LAYOUT_AMIGA) amiga_sector(&e, g, cyl, head, s, data);
    else ibm_data_field(&e, data);
    // the first clock cell after the field depends on its last data bit:
    // rewrite the following gap byte too (0x4E IBM gap3, 0x00 Amiga)
    if (e.pos + 16 <= e.max) byte(&e, g->layout == LAYOUT_AMIGA ? 0x00 : 0x4E);
}

// ================================================================= decoder
enum { D_SEARCH, D_IBM_SYNC, D_IBM_ID, D_IBM_DATA, D_AMIGA_SYNC, D_AMIGA_BODY };

void mfm_decoder_init(mfm_decoder_t *d, layout_t layout, uint8_t cyl, uint8_t head,
                      uint8_t spt, int default_sector, mfm_sector_cb cb, void *ctx) {
    memset(d, 0, sizeof(*d));
    d->layout = layout;
    d->cyl = cyl;
    d->head = head;
    d->spt = spt;
    d->expect_sector = -1;
    d->default_sector = default_sector;
    d->cb = cb;
    d->ctx = ctx;
}

static inline uint8_t data_of16(uint32_t raw) {   // 16 cells -> 8 data bits
    uint8_t v = 0;
    for (int i = 14; i >= 0; i -= 2) v = (uint8_t)(v << 1 | ((raw >> i) & 1));
    return v;
}

static void feed_cell(mfm_decoder_t *d, int c) {
    static const uint8_t a1[3] = {0xA1, 0xA1, 0xA1};
    d->shift = (d->shift << 1) | (uint32_t)c;
    d->cells_seen++;
    switch (d->state) {
    case D_SEARCH:
        if ((d->shift & 0xFFFF) == 0x4489) {
            d->state = d->layout == LAYOUT_AMIGA ? D_AMIGA_SYNC : D_IBM_SYNC;
            d->count = 0;
        }
        break;

    case D_IBM_SYNC:
        if (++d->count < 16) break;
        d->count = 0;
        if ((d->shift & 0xFFFF) == 0x4489) break;          // another A1
        d->mark = data_of16(d->shift);
        d->nbytes = 0;
        if (d->mark == 0xFE) {
            d->state = D_IBM_ID;
            d->id[0] = 0xFE;
            d->nbytes = 1;
        } else if (d->mark == 0xFB || d->mark == 0xF8) {
            // 0xF8 (deleted data) cannot be stored in a raw sector image:
            // decode it so the data field is consumed, then reject it
            d->state = D_IBM_DATA;
        } else {
            d->state = D_SEARCH;
        }
        break;

    case D_IBM_ID:
        if (++d->count < 16) break;
        d->count = 0;
        if (d->nbytes < 6) {
            d->id[d->nbytes++] = data_of16(d->shift);   // FE C H R N CRChi
        } else {
            uint8_t lo = data_of16(d->shift);
            uint16_t crc = crc16_ccitt(crc16_ccitt(0xFFFF, a1, 3), d->id, 5);
            // FE C H R N: accept only an intact ID for this cylinder/head, 512 B
            bool ok = crc == (uint16_t)(d->id[5] << 8 | lo) && d->id[1] == d->cyl &&
                      d->id[2] == d->head && d->id[4] == 2;
            d->expect_sector = ok ? d->id[3] : -2;
            d->state = D_SEARCH;
        }
        break;

    case D_IBM_DATA:
        if (++d->count < 16) break;
        d->count = 0;
        d->buf[d->nbytes++] = data_of16(d->shift);
        if (d->nbytes == SECTOR_SIZE + 2) {
            uint16_t crc = crc16_ccitt(crc16_ccitt(crc16_ccitt(0xFFFF, a1, 3), &d->mark, 1),
                                       d->buf, SECTOR_SIZE);
            uint16_t got = (uint16_t)(d->buf[SECTOR_SIZE] << 8 | d->buf[SECTOR_SIZE + 1]);
            int sec = d->expect_sector >= 0 ? d->expect_sector
                    : d->expect_sector == -2 ? -1 : d->default_sector;
            bool ok = crc == got && d->mark == 0xFB && sec >= 0;
            if (d->cb) d->cb(d->ctx, sec >= 0 ? (uint8_t)sec : MFM_SECTOR_BAD, d->buf, ok);
            d->expect_sector = -1;
            d->state = D_SEARCH;
        }
        break;

    case D_AMIGA_SYNC:
        if (++d->count < 16) break;
        d->count = 0;
        if ((d->shift & 0xFFFF) == 0x4489) break;          // second sync word
        // the 16 cells just read are the first half of the info-odd long
        d->state = D_AMIGA_BODY;
        d->a_cells = 16;
        d->a_li = 0;
        d->a_chk = 0;
        d->a_hsum = 0;
        break;

    case D_AMIGA_BODY: {
        if (++d->a_cells < 32) break;
        d->a_cells = 0;
        uint32_t m = d->shift & 0x55555555u;
        int li = d->a_li++;
        // 0,1 info  2..9 label  10,11 header chk  12,13 data chk  14..141 odd  142..269 even
        if (li < 10) d->a_hsum ^= m;                     // info + label
        if (li < 2) d->a_info[li] = m;
        else if (li == 10 || li == 11) d->a_hchk[li - 10] = m;
        else if (li == 12 || li == 13) d->a_dchk[li - 12] = m;
        else if (li >= 14 && li < 142) {
            d->a_odd[li - 14] = m;
            d->a_chk ^= m;
        } else if (li >= 142) {
            int k = li - 142;
            uint32_t v = (d->a_odd[k] << 1) | m;
            d->a_chk ^= m;
            d->buf[4 * k] = v >> 24;
            d->buf[4 * k + 1] = v >> 16;
            d->buf[4 * k + 2] = v >> 8;
            d->buf[4 * k + 3] = v;
            if (k == 127) {
                uint32_t info = (d->a_info[0] << 1) | d->a_info[1];
                uint32_t dchk = (d->a_dchk[0] << 1) | d->a_dchk[1];
                uint32_t hchk = (d->a_hchk[0] << 1) | d->a_hchk[1];
                unsigned fmt = info >> 24, trk = (info >> 16) & 0xFF, sec = (info >> 8) & 0xFF;
                bool ok = fmt == 0xFF && trk == (unsigned)(d->cyl * 2 + d->head) &&
                          sec < d->spt && hchk == d->a_hsum && d->a_chk == dchk;
                if (d->cb) d->cb(d->ctx, sec < d->spt ? (uint8_t)sec : MFM_SECTOR_BAD, d->buf, ok);
                d->state = D_SEARCH;
            }
        }
        break;
    }
    }
}

void mfm_decoder_feed_cells(mfm_decoder_t *d, uint32_t cells, int n) {
    for (int i = n - 1; i >= 0; i--) feed_cell(d, (cells >> i) & 1);
}

void mfm_decoder_feed_flux(mfm_decoder_t *d, int n) {
    if (n < 1) n = 1;
    if (n > 8) n = 8;
    for (int i = 1; i < n; i++) feed_cell(d, 0);
    feed_cell(d, 1);
}

// ===================================================================== PLL
void mfm_pll_init(mfm_pll_t *p, float ticks_per_cell) {
    p->nominal = p->clock = ticks_per_cell;
    p->residual = 0;
}

int mfm_pll_cells(mfm_pll_t *p, uint32_t ticks) {
    float t = (float)ticks + p->residual;
    int n = (int)(t / p->clock + 0.5f);
    if (n < 1) n = 1;
    if (n > 8) n = 8;
    float err = t - (float)n * p->clock;
    p->residual = err * 0.5f;                 // carry half the phase error
    p->clock += err * 0.05f / (float)n;       // slow frequency tracking
    if (p->clock > p->nominal * 1.1f) p->clock = p->nominal * 1.1f;
    if (p->clock < p->nominal * 0.9f) p->clock = p->nominal * 0.9f;
    return n;
}

// ================================================================ geometry
bool geometry_from_size(uint64_t bytes, const char *ext, geometry_t *g) {
    memset(g, 0, sizeof(*g));
    g->heads = 2;
    g->rev_us = 200000;
    if (bytes > 4u * 1024 * 1024) return false;    // no supported image is this big
    if (ext && !strcasecmp(ext, "adf")) {
        g->layout = LAYOUT_AMIGA;
        g->first_sector = 0;
        g->cyls = 80;
        g->cell_ns = 2000;          // Paula only does DD timing
        if (bytes == 80u * 2 * 11 * 512) { g->spt = 11; g->track_cells = 100000; return true; }
        // HD: an Amiga HD drive spins at 150 rpm with DD cells -> 400 ms/rev
        if (bytes == 80u * 2 * 22 * 512) { g->spt = 22; g->track_cells = 200000; g->rev_us = 400000; return true; }
        return false;
    }
    g->layout = LAYOUT_IBM;
    g->first_sector = 1;
    static const struct { uint8_t spt, gap3; uint32_t cells; uint16_t ns; } t[] = {
        {9, 84, 100000, 2000}, {10, 30, 100000, 2000}, {18, 84, 200000, 1000},
    };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
        uint32_t per_cyl = 2u * t[i].spt * 512;
        if (bytes % per_cyl) continue;
        uint32_t cyls = (uint32_t)(bytes / per_cyl);
        if (cyls < 78 || cyls > 84) continue;
        g->cyls = (uint8_t)cyls;
        g->spt = t[i].spt;
        g->gap3 = t[i].gap3;
        g->track_cells = t[i].cells;
        g->cell_ns = t[i].ns;
        return true;
    }
    return false;
}

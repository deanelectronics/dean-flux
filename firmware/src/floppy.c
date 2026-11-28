// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Dean Electronics
// Floppy bus emulation engine.  Everything in this file runs on core 1 so the
// real-time paths are never delayed by USB or UI work on core 0.
//
// Structure:
//  * GPIO IRQs (STEP, SIDE, SELx, MOTOR, WGATE) only update head/select state,
//    the bus outputs and start/stop write capture.
//  * The main loop owns the RDATA stream: DMA/PIO are only reconfigured there,
//    with interrupts disabled for the few register writes involved.
//  * RDATA: a data DMA channel feeds the PIO from mfm_buf[side]; a control
//    channel re-arms it at the end of every revolution (count + read address).
//    The control channel's own read/write addresses are rewound in the DMA IRQ.
//  * The index pulse is derived from the end of the DMA pass, delayed by the
//    data still queued in the PIO FIFO, so it marks the real track start.
#include "floppy.h"

#include <string.h>

#include "board.h"
#include "drive_logic.h"
#include "floppy.pio.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "pico/time.h"

drive_t drive;
volatile uint32_t fl_sectors_written, fl_write_errors;

#define MAX_CYLS        84
#define MAX_TRACK_WORDS (200000 / 32)
#define WR_RING_WORDS   8192            // 32 KiB ring, must be power of two
#define INDEX_PULSE_US  2000
#define TX_FIFO_WORDS   8               // joined TX FIFO depth
#define FIFO_LEAD_CELLS (TX_FIFO_WORDS * 32 + 16)   // FIFO + half an OSR word

// ------------------------------------------------------------------ state
static uint32_t mfm_buf[2][MAX_TRACK_WORDS] __attribute__((aligned(4)));
static track_map_t mfm_map[2];
static int16_t mfm_cyl = -1;            // cylinder currently encoded in mfm_buf
static uint32_t track_words;
static uint32_t rev_us = 200000;
static uint32_t reload[2] __attribute__((aligned(8)));   // {count, read addr}
static uint32_t *stream_base;
static volatile bool streaming;
static volatile uint8_t stream_side;
static volatile uint64_t last_index_us;

static geometry_t geo;                  // core 1 copy, changed only on media change
static floppy_cfg_t cfg;                // core 1 copy, changed only via cfg_gen
static uint32_t seen_media, seen_cfg;

static uint32_t wr_ring[WR_RING_WORDS] __attribute__((aligned(WR_RING_WORDS * 4)));
static uint32_t wr_rd;
static bool wr_first;
static mfm_decoder_t wr_dec;
static mfm_pll_t wr_pll;
static uint8_t wr_cyl, wr_side;         // identity of the current write session
static volatile bool wr_end_pending;

static const PIO pio = pio0;
static uint sm_rd, sm_wr, off_rd, off_wr;
static int ch_data, ch_ctrl, ch_wr;
static spin_lock_t *lock;
static amiga_drive_t amiga;             // Amiga motor latch + drive ID shift register
static alarm_pool_t *pool;
static volatile bool index_on;

// ------------------------------------------------------------------ shared setup (core 0)
void floppy_init_shared(void) {
    lock = spin_lock_init(spin_lock_claim_unused(true));
    for (int i = 0; i < CACHE_SLOTS; i++) drive.slot[i].cyl = -1;
    drive.want_cyl = -1;
    drive.busy_cyl = -1;
}

uint32_t cache_lock(void) { return spin_lock_blocking(lock); }
void cache_unlock(uint32_t s) { spin_unlock(lock, s); }

int cache_find(int cyl) {
    for (int i = 0; i < CACHE_SLOTS; i++)
        if (drive.slot[i].cyl == cyl) return i;
    return -1;
}

void floppy_set_config(const floppy_cfg_t *c) {
    uint32_t s = cache_lock();
    drive.cfg = *c;
    __dmb();
    drive.cfg_gen++;
    cache_unlock(s);
}

void floppy_media_changed(void) {
    drive.dskchg = true;
    __dmb();
    drive.media_gen++;
}

bool floppy_wait_media_ack(uint32_t timeout_ms) {
    absolute_time_t until = make_timeout_time_ms(timeout_ms);
    while (drive.media_ack != drive.media_gen)
        if (time_reached(until)) return false;
    return true;
}

// ------------------------------------------------------------------ outputs
static bool write_protected(void) { return cfg.write_protect || drive.file_ro; }

static bool pin_func(pinfunc_t f) {
    switch (f) {
    case PINF_CHG: return drive.dskchg || !drive.inserted;
    case PINF_RDY:
        // Amiga: /RDY carries the drive ID while the motor is off
        if (cfg.iface == IF_AMIGA) return amiga_rdy(&amiga, drive.inserted);
        return drive.inserted && drive.motor;
    default: return false;
    }
}

// DD drive unless a 150 rpm HD image is inserted (seen by Kickstart as an HD drive)
static uint32_t amiga_id(void) {
    return drive.inserted && geo.layout == LAYOUT_AMIGA && geo.rev_us > 200000 ? AMIGA_ID_HD
                                                                              : AMIGA_ID_DD;
}

static void apply_outputs(void) {
    bool s = drive.selected;
    bool idx_ok = drive.inserted && (drive.motor || !cfg.index_needs_motor);
    gpio_put(PIN_TRK00, s && drive.cyl == 0);
    gpio_put(PIN_WPT, s && (!drive.inserted || write_protected()));
    gpio_put(PIN_INDEX, s && idx_ok && index_on);
    gpio_put(PIN_PIN34, s && pin_func(cfg.pin34));
    gpio_put(PIN_PIN2_OUT, s && cfg.pin2 != PINF_DENS_IN && pin_func(cfg.pin2));
    gpio_set_outover(PIN_RDATA, s && drive.inserted ? GPIO_OVERRIDE_NORMAL : GPIO_OVERRIDE_LOW);
}

// ------------------------------------------------------------------ index
static int64_t index_off_cb(alarm_id_t id, void *u) {
    (void)id; (void)u;
    index_on = false;
    apply_outputs();
    return 0;
}

static void index_pulse(void) {
    index_on = true;
    last_index_us = time_us_64();
    apply_outputs();
    alarm_pool_add_alarm_in_us(pool, INDEX_PULSE_US, index_off_cb, NULL, true);
}

static int64_t index_on_cb(alarm_id_t id, void *u) {
    (void)id; (void)u;
    if (streaming) index_pulse();
    return 0;
}

static void dma_irq(void) {
    if (!dma_channel_get_irq0_status(ch_data)) return;
    dma_channel_acknowledge_irq0(ch_data);
    // The control channel has just re-armed the data channel.  Its own
    // addresses advanced by 8 bytes: rewind them for the next revolution.
    while (dma_channel_is_busy(ch_ctrl)) tight_loop_contents();
    dma_channel_set_read_addr(ch_ctrl, reload, false);
    dma_channel_set_write_addr(ch_ctrl, &dma_hw->ch[ch_data].al3_transfer_count, false);
    // The last word of the track is still queued in the FIFO: the physical
    // track start passes the "head" FIFO_LEAD_CELLS later.
    uint32_t delay = FIFO_LEAD_CELLS * geo.cell_ns / 1000;
    alarm_pool_add_alarm_in_us(pool, delay, index_on_cb, NULL, true);
}

// ------------------------------------------------------------------ RDATA stream
// (called with interrupts disabled)
static void set_chain(int ch, int to) {
    hw_write_masked(&dma_hw->ch[ch].al1_ctrl, (uint)to << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB,
                    DMA_CH0_CTRL_TRIG_CHAIN_TO_BITS);
}

static void stream_stop_locked(void) {
    if (!streaming) return;
    streaming = false;
    dma_channel_set_irq0_enabled(ch_data, false);
    set_chain(ch_data, ch_data);        // aborting must not trigger the reload channel
    dma_channel_abort(ch_ctrl);
    dma_channel_abort(ch_data);
    dma_channel_acknowledge_irq0(ch_data);
    pio_sm_set_enabled(pio, sm_rd, false);
    pio_sm_clear_fifos(pio, sm_rd);     // drop queued cells of the old track/side
    pio_sm_restart(pio, sm_rd);
    pio_sm_exec(pio, sm_rd, pio_encode_jmp(off_rd));
    pio_sm_set_pins(pio, sm_rd, 0);
}

static void stream_start_locked(int side, uint32_t word_off) {
    if (word_off >= track_words) word_off = 0;
    stream_base = mfm_buf[side];
    stream_side = (uint8_t)side;
    reload[0] = track_words;
    reload[1] = (uint32_t)stream_base;
    set_chain(ch_data, ch_ctrl);
    dma_channel_set_read_addr(ch_ctrl, reload, false);
    dma_channel_set_write_addr(ch_ctrl, &dma_hw->ch[ch_data].al3_transfer_count, false);
    dma_channel_set_trans_count(ch_data, track_words - word_off, false);
    dma_channel_acknowledge_irq0(ch_data);
    dma_channel_set_irq0_enabled(ch_data, true);
    dma_channel_set_read_addr(ch_data, stream_base + word_off, true);
    pio_sm_set_enabled(pio, sm_rd, true);
    streaming = true;
}

static void stream_stop(void) {
    uint32_t s = save_and_disable_interrupts();
    stream_stop_locked();
    restore_interrupts(s);
}

// word currently leaving the PIO (DMA position minus what is still queued)
static uint32_t out_word_pos(void) {
    uint32_t ra = dma_hw->ch[ch_data].read_addr;
    int32_t w = (int32_t)((ra - (uint32_t)stream_base) / 4);
    if (w < 0 || w > (int32_t)track_words) w = 0;
    w -= (int32_t)pio_sm_get_tx_fifo_level(pio, sm_rd) + 1;
    while (w < 0) w += (int32_t)track_words;
    return (uint32_t)w % track_words;
}

// word offset matching the virtual disk rotation (keeps the index period stable)
static uint32_t rotation_word_offset(void) {
    uint64_t t = (time_us_64() - last_index_us) % rev_us;
    return (uint32_t)(t * track_words / rev_us);
}

// follow SIDE changes (called from the main loop)
static void side_service(void) {
    if (!streaming || drive.writing || wr_end_pending || stream_side == drive.side) return;
    uint32_t s = save_and_disable_interrupts();
    uint32_t pos = out_word_pos();
    stream_stop_locked();
    stream_start_locked(drive.side, pos);
    restore_interrupts(s);
}

// ------------------------------------------------------------------ select / step
static void update_select(void) {
    bool sel;
    switch (cfg.select) {
    case SEL_S0: sel = gpio_get(PIN_SEL0); break;
    case SEL_S1: sel = gpio_get(PIN_SEL1); break;
    case SEL_S2: sel = gpio_get(PIN_SEL2); break;
    case SEL_S3: sel = gpio_get(PIN_SEL3); break;
    default: sel = true; break;
    }
    if (cfg.iface == IF_AMIGA) {
        // Amiga drives latch the motor line when SELx is asserted; the same
        // edge clocks the drive ID out on /RDY while the motor is off
        if (sel && !drive.selected) {
            amiga_select(&amiga, gpio_get(PIN_MOTOR), amiga_id());
            drive.motor = amiga.motor;
        }
    } else {
        drive.motor = gpio_get(PIN_MOTOR);
    }
    drive.selected = sel;
    apply_outputs();
}

static void on_step(void) {
    if (!drive.selected) return;
    int c = drive.cyl + (gpio_get(PIN_DIR) ? 1 : -1);   // DIR asserted = step in
    if (c < 0) c = 0;
    if (c > MAX_CYLS - 1) c = MAX_CYLS - 1;
    drive.cyl = (uint8_t)c;
    drive.steps++;
    if (drive.inserted) drive.dskchg = false;
    apply_outputs();
}

// ------------------------------------------------------------------ write capture
// Called from write_drain() in the main loop for every decoded sector.
static void on_sector(void *ctx, uint8_t sec, const uint8_t *data, bool ok) {
    (void)ctx;
    int s = (int)sec - geo.first_sector;
    if (!ok || sec == MFM_SECTOR_BAD || s < 0 || s >= geo.spt) {
        fl_write_errors++;
        return;
    }
    bool stored = false;
    uint32_t st = cache_lock();
    int i = cache_find(wr_cyl);
    if (i >= 0 && drive.slot[i].valid) {
        cyl_slot_t *sl = &drive.slot[i];
        memcpy(sl->data + ((uint32_t)wr_side * geo.spt + s) * SECTOR_SIZE, data, SECTOR_SIZE);
        sl->wver++;
        sl->dirty_ms = to_ms_since_boot(get_absolute_time());
        sl->dirty = true;
        stored = true;
    }
    cache_unlock(st);
    if (!stored) {                      // cannot happen while busy_cyl pins it
        fl_write_errors++;
        return;
    }
    fl_sectors_written++;
    // the host may read it back right away: patch the live track in place
    if (mfm_cyl == wr_cyl)
        mfm_patch_sector(&geo, wr_cyl, wr_side, s, data, mfm_buf[wr_side], &mfm_map[wr_side]);
}

static void write_begin(void) {
    if (drive.writing || wr_end_pending) {      // previous session not finished yet
        fl_write_errors++;
        return;
    }
    if (!drive.selected || !drive.inserted || write_protected() || !streaming ||
        mfm_cyl != drive.cyl || seen_media != drive.media_gen)
        return;
    wr_cyl = (uint8_t)mfm_cyl;
    wr_side = drive.side;
    // IBM sector writes often carry no ID field: predict the sector from the
    // rotational position.  WGATE rises ~12 bytes before the data sync, so
    // the right sector is the first one whose data field has not passed yet.
    int def = -1;
    if (geo.layout == LAYOUT_IBM && stream_side == wr_side) {
        uint32_t cell = out_word_pos() * 32;
        const track_map_t *m = &mfm_map[wr_side];
        def = geo.first_sector;                 // past the last sector: wraps to the first
        for (int s = 0; s < m->n; s++)
            if (m->data_cell[s] + 64 > cell) { def = s + geo.first_sector; break; }
    }
    mfm_decoder_init(&wr_dec, geo.layout, wr_cyl, wr_side, geo.spt, def, on_sector, NULL);
    mfm_pll_init(&wr_pll, (float)clock_get_hz(clk_sys) * geo.cell_ns / 1e9f);
    wr_rd = (dma_hw->ch[ch_wr].write_addr - (uint32_t)wr_ring) / 4 % WR_RING_WORDS;
    wr_first = true;
    drive.writing = true;
    pio_sm_clear_fifos(pio, sm_wr);
    pio_sm_restart(pio, sm_wr);
    pio_sm_exec(pio, sm_wr, pio_encode_jmp(off_wr));
    pio_sm_set_enabled(pio, sm_wr, true);
}

static void write_drain(void) {
    uint32_t wr = (dma_hw->ch[ch_wr].write_addr - (uint32_t)wr_ring) / 4 % WR_RING_WORDS;
    while (wr_rd != wr) {
        uint32_t v = wr_ring[wr_rd];
        wr_rd = (wr_rd + 1) % WR_RING_WORDS;
        if (wr_first) { wr_first = false; continue; }   // partial first interval
        // the PIO counts X down from 0xFFFFFFFF, 2 cycles per decrement plus
        // 3 cycles of loop overhead per edge (see floppy.pio, test_mfm.c)
        uint32_t ticks = 2 * ~v + 3;
        mfm_decoder_feed_flux(&wr_dec, mfm_pll_cells(&wr_pll, ticks));
    }
}

static void write_end(void) {
    if (!drive.writing) return;
    pio_sm_set_enabled(pio, sm_wr, false);
    wr_end_pending = true;     // finished in the main loop
}

static void finish_write(void) {
    // let the DMA empty the RX FIFO into the ring (it does so within ns)
    absolute_time_t until = make_timeout_time_us(500);
    while (!pio_sm_is_rx_fifo_empty(pio, sm_wr) && !time_reached(until)) tight_loop_contents();
    write_drain();
    uint32_t s = save_and_disable_interrupts();
    drive.writing = false;
    wr_end_pending = false;
    restore_interrupts(s);
    drive.writes++;
}

static void abort_write(void) {
    uint32_t s = save_and_disable_interrupts();
    if (drive.writing) {
        pio_sm_set_enabled(pio, sm_wr, false);
        fl_write_errors++;
    }
    drive.writing = false;
    wr_end_pending = false;
    restore_interrupts(s);
}

// ------------------------------------------------------------------ GPIO IRQ
static void gpio_cb(uint gpio, uint32_t ev) {
    switch (gpio) {
    case PIN_STEP:
        if (ev & GPIO_IRQ_EDGE_RISE) on_step();
        break;
    case PIN_SIDE:
        drive.side = gpio_get(PIN_SIDE) ? 1 : 0;   // the stream follows in the main loop
        break;
    case PIN_WGATE:
        if (gpio_get(PIN_WGATE)) write_begin();
        else write_end();
        break;
    default:
        update_select();
        break;
    }
}

// ------------------------------------------------------------------ media / tracks
static void set_density(void) {
    // 16 PIO cycles per cell
    float div = (float)clock_get_hz(clk_sys) * geo.cell_ns / 1e9f / 16.0f;
    pio_sm_set_clkdiv(pio, sm_rd, div);
    track_words = geo.track_cells / 32;
    rev_us = geo.rev_us ? geo.rev_us : 200000;
}

static void media_service(void) {
    if (seen_media == drive.media_gen) return;
    uint32_t gen = drive.media_gen;
    __dmb();
    abort_write();
    stream_stop();
    mfm_cyl = -1;
    drive.busy_cyl = -1;
    if (drive.inserted) {
        geo = drive.geom;
        set_density();
    }
    seen_media = gen;
    apply_outputs();
    __dmb();
    drive.media_ack = gen;
}

static void config_service(void) {
    if (seen_cfg == drive.cfg_gen) return;
    uint32_t s = cache_lock();
    seen_cfg = drive.cfg_gen;
    cfg = drive.cfg;
    cache_unlock(s);
    uint32_t i = save_and_disable_interrupts();
    update_select();
    restore_interrupts(i);
}

// make sure the stream plays the cylinder under the head
static void track_service(void) {
    if (!drive.inserted) {
        stream_stop();
        mfm_cyl = -1;
        drive.busy_cyl = -1;
        return;
    }
    if (drive.writing || wr_end_pending) return;
    int want = drive.cyl;
    if (mfm_cyl == want) {
        if (!streaming) {                       // e.g. stopped by a seek that came back
            uint32_t s = save_and_disable_interrupts();
            stream_start_locked(drive.side, rotation_word_offset());
            restore_interrupts(s);
        }
        return;
    }
    stream_stop();
    mfm_cyl = -1;
    if (want >= geo.cyls) {                     // beyond the image: unformatted track
        drive.want_cyl = -1;
        drive.busy_cyl = -1;
        return;
    }
    drive.want_cyl = (int16_t)want;
    uint32_t st = cache_lock();
    int i = cache_find(want);
    bool ok = i >= 0 && drive.slot[i].valid;
    if (ok) drive.busy_cyl = (int16_t)want;      // pin the slot while we read it
    cache_unlock(st);
    if (!ok) return;                            // core 0 is loading it
    for (int h = 0; h < 2; h++) {
        if (h < geo.heads)
            mfm_encode_track(&geo, (uint8_t)want, (uint8_t)h,
                             drive.slot[i].data + (uint32_t)h * geo.spt * SECTOR_SIZE,
                             mfm_buf[h], &mfm_map[h]);
        else
            memset(mfm_buf[h], 0, sizeof mfm_buf[h]);
    }
    mfm_cyl = (int16_t)want;                    // next pass starts it if the head is here
}

static void idle_index(void) {
    // no stream (seek, loading, beyond the image): keep the disk "rotating"
    if (streaming || !drive.inserted) return;
    uint32_t s = save_and_disable_interrupts();
    if (time_us_64() - last_index_us >= rev_us) index_pulse();
    restore_interrupts(s);
}

// ------------------------------------------------------------------ init
static void init_pins(void) {
    const uint outs[] = {PIN_PIN2_OUT, PIN_INDEX, PIN_TRK00, PIN_WPT, PIN_PIN34};
    for (unsigned i = 0; i < sizeof outs / sizeof outs[0]; i++) {
        gpio_init(outs[i]);
        gpio_put(outs[i], 0);
        gpio_set_dir(outs[i], GPIO_OUT);
    }
    const uint ins[] = {PIN_PIN2_IN, PIN_SEL0, PIN_SEL1, PIN_SEL2, PIN_SEL3, PIN_MOTOR, PIN_DIR,
                        PIN_STEP, PIN_WDATA, PIN_WGATE, PIN_SIDE};
    for (unsigned i = 0; i < sizeof ins / sizeof ins[0]; i++) {
        gpio_init(ins[i]);
        gpio_set_dir(ins[i], GPIO_IN);
        gpio_disable_pulls(ins[i]);      // driven by LVC14 push-pull outputs
    }
}

static void init_pio_dma(void) {
    // ---- RDATA
    off_rd = pio_add_program(pio, &rdata_program);
    sm_rd = pio_claim_unused_sm(pio, true);
    pio_sm_config c = rdata_program_get_default_config(off_rd);
    sm_config_set_sideset_pins(&c, PIN_RDATA);
    sm_config_set_out_shift(&c, false, true, 32);      // MSB first, autopull
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    pio_gpio_init(pio, PIN_RDATA);
    pio_sm_set_consecutive_pindirs(pio, sm_rd, PIN_RDATA, 1, true);
    pio_sm_init(pio, sm_rd, off_rd, &c);
    pio_sm_set_pins(pio, sm_rd, 0);

    // ---- WDATA
    off_wr = pio_add_program(pio, &wdata_program);
    sm_wr = pio_claim_unused_sm(pio, true);
    c = wdata_program_get_default_config(off_wr);
    sm_config_set_jmp_pin(&c, PIN_WDATA);
    sm_config_set_in_shift(&c, false, true, 32);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);
    sm_config_set_clkdiv(&c, 1.0f);
    pio_sm_init(pio, sm_wr, off_wr, &c);

    // ---- DMA: data channel streams the track, control channel reloads it
    ch_data = dma_claim_unused_channel(true);
    ch_ctrl = dma_claim_unused_channel(true);
    dma_channel_config d = dma_channel_get_default_config(ch_data);
    channel_config_set_transfer_data_size(&d, DMA_SIZE_32);
    channel_config_set_read_increment(&d, true);
    channel_config_set_write_increment(&d, false);
    channel_config_set_dreq(&d, pio_get_dreq(pio, sm_rd, true));
    channel_config_set_chain_to(&d, ch_data);          // enabled in stream_start
    dma_channel_configure(ch_data, &d, &pio->txf[sm_rd], mfm_buf[0], 1, false);

    // writes {count, read address} to AL3_TRANS_COUNT / AL3_READ_ADDR_TRIG
    dma_channel_config k = dma_channel_get_default_config(ch_ctrl);
    channel_config_set_transfer_data_size(&k, DMA_SIZE_32);
    channel_config_set_read_increment(&k, true);
    channel_config_set_write_increment(&k, true);
    dma_channel_configure(ch_ctrl, &k, &dma_hw->ch[ch_data].al3_transfer_count, reload, 2, false);

    irq_set_exclusive_handler(DMA_IRQ_0, dma_irq);
    irq_set_enabled(DMA_IRQ_0, true);

    // ---- write capture ring (endless transfer, wraps every 32 KiB)
    ch_wr = dma_claim_unused_channel(true);
    dma_channel_config w = dma_channel_get_default_config(ch_wr);
    channel_config_set_transfer_data_size(&w, DMA_SIZE_32);
    channel_config_set_read_increment(&w, false);
    channel_config_set_write_increment(&w, true);
    channel_config_set_ring(&w, true, 15);
    channel_config_set_dreq(&w, pio_get_dreq(pio, sm_wr, false));
    dma_channel_configure(ch_wr, &w, wr_ring, &pio->rxf[sm_wr],
                          dma_encode_endless_transfer_count(), true);
}

void floppy_core1_main(void) {
    pool = alarm_pool_create_with_unused_hardware_alarm(8);
    init_pins();
    init_pio_dma();
    cfg = drive.cfg;
    seen_cfg = drive.cfg_gen;

    const uint irq_pins[] = {PIN_SEL0, PIN_SEL1, PIN_SEL2, PIN_SEL3, PIN_MOTOR, PIN_SIDE, PIN_WGATE};
    gpio_set_irq_enabled_with_callback(PIN_STEP, GPIO_IRQ_EDGE_RISE, true, gpio_cb);
    for (unsigned i = 0; i < sizeof irq_pins / sizeof irq_pins[0]; i++)
        gpio_set_irq_enabled(irq_pins[i], GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);
    drive.side = gpio_get(PIN_SIDE) ? 1 : 0;
    uint32_t s = save_and_disable_interrupts();
    update_select();
    restore_interrupts(s);

    for (;;) {
        drive.heartbeat++;
        config_service();
        media_service();
        if (drive.writing) write_drain();
        if (wr_end_pending) finish_write();
        side_service();
        track_service();
        idle_index();
    }
}

// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// spy.c -- Spy Hunter's board (spy.h). The two Z80s are lib/z80lite's, which
// run whole instructions. The main one runs from one event to the next (a
// VBLANK, a CTC channel's end), and anything it writes whose time matters
// ends its slice, so the write is made at its own time. The SSIO's runs
// behind it, up to each byte the main one sends it.
#include "spy.h"

#include <string.h>

#include "hot.h"
#include "z80lite/z80lite.h"


uint8_t spy_rom[0xE000];
uint8_t spy_snd_rom[0x2000];
uint8_t spy_csd_rom[0x8000];
spy_t spy;

static z80lite_t mz, sz;
static uint64_t mt, st;                 // the two Z80s' times
#ifdef SPY_HOOKS
void (*spy_ay_hook)(int chip, unsigned addr, uint8_t v, uint64_t t);
void (*spy_csd_hook)(uint64_t t, uint8_t data);
#endif

#define NEVER UINT64_MAX

// ---- the CTC ------------------------------------------------------------------------------
// The game uses channel 0 as a timer (a moment after each VBLANK), 1 as a
// timer (125 Hz: the controls), and 3 as a counter of VBLANKs. The daisy
// chain needs no RETI here: a channel's routine only lets interrupts in
// where the ones above it may interrupt it, and channel 3's waits there for
// channel 0's.
enum { C_INT = 0x80, C_COUNTER = 0x40, C_PRE256 = 0x20, C_CONST = 0x04, C_RESET = 0x02, C_CONTROL = 0x01 };
typedef struct {
    uint8_t mode;
    uint16_t tc, down;
    uint64_t next;                      // the timer's next end
    uint32_t period;
} ctc_t;
static ctc_t ctc[4];
static uint8_t ctc_vec, ctc_pend;       // the channels with an interrupt waiting, a bit each

static void ctc_line(void) { z80lite_set_irq(&mz, ctc_pend != 0); }

static void ctc_reset(void) {
    for (int i = 0; i < 4; i++) ctc[i] = (ctc_t){.mode = C_RESET, .tc = 0x100, .next = NEVER};
    ctc_pend = 0;
    ctc_line();
}

static void ctc_write(int n, uint8_t d, uint64_t t) {
    ctc_t *const c = &ctc[n];
    if (c->mode & C_CONST) {
        c->tc = d ? d : 0x100;
        c->mode &= (uint8_t)~(C_CONST | C_RESET);
        c->down = c->tc;
        c->next = NEVER;
        if (!(c->mode & C_COUNTER)) {
            c->period = (uint32_t)c->tc * (c->mode & C_PRE256 ? 256u : 16u) * SPY_MAIN_U;
            c->next = t + c->period;
        }
    } else if (d & C_CONTROL) {
        if (d & C_RESET) c->next = NEVER;
        c->mode = d;
        if (!(d & C_INT)) ctc_pend &= (uint8_t)~(1u << n);
        ctc_line();
    } else if (n == 0) {
        ctc_vec = d & 0xF8;
    }
}

static void ctc_end(int n) {
    if (ctc[n].mode & C_INT) ctc_pend |= (uint8_t)(1u << n);
    ctc[n].down = ctc[n].tc;
    ctc_line();
}

static uint8_t HOT(main_ack)(z80lite_t *z) {
    (void)z;
    for (int n = 0; n < 4; n++) {
        if (ctc_pend & 1u << n) {
            ctc_pend &= (uint8_t)~(1u << n);
            ctc_line();
            return (uint8_t)(ctc_vec + n * 2);
        }
    }
    return ctc_vec;
}

// ---- the main Z80 -------------------------------------------------------------------------
static uint64_t vblank_at;              // the next VBLANK
static uint8_t watchdog;                // VBLANKs since the game last reset it
static bool waiting, no_wait;           // in the loop that waits for the VBLANK's interrupt (3CF9)
static struct { uint8_t port, v, n; } out_q;        // the write that ended the slice

static uint8_t HOT(main_rd)(z80lite_t *z, uint16_t a) {
    (void)z;
    if (a < 0xE800) return spy.vid[a & 0x7FF];
    if (a < 0xF000) return spy.alpha[a & 0x3FF];
    if (a < 0xF800) return spy.work[a & 0x7FF];
    if (a < 0xFA00) return spy.spr[a & 0x1FF];
    return 0xFF;                        // (the palette is written only)
}

static void HOT(main_wr)(z80lite_t *z, uint16_t a, uint8_t v) {
    (void)z;
    if (a < 0xE000) return;
    if (a < 0xE800) spy.vid[a & 0x7FF] = v;
    else if (a < 0xF000) spy.alpha[a & 0x3FF] = v;
    else if (a < 0xF800) spy.work[a & 0x7FF] = v;
    else if (a < 0xFA00) spy.spr[a & 0x1FF] = v;
    else if ((a & 0xFE00) == 0xFA00) spy.pal[(a & 0x7F) >> 1] = (uint16_t)(v | (a & 1) << 8);
}

static uint8_t status_polls;            // slices to keep short: the main CPU is waiting for the SSIO

static uint8_t HOT(main_in)(z80lite_t *z, uint16_t port) {
    (void)z;
    const uint32_t in = spy.in;
    const uint8_t p = (uint8_t)port;
    if (p >= 0x20) return 0xFF;
    switch (p & 7) {
        case 0:
            return (uint8_t)~((in & SPY_COIN1 ? 0x01 : 0) | (in & SPY_COIN2 ? 0x02 : 0) | (in & SPY_GEAR ? 0x10 : 0) |
                              (in & SPY_TILT ? 0x20 : 0) | (in & SPY_SERVICE ? 0x40 : 0) | (in & SPY_TEST ? 0x80 : 0));
        case 1: return (uint8_t)~(in >> 8 & 0x1F);              // (the CSD's status, bits 5-6, is its DAC's noise: nothing reads it)
        case 2: return spy.op4 & 0x40 ? 0xFF : spy.adc;         // the ADC, its RD line low
        case 3: return spy.dips;
        case 7:
            status_polls = 8;
            return spy.status;
    }
    return 0xFF;
}

static void HOT(main_out)(z80lite_t *z, uint16_t port, uint8_t v) {
    const uint8_t p = (uint8_t)port;
    if (p == 0xE0) {
        watchdog = 0;
        // 3CF9: LD A,(F38F) / OUT (E0),A / CP 1 / JR C,3CF9: nothing to do
        // until the interrupt counts F38F, so the rest of the slice can pass
        if (v == 0 && spy.work[0x38F] == 0 && !no_wait && z->pc.w == 0x3CFE) {
            waiting = true;
            z80lite_abort(z);
        }
    } else if (p == 0x84) {
        spy.sx = (uint16_t)((spy.sx & 0x700) | v);
    } else if (p == 0x85) {
        spy.sx = (uint16_t)((spy.sx & 0xFF) | (v & 7) << 8);
        spy.sy = (uint16_t)((spy.sy & 0xFF) | (v & 0x80) << 1);
    } else if (p == 0x86) {
        spy.sy = (uint16_t)((spy.sy & 0x100) | v);
    } else if (p == 0x00) {
        spy.coins = v;
    } else if (p == 0x04 || (p & 0xFC) == 0x1C || (p & 0xFC) == 0xF0) {
        out_q.port = p;
        out_q.v = v;
        out_q.n = 1;
        z80lite_abort(z);
    }
}

// op4 (port 04): the analog inputs' switch, the ADC's lines, the lamps' latch, and the sound board's
// 4 bits and interrupt
static void op4_write(uint8_t v, uint64_t t) {
    const uint8_t was = spy.op4;
    spy.op4 = v;
    spy.mux = v >> 7;
    if (!(was & 0x40) && (v & 0x40)) spy.adc = spy.mux ? spy.wheel : spy.gas;       // WR rises: a conversion
    if ((was & 0x20) && !(v & 0x20)) {                                             // a lamp: number in bits 0-2, on in 3
        const uint8_t m = (uint8_t)(1u << (v & 7));
        spy.lamps = v & 8 ? spy.lamps | m : spy.lamps & (uint8_t)~m;
    }
    if ((was & 0x10) && !(v & 0x10)) {
#ifdef SPY_HOOKS
        if (spy_csd_hook) spy_csd_hook(t, v & 0x0F);
#endif
        snd_csd(t, v & 0x0F);
    }
}

// ---- the SSIO's Z80 -----------------------------------------------------------------------
// Its interrupt: a 50 kHz clock (every 40 of its cycles) into a 7-bit
// counter whose bit 6 is the line. A read of E000 clears the counter.
static uint64_t irq_at;                 // the line's next change
static uint8_t irq_up;
static struct { uint8_t what, chip, v; } snd_q;     // what ended the slice: 1 an AY's data, 2 the interrupt's clear
#define SND_CLOCK (40u * SPY_SSIO_U)
#define CHUNK 160                       // cycles at a time

static uint8_t HOT(ssio_rd)(z80lite_t *z, uint16_t a) {
    switch (a >> 12) {
        case 0x8: return spy.snd_ram[a & 0x3FF];
        case 0x9: return spy.latch[a & 3];
        case 0xA: return (a & 3) == 1 ? snd_ay_r(0) : 0xFF;
        case 0xB: return (a & 3) == 1 ? snd_ay_r(1) : 0xFF;
        case 0xE:
            snd_q.what = 2;
            irq_up = 0;
            z80lite_set_irq(z, 0);
            z80lite_abort(z);
            return 0xFF;
    }
    return a < 0x4000 ? 0 : 0xFF;       // (the empty half of the ROM's space; F000 the DIP switches, all off)
}

static void HOT(ssio_wr)(z80lite_t *z, uint16_t a, uint8_t v) {
    const int chip = (a >> 12) - 0xA;
    if (a >> 12 == 0x8) {
        spy.snd_ram[a & 0x3FF] = v;
    } else if (chip == 0 || chip == 1) {
        if ((a & 3) == 0) {
            snd_ay_addr(chip, v);
#ifdef SPY_HOOKS
            if (spy_ay_hook) spy_ay_hook(chip, a, v, st);
#endif
        } else if ((a & 3) == 2) {
            snd_q.what = 1;
            snd_q.chip = (uint8_t)chip;
            snd_q.v = v;
            z80lite_abort(z);
        }
    } else if (a >> 12 == 0xC) {
        spy.status = v;
    }
}

static void HOT(ssio_run_to)(uint64_t t) {
    while (st < t) {
        const uint64_t to = irq_at < t ? irq_at : t;
        if (to > st) {
            int n = (int)((to - st) / SPY_SSIO_U);
            if (n >= 29 && sz.pc.w >= 0x010B && sz.pc.w <= 0x010F && !spy.snd_ram[0x374] && !irq_up && sz.af.w == 0x0044) {
                // 010B: LD A,(8374) / OR A / JR Z,010B: it waits for its
                // interrupt. Whole turns (29 cycles, 3 opcodes) pass at once,
                // from anywhere in it once OR A has seen the 0 (AF is 0044).
                const int turns = n / 29;
                st += (uint64_t)turns * 29 * SPY_SSIO_U;
                sz.r = (uint8_t)(sz.r + turns * 3);
                n -= turns * 29;
            }
            if (n > CHUNK) n = CHUNK;   // (to look for the loop again soon)
            if (n) st += (uint64_t)z80lite_run(&sz, n) * SPY_SSIO_U;
            else if (to == t) break;    // (less than a cycle left: next time)
            else st = to;
        }
        if (snd_q.what == 1) {
            const uint64_t w = st - 3 * SPY_SSIO_U;     // (LD (nn),A and LD (HL),A write in their last 3 cycles)
#ifdef SPY_HOOKS
            if (spy_ay_hook) spy_ay_hook(snd_q.chip, 0xA002 + snd_q.chip * 0x1000, snd_q.v, w);
#endif
            snd_ay_w(snd_q.chip, snd_q.v, w);
        } else if (snd_q.what == 2) {
            irq_at = ((st - 3 * SPY_SSIO_U) / SND_CLOCK + 64) * SND_CLOCK;
        }
        snd_q.what = 0;
        if (st >= irq_at) {
            irq_up ^= 1;
            z80lite_set_irq(&sz, irq_up);
            irq_at += 64 * SND_CLOCK;
        }
    }
}

// ---- power on, and the watchdog's reset -----------------------------------------------------
static void reset(void) {
    z80lite_reset(&mz);
    z80lite_reset(&sz);
    ctc_reset();
    z80lite_set_irq(&sz, 0);
    irq_up = 0;
    irq_at = (st / SND_CLOCK + 64) * SND_CLOCK;
    memset(spy.latch, 0, sizeof spy.latch);
    spy.status = 0;
    watchdog = 0;
    waiting = no_wait = false;
    out_q.n = snd_q.what = 0;
}

void spy_init(void) {
    z80lite_init(&mz);
    mz.rom = spy_rom;
    mz.rom_base = 0;
    mz.rom_size = sizeof spy_rom;
    mz.ram = spy.work;
    mz.ram_base = 0xF000;
    mz.ram_size = sizeof spy.work;
    mz.rd = main_rd;
    mz.wr = main_wr;
    mz.in = main_in;
    mz.out = main_out;
    mz.ack = main_ack;
    z80lite_init(&sz);
    sz.rom = spy_snd_rom;
    sz.rom_base = 0;
    sz.rom_size = sizeof spy_snd_rom;
    sz.ram = spy.snd_ram;
    sz.ram_base = 0x8000;
    sz.ram_size = sizeof spy.snd_ram;
    sz.rd = ssio_rd;
    sz.wr = ssio_wr;
    mt = st = 0;
    vblank_at = SPY_FRAME_U - 1;        // (just before, as MAME's: its frame is a whole number of attoseconds)
    reset();
    snd_init();
}

uint64_t spy_time(void) { return mt; }

void spy_snapshot(spy_pic_t *p) {
    memcpy(p->vid, spy.vid, sizeof p->vid);
    memcpy(p->alpha, spy.alpha, sizeof p->alpha);
    memcpy(p->spr, spy.spr, sizeof p->spr);
    memcpy(p->pal, spy.pal, sizeof p->pal);
    p->sx = spy.sx;
    p->sy = spy.sy;
    p->frame = spy.frames;
}

// ---- the main Z80's time ------------------------------------------------------------------
void HOT(spy_run_to)(uint64_t t) {
    while (mt < t) {
        // the next event
        uint64_t to = t;
        if (vblank_at < to) to = vblank_at;
        if (ctc[0].next < to) to = ctc[0].next;
        if (ctc[1].next < to) to = ctc[1].next;
        if (status_polls && to > mt + 8000) {           // (waiting for the SSIO: 333 cycles at a time)
            status_polls--;
            to = mt + 8000;
        }
        int n = to > mt ? (int)((to - mt) / SPY_MAIN_U) : 0;
        if (waiting && mz.irq) waiting = false;         // (an event came as the loop began: its interrupt is next)
        if (waiting) {
            // whole turns of the loop at 3CF9 (43 cycles, 4 opcodes), as many as fit before the event
            const int turns = n / 43;
            mt += (uint64_t)turns * 43 * SPY_MAIN_U;
            mz.r = (uint8_t)(mz.r + turns * 4);
            n -= turns * 43;
            waiting = false;
            watchdog = 0;
        }
        no_wait = n < 64;               // (the last turn runs step by step)
        if (n) {
            mt += (uint64_t)z80lite_run(&mz, n) * SPY_MAIN_U;
        } else if (to == t && vblank_at > t && ctc[0].next > t && ctc[1].next > t) {
            break;                      // (less than a cycle left, and no event: next time)
        }
        if (out_q.n) {
            const uint64_t w = mt - 4 * SPY_MAIN_U;     // (OUT writes in its last 4 cycles)
            const uint8_t p = out_q.port, v = out_q.v;
            out_q.n = 0;
            if (p == 0x04) {
                op4_write(v, w);
            } else if (p >= 0xF0) {
                ctc_write(p & 3, v, w);
            } else {
                ssio_run_to(w);
                spy.latch[p & 3] = v;
            }
        }
        if (status_polls) ssio_run_to(mt);
        // events: less than a cycle away, or past
        if (mt + SPY_MAIN_U > ctc[0].next) {
            ctc[0].next += ctc[0].period;
            ctc_end(0);
        }
        if (mt + SPY_MAIN_U > ctc[1].next) {
            ctc[1].next += ctc[1].period;
            ctc_end(1);
        }
        if (mt + SPY_MAIN_U > vblank_at) {
            vblank_at += SPY_FRAME_U;
            spy.frames++;
            ssio_run_to(mt);
            spy_vblank();
            if (!(ctc[3].mode & (C_RESET | C_CONST)) && (ctc[3].mode & C_COUNTER) && --ctc[3].down == 0) ctc_end(3);
            if (++watchdog > 16) {
                spy.resets++;
                reset();
            }
        }
    }
    ssio_run_to(t);
}

void spy_get_regs(int cpu, spy_regs_t *r) {
    const z80lite_t *const z = cpu ? &sz : &mz;
    *r = (spy_regs_t){z->pc.w, z->sp.w, z->af.w, z->bc.w, z->de.w, z->hl.w, z->ix.w, z->iy.w};
}

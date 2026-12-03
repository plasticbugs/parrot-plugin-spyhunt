// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// spycsd.c -- Spy Hunter's Cheap Squeak Deluxe. It's a 68000 with a DAC, and
// its program does one thing: it plays tunes as 8 voices, each a wave of 256
// bytes read at its own speed, added up 15,152 times a second. The program
// is that loop and a list reader, so here it's written out in C instead of
// run on a 68000. The tunes and waves are read from the player's own ROMs.
//
// A tune is a list of records in the ROM: how many samples, then 4 voices'
// waves and steps as words, and 4 voices as a wave's page and a note's
// number in a table. In a record's place can be an end (0), a jump (FFFC),
// a place to go one way the first time and another the second (FFFE, FFFD),
// or a second list played with an echo (FFF0). The addresses and the
// constants below are the program's, and the times MAME 0.288's.
#include "spycsd.h"

#include <string.h>

#include "hot.h"

#define T_SAMPLE  528                   // a sample, the 8 voices
#define T_RECORD  604                   // and a new record
#define T_ECHO    522                   // a sample with the echo
#define T_RECORD2 680                   // and a new record of its
#define T_QUIET   114
#define T_RAMP    7340                  // a step of the DAC towards its rest
#define EASE      0.9994f               // (a call of csd_mean, about 11,860 a second)
enum { NOTES = 0x280C, SWEEP = 0x1F00, TUNE = 0x28BE, ENDING = 0x73FE, ECHO_TUNE = 0x7726, AGAIN = 0x264E };

#ifdef CSD_TRACE
void (*csd_trace)(uint32_t t, unsigned level);
#endif

static inline uint16_t rw(const csd_t *c, uint16_t a) {
    a &= 0x7FFE;
    return (uint16_t)(c->rom[a] << 8 | c->rom[a + 1]);
}

// the next record (2422)
static void load(csd_t *c) {
    uint16_t p = c->seq;
    c->left = rw(c, p);
    p += 2;
    for (int i = 0; i < 4; i++, p += 4) {
        c->wave[i] = rw(c, p);
        c->step[i] = rw(c, (uint16_t)(p + 2));
    }
    for (int i = 4; i < 8; i++, p += 2) {
        const uint16_t w = rw(c, p);
        c->wave[i] = w & 0xFF00;
        c->step[i] = rw(c, (uint16_t)(NOTES + (w & 0xFF) * 2));
    }
    c->seq = p;
    c->mode = 1;
}

// the next record of the list with the echo (267A)
static void load2(csd_t *c) {
    uint16_t p = c->seq2;
    c->left = rw(c, p);
    p += 2;
    for (int i = 0; i < 4; i++, p += 4) {
        c->wave[i] = rw(c, p);
        c->step[i] = rw(c, (uint16_t)(p + 2));
    }
    for (int i = 4; i < 7; i++, p += 2) {
        const uint16_t w = rw(c, p);
        c->wave[i] = w & 0xFF00;
        c->step[i] = rw(c, (uint16_t)(NOTES + (w & 0xFF) * 2));
    }
    p += 2;                             // (its 8th voice follows the first one's wave, at a speed that moves)
    c->wave[7] = c->wave[0] & 0xFF00;
    const uint16_t ph = c->phase[0];
    uint16_t s = ph >> 7 & 2;
    s = (uint16_t)(ph & 0x8000 ? s - c->sweep : s + c->sweep) & 0x1FE;
    c->sweep = s;
    c->step[7] = rw(c, (uint16_t)(SWEEP + s));
    c->seq2 = p;
    c->mode = 2;
}

// from the start (23D6)
static void start(csd_t *c) {
    for (int i = 1; i < 7; i++) c->phase[i] = 0;
    memset(c->alt, 0, sizeof c->alt);
    c->seq = TUNE;
    load(c);
}

// the music is off (25B8): the ending, or quiet if it was to play once
static void over(csd_t *c) {
    if (c->once) {
        c->once = false;
        c->mode = 0;
    } else {
        c->seq = ENDING;
        load(c);
    }
}

// a place to go one way the first time, another the second: the new place
static uint16_t two_ways(csd_t *c, uint16_t p, bool *was) {
    *was = !*was;
    return rw(c, *was ? p : (uint16_t)(p + 2));
}

// the record is over (2528)
static void next_record(csd_t *c) {
    const uint16_t x = rw(c, c->seq), p = (uint16_t)(c->seq + 2);
    switch (x) {
        case 0: c->mode = 0; return;
        case 0xFFFC: case 0xFFFE: case 0xFFFD: case 0xFFF0:
            if (!c->on) {
                over(c);
                return;
            }
            if (x == 0xFFFC) c->seq = rw(c, p);
            else if (x == 0xFFFE) c->seq = two_ways(c, p, &c->alt[0]);
            else if (x == 0xFFFD) c->seq = two_ways(c, p, &c->alt[1]);
            else {
                c->seq = p;
                c->seq2 = ECHO_TUNE;
                load2(c);
                return;
            }
    }
    load(c);
}

// and one with the echo (27A2)
static void next_record2(csd_t *c) {
    const uint16_t x = rw(c, c->seq2), p = (uint16_t)(c->seq2 + 2);
    if (x == 0) {
        load(c);
        return;
    }
    if (x == 0xFFFC) c->seq2 = rw(c, p);
    else if (x == 0xFFFE) c->seq2 = two_ways(c, p, &c->alt[2]);
    else if (x == 0xFFFD) c->seq2 = two_ways(c, p, &c->alt[3]);
    load2(c);
}

void csd_init(csd_t *c, const uint8_t *rom) {
    *c = (csd_t){.rom = rom};
    for (int i = 0; i < 8; i++) c->wave[i] = 0x1500;
    memset(c->echo, 0x7F, sizeof c->echo);
    c->once = true;                     // it plays its tune once at power on
    c->level = 255;
    start(c);
    c->next = 12778004;                 // after its tests of the ROM and RAM
}

void csd_command(csd_t *c, uint32_t t, uint8_t v) {
    if ((uint8_t)(c->head - c->tail) == 8) return;      // (there are never more than one or two)
    c->q[c->head & 7].t = t;
    c->q[c->head & 7].v = v & 3;
    c->head++;
}

// the interrupt (2120): a command at t
static void obey(csd_t *c, uint32_t t, uint8_t v) {
    switch (v) {
        case 0:
            c->once = false;
            if (!c->on) {
                c->next += 256;
                return;
            }
            c->on = false;
            c->again = true;
            over(c);
            c->next = t + 1370;
            return;
        case 1:
            c->on = true;
            c->once = false;
            c->next += 276;
            return;
        case 2:
            c->once = true;
            c->on = c->again = false;
            start(c);
            c->next = t + 1517;
            return;
        case 3:
            c->on = c->once = c->again = false;
            c->d0 = (uint16_t)(c->level << 6);
            c->mode = 0;
            c->next = t + 390;
            return;
    }
}

// a write to the DAC, and when the next one is (false: a tune started instead)
static bool HOT(sample)(csd_t *c) {
    if (c->mode == 1) {
        const uint8_t *const rom = c->rom;
        unsigned s = 0;
        for (int i = 0; i < 8; i++) {
            c->phase[i] = (uint16_t)(c->phase[i] + c->step[i]);
            s += rom[(c->wave[i] + (c->phase[i] >> 8)) & 0x7FFF];
        }
        c->d0 = (uint16_t)(s << 4);
        c->level = (uint16_t)(s >> 2);
        c->next += T_SAMPLE;
        if (!--c->left) {
            next_record(c);
            c->next += c->mode ? T_RECORD : 278 - T_SAMPLE;
        }
    } else if (c->mode == 2) {
        const uint8_t *const rom = c->rom;
        c->phase[0] = (uint16_t)(c->phase[0] + c->step[0]);
        c->phase[1] = (uint16_t)(c->phase[1] + c->step[1]);
        c->phase[7] = (uint16_t)(c->phase[7] + c->step[7]);
        unsigned s = rom[(c->wave[0] + (c->phase[0] >> 8)) & 0x7FFF] * 2u;
        s += rom[(c->wave[1] + (c->phase[1] >> 8)) & 0x7FFF];
        const unsigned w = rom[(c->wave[7] + (c->phase[7] >> 8)) & 0x7FFF], e = w + c->echo[c->at];
        c->echo[c->at] = (uint8_t)(e >> 1);
        c->at = (c->at + 1) & 0x7FF;
        s += w + e;
        c->d0 = (uint16_t)(s << 4);
        c->level = s >> 2 & 0x3FF;
        c->next += T_ECHO;
        if (!--c->left) {
            next_record2(c);
            c->next += T_RECORD2;
        }
    } else {
        // quiet (25D8): the DAC goes to its rest a step at a time
        if (c->on) {
            if (c->again) {
                c->seq = rw(c, (uint16_t)(AGAIN + 2 + (c->phase[0] >> 8 & 0x0C)));      // (one of four places, by chance)
                load(c);
            } else {
                start(c);
            }
            c->next += 1400;
            return false;
        }
        if (c->once) {
            start(c);
            c->next += 1400;
            return false;
        }
        c->d0 &= 0xFF00;
        c->level = (uint16_t)((c->d0 >> 8) << 2 | (c->level & 3));
        if (c->d0 == 0x7F00) {
            c->next += T_QUIET;
        } else {
            c->d0 = (uint16_t)(c->d0 > 0x7F00 ? c->d0 - 0x100 : c->d0 + 0x100);
            c->next += T_RAMP;
        }
    }
    return true;
}

float HOT(csd_mean)(csd_t *c, uint32_t t1) {
    const uint32_t t0 = c->t;
    if (t1 == t0) return c->level;
    uint32_t t = t0, sum = 0;
    float ease = c->ease;
    for (;;) {
        if (c->head != c->tail && (int32_t)(c->q[c->tail & 7].t - t1) < 0 && (int32_t)(c->q[c->tail & 7].t - c->next) <= 0) {
            obey(c, c->q[c->tail & 7].t, c->q[c->tail & 7].v);
            c->tail++;
            continue;
        }
        if ((int32_t)(c->next - t1) >= 0) break;
        if (!c->mode && !c->on && !c->once && c->d0 == 0x7F00 && c->level >> 2 == 0x7F) {
            c->rest = true;
            c->next = t1;               // at rest: nothing until a command
            break;
        }
        sum += (uint32_t)c->level * (c->next - t);
        t = c->next;
        const int was = c->level;
        const bool wrote = sample(c);
        if (c->rest && wrote) {
            // The tunes' middle is 255 and the DAC's rest 508, so a tune's
            // start is a step of half the range: a loud pop. The step is
            // taken back here, and let go over about 0.15 s.
            c->rest = false;
            c->ease = (float)(was - c->level);
            ease = c->ease * (float)(t1 - t) / (float)(t1 - t0);
        }
#ifdef CSD_TRACE
        if (wrote && csd_trace) csd_trace(t, c->level);
#endif
    }
    sum += (uint32_t)c->level * (t1 - t);
    c->t = t1;
    c->ease *= EASE;
    return (float)sum / (float)(t1 - t0) + ease;
}

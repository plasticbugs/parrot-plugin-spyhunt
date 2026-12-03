// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// spycsd.h -- Spy Hunter's Cheap Squeak Deluxe: what its 68000 program does,
// written out in C (spycsd.c). Times are in the 68000's cycles (8 MHz) from
// power on, their low 32 bits.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    const uint8_t *rom;                 // its 32 KB: the tunes and the waves
    uint16_t phase[8], step[8], wave[8];    // the 8 voices (1C000, 1C010, 1C020)
    uint16_t left;                      // samples left of the record playing (1C030)
    uint16_t seq, seq2;                 // the tune's next record (1C032), and the one with the echo (1C034)
    uint16_t sweep, at;                 // the echo's: its slow step (1C036), and where it is (1C03A)
    uint16_t d0;                        // the last sample, shifted as it goes to the DAC
    uint8_t mode;                       // 0 quiet, 1 a tune, 2 with the echo
    bool on, once, again;               // the music's on (1C03C), play it once (1C03D), it has ended before (1C03E)
    bool alt[4];                        // each place to go two ways has gone the first (1C03F-1C042)
    uint16_t level;                     // the DAC now, 0-1023 (508 when it's quiet)
    bool rest;                          // it's quiet and settled
    float ease;                         // what's left of the step from there to a tune (csd_mean)
    uint32_t t, next;                   // the time now, and the next write to the DAC
    struct { uint32_t t; uint8_t v; } q[8];     // commands not reached yet
    uint8_t head, tail;
    uint8_t echo[0x800];                // 1C800
} csd_t;

void csd_init(csd_t *c, const uint8_t *rom);
// the main CPU's command (its low 2 bits: 0 the ending, 1 music on, 2 play it once, 3 quiet) at time t
void csd_command(csd_t *c, uint32_t t, uint8_t v);
// the DAC's mean level from c->t to t1, 0 to 1023, a tune's start eased
float csd_mean(csd_t *c, uint32_t t1);
#ifdef CSD_TRACE
extern void (*csd_trace)(uint32_t t, unsigned level);
#endif

// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// spysnd.c -- Spy Hunter's sound as the cart's samples: the SSIO board's two
// AY-3-8910s (lib/ay8910), each channel with the volume the board gives it,
// and the Cheap Squeak Deluxe's DAC (spycsd.c), mixed as MAME 0.288 mixes
// them (midway.cpp, csd.cpp, mcr3.cpp).
#include <string.h>

#include "arcade/arcdac.h"
#include "ay8910/ay8910.h"
#include "ay8910/aycart.h"
#include "hot.h"
#include "spy.h"
#include "spycsd.h"

#define AY_CLOCK   2000000u
#define U_A_TICK   (SPY_HZ / (AY_CLOCK / 8))            // 480
#define CSD_A_TICK (U_A_TICK / SPY_CSD_U)               // 32 of the 68000's cycles
// The console has one speaker and the cabinet two. Each AY goes to one of
// them (0.33), and the Cheap Squeak Deluxe to both (0.8 each): the sum.
#define GAIN_AY    0.33f
#define GAIN_CSD   1.6f
#define LEVELS     1500.0f                              // the DAC's levels for 1.0 of the board's output (tools/loudness.sh)

static ay8910_t ay[2];
static aycart_t cart;
static csd_t csd;

// Each AY channel goes through a switch that's closed for part of each 20
// us, longer for a larger number (0-15) from the AYs' ports. These are the
// 160ths of it, as the board's counters and PROM make them.
static const uint8_t duty[16] = {160, 160, 160, 160, 153, 151, 148, 145, 140, 134, 125, 112, 95, 72, 41, 0};
static float gain[6];                   // now, AY 0's A, B, C, then AY 1's
static uint8_t port[4];                 // the ports the gains come from: AY 0's A and B, AY 1's
static struct { uint32_t tick; uint8_t n, v; } pq[64];  // port writes not reached yet
static uint8_t ph, pt;
static uint64_t now_tick;               // the tick the board is at, for the port callback

static void gains(void) {
    const float k = port[3] & 0x80 ? 0.0f : GAIN_AY / 160.0f;           // (bit 7 of AY 1's port B: mute)
    gain[0] = k * duty[port[0] & 15];
    gain[1] = k * duty[port[0] >> 4];
    gain[2] = k * duty[port[1] & 15];
    gain[3] = k * duty[port[2] & 15];
    gain[4] = k * duty[port[2] >> 4];
    gain[5] = k * duty[port[3] & 15];
}

static void port_w(void *user, int p, uint8_t v) {
    const uint8_t n = (uint8_t)((user == &ay[1] ? 2 : 0) + p);
    if ((uint8_t)(ph - pt) == 64) {     // (full: the oldest now)
        port[pq[pt & 63].n] = pq[pt & 63].v;
        pt++;
    }
    pq[ph & 63].tick = (uint32_t)now_tick;
    pq[ph & 63].n = n;
    pq[ph & 63].v = v;
    ph++;
}

void snd_init(void) {
    memset(port, 0, sizeof port);
    ph = pt = 0;
    now_tick = 0;
    for (int i = 0; i < 2; i++) {
        const ay8910_config_t cfg = {.clock = AY_CLOCK, .type = AY8910_AY, .flags = AY8910_LEGACY_OUTPUT, .user = &ay[i], .port_w = port_w};
        ay8910_init(&ay[i], &cfg);
    }
    gains();
    csd_init(&csd, spy_csd_rom);
    aycart_init(&cart, ay[0].rate, ARC_PCM_PERIOD_T, ARC_PCM_N, ARC_CONSOLE_HZ, 2, 15.0f, LEVELS);
}

void HOT(snd_ay_addr)(int chip, uint8_t v) { ay8910_address_w(&ay[chip], v); }
uint8_t HOT(snd_ay_r)(int chip) { return ay8910_data_r(&ay[chip]); }
void HOT(snd_ay_w)(int chip, uint8_t v, uint64_t t) {
    now_tick = t / U_A_TICK + 1;
    ay8910_data_w(&ay[chip], now_tick, v);
}
void snd_csd(uint64_t t, uint8_t v) { csd_command(&csd, (uint32_t)(t / SPY_CSD_U), v); }

// The next n samples of the console's DAC, from the sound already made by
// the board (the plugin keeps the board ahead)
void HOT(snd_samples)(int16_t *pcm, int n) {
    for (int k = 0; k < n; k++) {
        float x = 0;
        for (int b = 0; b < cart.over; b++) {
            const int m = aycart_ticks(&cart);
            const uint32_t end = (uint32_t)ay[0].tick + (uint32_t)m;
            if (ph != pt && (int32_t)(pq[pt & 63].tick - end) < 0) {
                do {
                    port[pq[pt & 63].n] = pq[pt & 63].v;
                    pt++;
                } while (ph != pt && (int32_t)(pq[pt & 63].tick - end) < 0);
                gains();
            }
            float s[6] = {0, 0, 0, 0, 0, 0};
            ay8910_run(&ay[0], m, s);
            ay8910_run(&ay[1], m, s + 3);
            float y = 0;
            for (int i = 0; i < 6; i++) y += s[i] * gain[i];
            x += y / (float)m + csd_mean(&csd, end * CSD_A_TICK) * (GAIN_CSD * 2.0f / 1024.0f);
        }
        pcm[k] = aycart_sample(&cart, x / (float)cart.over);
    }
}

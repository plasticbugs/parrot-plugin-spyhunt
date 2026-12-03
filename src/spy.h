// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// spy.h -- Spy Hunter's board: the main Z80 with its CTC, ADC and latches,
// the SSIO sound board's Z80, and what the picture and sound are made from.
// Behaviour from MAME 0.288's mcr3.cpp, mcr_m.cpp, midway.cpp (SSIO),
// csd.cpp, z80ctc.cpp and adc0804.cpp (BSD-3-Clause, THIRD-PARTY.md).
//
// Times are in units of 1/120,000,000 s, kept in 64 bits from power on: 24 to
// a cycle of the main Z80 (5 MHz), 60 to one of the SSIO's (2 MHz), 15 to
// one of the Cheap Squeak Deluxe's 68000 (8 MHz), and 4,000,000 to a frame
// (30 Hz).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SPY_HZ      120000000u
#define SPY_MAIN_U  24u
#define SPY_SSIO_U  60u
#define SPY_CSD_U   15u
#define SPY_FRAME_U 4000000u

// the ROMs, filled before spy_init(). Text and picture ROMs are decoded by
// spyvid.c from where they are read.
extern uint8_t spy_rom[0xE000];         // the main Z80's 0000-DFFF
extern uint8_t spy_snd_rom[0x2000];     // the SSIO's 0000-1FFF
extern uint8_t spy_csd_rom[0x8000];     // the 68000's 00000-07FFF

// what a picture is made from, as it is at a VBLANK
typedef struct {
    uint8_t vid[0x800];                 // E000-E7FF: the background's tiles
    uint8_t alpha[0x400];               // E800-EBFF: the text
    uint8_t spr[0x200];                 // F800-F9FF: 128 sprites of 4 bytes
    uint16_t pal[64];                   // FA00-FA7F: 9 bits each, RRRBBBGGG (bits 8-6 red, 5-3 blue, 2-0 green)
    uint16_t sx, sy;                    // the background's scroll, in the board's doubled pixels' halves
    uint32_t frame;                     // the VBLANK's number
} spy_pic_t;

// the inputs, 1 pressed
enum {
    SPY_COIN1 = 1u << 0, SPY_COIN2 = 1u << 1, SPY_GEAR = 1u << 2, SPY_TILT = 1u << 3, SPY_SERVICE = 1u << 4, SPY_TEST = 1u << 5,
    SPY_OIL = 1u << 8, SPY_MISSILE = 1u << 9, SPY_START = 1u << 10, SPY_SMOKE = 1u << 11, SPY_GUN = 1u << 12,
};
#define SPY_WHEEL_LEFT  0x34            // the wheel's ends and middle, and the pedal's, as MAME's ports have them
#define SPY_WHEEL_MID   0x74
#define SPY_WHEEL_RIGHT 0xB4
#define SPY_GAS_UP      0x30
#define SPY_GAS_DOWN    0xFF

typedef struct {
    uint32_t in;                        // SPY_*
    uint8_t wheel, gas;                 // as the ADC reads them
    uint8_t dips;                       // IP3: bit 0 the game timer (1: 1:30), bit 1 demo sounds (0: on), the rest 1
    // RAM
    uint8_t vid[0x800], alpha[0x400], work[0x800], spr[0x200];
    uint16_t pal[64];
    // latches
    uint16_t sx, sy;
    uint8_t mux, op4, adc;
    uint8_t lamps;                      // bits 0-7: the weapons' lamps, as the 74LS259 has them
    uint8_t coins;                      // the coin meters' bits (port 00)
    // the SSIO's side
    uint8_t snd_ram[0x400], latch[4], status;
    // counts
    uint32_t frames;                    // VBLANKs since power on
    uint32_t resets;                    // the watchdog's
} spy_t;
extern spy_t spy;

void spy_init(void);                    // power on; spy.work (the NVRAM too) must be set before: 0s, or a save's
void spy_run_to(uint64_t t);            // the main Z80 (and the SSIO's, behind it) until t
uint64_t spy_time(void);                // the main Z80's time
void spy_snapshot(spy_pic_t *p);        // the picture as it is now
void spy_vblank(void);                  // the plugin's: called at each VBLANK, inside spy_run_to

// spysnd.c: the two AYs and the Cheap Squeak Deluxe, as samples
void snd_init(void);
void snd_ay_w(int chip, uint8_t v, uint64_t t);                 // the data port, at time t
uint8_t snd_ay_r(int chip);
void snd_ay_addr(int chip, uint8_t v);
void snd_csd(uint64_t t, uint8_t data);                         // the 68000's interrupt, with the main CPU's 4 bits
void snd_samples(int16_t *pcm, int n);                          // the next n samples

// for the tests: the CPUs' registers
typedef struct { uint16_t pc, sp, af, bc, de, hl, ix, iy; } spy_regs_t;
void spy_get_regs(int cpu, spy_regs_t *r);      // 0 the main Z80, 1 the SSIO's
#ifdef SPY_HOOKS
extern void (*spy_ay_hook)(int chip, unsigned addr, uint8_t v, uint64_t t);
extern void (*spy_csd_hook)(uint64_t t, uint8_t data);
#endif

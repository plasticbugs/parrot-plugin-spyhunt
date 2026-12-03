// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// spyvid.h -- Spy Hunter's picture for the console, and its ROMs.
//
// The board's picture is 480 x 480, shown turned a quarter (its x goes down
// the screen). The background and the text are drawn with doubled pixels, and
// sprites stand at even places, so everything here is at half that: 240 x
// 240, u across from the left and v down from the top. The graphics are kept
// turned, a line of them being a line across the screen.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "arcade/arcroms.h"
#include "spy.h"

extern uint8_t vid_bg[128][32][8];      // a tile is 16 across and 32 down, 4 bits a pixel, the left one high
extern uint8_t vid_spr[256][16][8];     // a sprite is 16 x 16, the same
extern uint8_t vid_alpha[256][8];       // a character is 8 x 8, 1 bit a pixel, in one colour:
extern uint8_t vid_alpha_pen[256];      // 1 green, 2 blue, 3 white (0: an empty one)

// ---- the console's picture ------------------------------------------------------------------
// 240 x 240 comes to 192 x 192 (4 of every 5 lines and columns), in the
// middle of the console's 256 across. The text is drawn over it at its own
// size, so it can be read.
#define VID_W    192
#define VID_LEFT 32
void vid_ready(void);                           // once the ROMs are decoded: the sprites brought to 13 x 13
void vid_begin(const spy_pic_t *p);             // a new picture: its colours, scroll and sprites worked out
void vid_band(const spy_pic_t *p, int band, uint8_t px[8][256]);        // 8 lines of it, TMS9918 colours

// ---- the ROMs ---------------------------------------------------------------------------
// In groups, so a small scratch buffer is enough: ROM_SCRATCH for a group's
// files, and a zip's packed pieces after them.
#define ROM_GROUPS  14
#define ROM_FILES   25
#define ROM_SCRATCH 0x4000
#define ROM_ROOM    (ROM_SCRATCH + 0x9000)      // and the biggest ROM packed, the same unpacked, and a directory
int rom_group(int g, arc_rom_t *roms, uint8_t *scratch);        // group g's files (8 at most), and where they go
void rom_decode(int g, const uint8_t *scratch);                 // once they're all there

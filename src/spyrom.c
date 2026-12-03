// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// spyrom.c -- Spy Hunter's ROMs (MAME's set "spyhunt"): which files, and how
// the graphics in them are laid out, as MAME 0.288's mcr3.cpp has them. The
// program ROMs go where the CPUs read them, and the graphics are turned and
// brought to half size (spyvid.h).
#include <string.h>

#include "spyvid.h"

uint8_t vid_bg[128][32][8];
uint8_t vid_spr[256][16][8];
uint8_t vid_alpha[256][8];
uint8_t vid_alpha_pen[256];

static const struct { uint8_t group; const char *name; uint32_t size, crc; uint8_t *base; uint32_t at; } files[ROM_FILES] = {
    {14, "spy-hunter_cpu_pg0_2-9-84.6d", 0x2000, 0x1721b88f, spy_rom, 0x0000},
    {14, "spy-hunter_cpu_pg1_2-9-84.7d", 0x2000, 0x909d044f, spy_rom, 0x2000},
    {14, "spy-hunter_cpu_pg2_2-9-84.8d", 0x2000, 0xafeeb8bd, spy_rom, 0x4000},
    {14, "spy-hunter_cpu_pg3_2-9-84.9d", 0x2000, 0x5e744381, spy_rom, 0x6000},
    {14, "spy-hunter_cpu_pg4_2-9-84.10d", 0x2000, 0xa3033c15, spy_rom, 0x8000},
    {13, "spy-hunter_cpu_pg5_2-9-84.11d", 0x4000, 0x88aa1e99, spy_rom, 0xA000},     // (its halves swapped after)
    {14, "spy-hunter_snd_0_sd_11-18-83.a7", 0x1000, 0xc95cf31e, spy_snd_rom, 0x0000},
    {14, "spy-hunter_snd_1_sd_11-18-83.a8", 0x1000, 0x12aaa48e, spy_snd_rom, 0x1000},
    {0, "spy-hunter_cs_deluxe_u7_a_11-18-83.u7", 0x2000, 0x6e689fe7, 0, 0x0000},
    {0, "spy-hunter_cs_deluxe_u17_b_11-18-83.u17", 0x2000, 0x0d9ddce6, 0, 0x2000},
    {1, "spy-hunter_cs_deluxe_u8_c_11-18-83.u8", 0x2000, 0x35563cd0, 0, 0x0000},
    {1, "spy-hunter_cs_deluxe_u18_d_11-18-83.u18", 0x2000, 0x63d3f5b1, 0, 0x2000},
    {2, "spy-hunter_cpu_bg0_11-18-83.3a", 0x2000, 0xdea34fed, 0, 0x0000},
    {2, "spy-hunter_cpu_bg2_11-18-83.5a", 0x2000, 0xba0fd626, 0, 0x2000},
    {3, "spy-hunter_cpu_bg1_11-18-83.4a", 0x2000, 0x8f64525f, 0, 0x0000},
    {3, "spy-hunter_cpu_bg3_11-18-83.6a", 0x2000, 0x7b482d61, 0, 0x2000},
    {4, "spy-hunter_cpu_alpha-n_11-18-83", 0x1000, 0x936dc87f, 0, 0x0000},
    {5, "spy-hunter_video_1fg_11-18-83.a7", 0x4000, 0x9fe286ec, 0, 0},
    {6, "spy-hunter_video_0fg_11-18-83.a8", 0x4000, 0x292c5466, 0, 0},
    {7, "spy-hunter_video_3fg_11-18-83.a5", 0x4000, 0xb894934d, 0, 0},
    {8, "spy-hunter_video_2fg_11-18-83.a6", 0x4000, 0x62c8bfa5, 0, 0},
    {9, "spy-hunter_video_5fg_11-18-83.a3", 0x4000, 0x2d9fbcec, 0, 0},
    {10, "spy-hunter_video_4fg_11-18-83.a4", 0x4000, 0x7ca4941b, 0, 0},
    {11, "spy-hunter_video_7fg_11-18-83.a1", 0x4000, 0x940fe17e, 0, 0},
    {12, "spy-hunter_video_6fg_11-18-83.a2", 0x4000, 0x8cb8a066, 0, 0},
};

void rom_group(int g, rom_load_t *l, uint8_t *spare) {
    l->n = 0;
    for (int i = 0; i < ROM_FILES; i++) {
        if (files[i].group != g) continue;
        l->roms[l->n++] = (arc_rom_t){files[i].name, files[i].size, files[i].crc, (files[i].base ? files[i].base : spy_rom) + files[i].at};
    }
    if (g < 13) {                       // to the start of spy_rom (16 KB at most), and decoded from there
        l->buf = spy_rom + 0x4000;
        l->max = sizeof spy_rom - 0x4000;
    } else if (g == 13) {               // the last of the program, in place
        l->buf = spy_rom;
        l->max = 0xA000;
    } else {                            // and the rest of it
        l->buf = spare;
        l->max = ROM_SPARE;
    }
}

// 4 of a sprite's pixels (2 x 2) as one: the pen most of the drawn ones
// have, or clear if fewer than two are drawn. Pens 0 and 8 aren't drawn
// (8 covers what's behind it, so it stays apart from 0).
static unsigned half4(const unsigned p[4]) {
#ifdef SPY_TOP_LEFT
    return p[0];                        // (for the test against MAME's picture)
#endif
    unsigned best = 0, most = 0, drawn = 0, mask = 0;
    for (int i = 0; i < 4; i++) {
        if (p[i] == 0) continue;
        if (p[i] == 8) {
            mask++;
            continue;
        }
        drawn++;
        unsigned n = 0;
        for (int k = 0; k < 4; k++) n += p[k] == p[i];
        if (n > most) {
            most = n;
            best = p[i];
        }
    }
    return drawn >= 2 ? best : mask >= 2 ? 8 : 0;
}

static void put4(uint8_t *line, unsigned x, unsigned pen) {
    line[x >> 1] = (uint8_t)(x & 1 ? (line[x >> 1] & 0xF0) | pen : (line[x >> 1] & 0x0F) | pen << 4);
}

void rom_decode(int g) {
    const uint8_t *const s = spy_rom;
    if (g == 13) {
        for (uint32_t i = 0; i < 0x2000; i++) {
            const uint8_t t = spy_rom[0xA000 + i];
            spy_rom[0xA000 + i] = spy_rom[0xC000 + i];
            spy_rom[0xC000 + i] = t;
        }
    } else if (g <= 1) {                // the 68000's, even and odd bytes
        uint8_t *const d = spy_csd_rom + g * 0x4000;
        for (uint32_t i = 0; i < 0x2000; i++) {
            d[2 * i] = s[i];
            d[2 * i + 1] = s[0x2000 + i];
        }
    } else if (g <= 3) {                // the background: 32 x 16 as the board has them, 8 bytes a line, 2 bits a pixel in each ROM
        for (int c = 0; c < 64; c++)
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 32; x++) {
                    const uint32_t at = (uint32_t)(c * 128 + y * 8 + (x >> 2));
                    const unsigned sh = 6 - 2 * (x & 3);
                    const unsigned pen = (s[0x2000 + at] >> sh & 3) << 2 | (s[at] >> sh & 3);
                    // the board's x is down the screen, and its y runs from the right to the left
                    put4(vid_bg[(g - 2) * 64 + c][x], 15 - y, pen);
                }
    } else if (g == 4) {                // the text: 8 x 8, 2 bits a pixel
        for (int c = 0; c < 256; c++) {
            uint8_t *const d = vid_alpha[c];
            memset(d, 0, 8);
            vid_alpha_pen[c] = 0;
            for (int y = 0; y < 8; y++) {
                const unsigned w = (unsigned)(s[c * 16 + y * 2] << 8 | s[c * 16 + y * 2 + 1]);
                for (int x = 0; x < 8; x++) {
                    const unsigned pen = w >> (14 - 2 * x) & 3;
                    if (!pen) continue;
                    d[x] |= (uint8_t)(1u << y);         // (y = 7 is the left one on the screen)
                    vid_alpha_pen[c] = (uint8_t)pen;
                }
            }
        }
    } else if (g < 13) {                // the sprites: 32 x 32, each pair of ROMs 2 pixels in every 8 across
        const int q = (g - 5) >> 1, first = (~g & 1) * 128;
        for (int c = 0; c < 128; c++)
            for (int y = 0; y < 32; y += 2)
                for (int k = 0; k < 4; k++) {
                    const uint8_t *const a = s + c * 128 + y * 4 + k;
                    const unsigned p[4] = {a[0] >> 4u, a[0] & 15u, a[4] >> 4u, a[4] & 15u};
                    put4(vid_spr[first + c][k * 4 + q], 15 - (y >> 1), half4(p));
                }
    }
}

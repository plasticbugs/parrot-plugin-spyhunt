// ref.c -- Spy Hunter's whole 480 x 480 picture as MAME 0.288's mcr3_v.cpp
// draws it, from the ROMs' own layout: for the tests, not the cart.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spyvid.h"

static uint8_t bg[0x8000], spr[0x20000], alpha[0x1000];

void ref_load(const uint8_t *zip, uint32_t size, uint8_t *buf, uint32_t max) {
    // the same files as rom_group()'s, in MAME's places
    static const uint32_t at[14] = {0, 0, 0, 0, 0, 0, 0x00000, 0x04000, 0x08000, 0x0C000, 0x10000, 0x14000, 0x18000, 0x1C000};
    for (int g = 3; g < ROM_GROUPS; g++) {
        arc_rom_t r[8];
        const int n = rom_group(g, r, buf);
        if (g <= 4) {
            r[0].to = bg + (g - 3) * 0x2000;
            r[1].to = bg + 0x4000 + (g - 3) * 0x2000;
        } else r[0].to = g == 5 ? alpha : spr + at[g];
        if (arc_roms_take_mem(zip, size, r, n, 0, buf + ROM_SCRATCH, max - ROM_SCRATCH) != ARC_ROMS_ALL(n)) exit(1);
    }
}

static uint32_t rgb9(unsigned p) {
    const unsigned r = p >> 6 & 7, g = p & 7, b = p >> 3 & 7;
#define P3(v) ((v) << 5 | (v) << 2 | (v) >> 1)
    return P3(r) << 16 | P3(g) << 8 | P3(b);
}

void ref_draw(const spy_pic_t *p, uint32_t *rgb) {
    static uint8_t pen[480][480], pri[480][480];
    memset(pri, 1, sizeof pri);
    const unsigned scx = p->sx * 2u + 16, scy = p->sy * 2u;
    for (unsigned y = 0; y < 480; y++)
        for (unsigned x = 0; x < 480; x++) {
            const unsigned X = x + scx & 4095, Y = y + scy & 1023, col = X >> 6, row = Y >> 5;
            const unsigned d = p->vid[(row & 15) | col << 4 | (row & 16) << 6];
            const unsigned c = (d & 0x3F) | (d >> 1 & 0x40), px = X >> 1 & 31, py = d & 0x40 ? 15 - (Y >> 1 & 15) : Y >> 1 & 15;
            const unsigned a = c * 128 + py * 8 + (px >> 2), sh = 6 - 2 * (px & 3);
            pen[y][x] = (uint8_t)(48 + ((bg[0x4000 + a] >> sh & 3) << 2 | (bg[a] >> sh & 3)));
        }
    for (int o = 0x1FC; o >= 0; o -= 4) {
        const uint8_t *const s = p->spr + o;
        if (!s[0]) continue;
        const unsigned c = s[2];        // (bit 3 of the flags is a ninth bit, and there are 256 sprites)
        const int sx = (s[3] - 3) * 2 - 12, sy = (241 - s[0]) * 2;
        for (int pass = 0; pass < 2; pass++)
            for (int y = 0; y < 32; y++)
                for (int x = 0; x < 32; x++) {
                    const int X = sx + x, Y = sy + y;
                    if (X < 0 || X >= 480 || Y < 0 || Y >= 480) continue;
                    const int px = s[1] & 0x10 ? 31 - x : x, py = s[1] & 0x20 ? 31 - y : y;
                    const uint8_t b = spr[(px >> 1 & 3) * 0x8000 + c * 128 + py * 4 + (px >> 3)];
                    const unsigned v = px & 1 ? b & 15 : b >> 4;
                    if (pass ? v != 8 : (v & 7) == 0) continue;
                    // MAME's prio_transmask: drawn where no sprite has been, and the place is taken either way
                    if (pri[Y][X] == 31) continue;
                    if (!pass) pen[Y][X] = (uint8_t)v;
                    pri[Y][X] = 31;
                }
    }
    for (unsigned y = 0; y < 480; y++)
        for (unsigned x = 0; x < 480; x++) {
            const unsigned X = x + 16 & 511, ch = p->alpha[(X >> 4) * 32 + (y >> 4)], px = X >> 1 & 7, py = y >> 1 & 7;
            const unsigned v = (unsigned)(alpha[ch * 16 + py * 2] << 8 | alpha[ch * 16 + py * 2 + 1]) >> (14 - 2 * px) & 3;
            if (v) pen[y][x] = (uint8_t)(64 + v);
        }
    static const uint32_t text[4] = {0x000000, 0x00FF00, 0x0000FF, 0xFFFFFF};
    for (unsigned y = 0; y < 480; y++)
        for (unsigned x = 0; x < 480; x++) rgb[y * 480 + x] = pen[y][x] >= 64 ? text[pen[y][x] - 64] : rgb9(p->pal[pen[y][x]]);
}

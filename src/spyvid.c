// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// spyvid.c -- Spy Hunter's picture at the console's size and in its colours
// (spyvid.h). What the board draws is from MAME 0.288's mcr3_v.cpp.
#include "spyvid.h"

#include <string.h>

#include "arcade/arcscreen.h"
#include "hot.h"

#define EDGE_V 12                       // lines an edge is smoothed over, above and below
#define SPR 13                          // a sprite's size on the console

// ---- the colours --------------------------------------------------------------------------
// The board's 9-bit colours (RRRBBBGGG) the game uses, and the console's
// for them, picked by eye. A colour that isn't here gets the nearest.
#define C9(r, g, b) ((r) << 6 | (b) << 3 | (g))
static const struct { uint16_t c; uint8_t tms; } picks[] = {
    {C9(1, 1, 1), 1},                   // the road
    {C9(7, 6, 1), 11}, {C9(7, 6, 0), 11},
    {C9(2, 1, 5), 4}, {C9(1, 1, 5), 4}, {C9(0, 3, 5), 4}, {C9(0, 1, 4), 4}, {C9(2, 1, 4), 4}, {C9(0, 3, 4), 4},   // water
    {C9(0, 3, 3), 4}, {C9(1, 2, 5), 4}, {C9(0, 2, 3), 4}, {C9(0, 2, 4), 4},
    {C9(0, 7, 0), 3}, {C9(0, 4, 0), 12}, {C9(0, 2, 0), 1}, {C9(0, 3, 2), 12}, {C9(0, 3, 0), 12},
    {C9(6, 0, 0), 8}, {C9(5, 2, 2), 8}, {C9(5, 3, 1), 10}, {C9(4, 1, 0), 6}, {C9(6, 1, 0), 8}, {C9(7, 0, 2), 8},
    {C9(4, 4, 4), 14}, {C9(5, 5, 5), 14}, {C9(3, 3, 3), 14}, {C9(2, 2, 2), 14},
    {C9(4, 4, 3), 10}, {C9(4, 3, 2), 6}, {C9(4, 2, 2), 6}, {C9(4, 3, 1), 6},
    {C9(0, 0, 4), 4}, {C9(1, 4, 7), 5}, {C9(0, 4, 6), 7}, {C9(7, 0, 5), 13}, {C9(4, 0, 6), 13},
    {C9(4, 6, 3), 3}, {C9(5, 7, 3), 3}, {C9(0, 4, 2), 12}, {C9(2, 0, 2), 1},
};
static uint8_t tms_of[512];             // a 9-bit colour's, 0 until it's first needed

// The scenery's own, where the same colour on a car is another one: the
// verge always apart from the ground beside it and from the road, and the
// trees in one colour a season. {pen, the board's colour, the console's}
static const struct { uint8_t pen; uint16_t c; uint8_t tms; } ground[] = {
    {5, C9(4, 4, 3), 14}, {7, C9(4, 3, 2), 10},                         // autumn: a grey verge, yellow ground
    {7, C9(5, 5, 5), 15}, {5, C9(3, 3, 3), 1}, {14, C9(2, 2, 2), 1},    // snow: white, a dark line, the grey road
};
// what the trees' shadows (pens 9 and 11) are: by pen 11's colour
static const struct { uint16_t c; uint8_t tms; } trees[] = {{C9(4, 1, 0), 6}, {C9(0, 2, 2), 4}, {C9(0, 2, 0), 1}};

static uint8_t tms9(unsigned c) {
    c &= 511;
    if (!tms_of[c]) {
#define P3(v) ((v) << 5 | (v) << 2 | (v) >> 1)
        const unsigned r = c >> 6 & 7, g = c & 7, b = c >> 3 & 7;
        uint8_t t = arc_nearest(P3(r) << 16 | P3(g) << 8 | P3(b), 0);
        for (unsigned i = 0; i < sizeof picks / sizeof *picks; i++)
            if (picks[i].c == c) t = picks[i].tms;
        tms_of[c] = t;
    }
    return tms_of[c];
}

// ---- the sprites at 13 x 13 ---------------------------------------------------------------
// 13 of each 16 lines and columns. A pixel in a line left out that would go
// with it moves to its neighbour if that one is clear.
static const uint8_t keep13[SPR] = {0, 1, 3, 4, 5, 6, 8, 9, 10, 12, 13, 14, 15};
static const uint8_t with13[SPR] = {0, 2, 3, 4, 5, 7, 8, 9, 11, 12, 13, 14, 15};       // (the line left out beside it, or itself)

static inline unsigned px4(const uint8_t *line, unsigned x) { return x & 1 ? line[x >> 1] & 15 : line[x >> 1] >> 4; }

// The scenery made simpler. The board's edges are dithered and its grass
// and water have specks, and as the road moves every one of them is a byte
// for the console's slow video RAM, at each step. So an edge becomes a
// clean line, the specks go, and what's left is a picture that can keep up.
static bool soft(unsigned p) { return p == 0 || p == 2 || p == 5 || p == 6 || p == 7 || p == 10 || p == 13 || p == 14; }

static void simplify(uint8_t tile[32][8]) {
    static uint8_t a[32][16], b[32][16];
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 16; x++) a[y][x] = (uint8_t)px4(tile[y], (unsigned)x);
    memcpy(b, a, sizeof b);
    // a speck, a pixel with at most one like it beside it, becomes what's around it
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 16; x++) {
            const uint8_t p = a[y][x];
            int n[16] = {0}, like = 0, best = 0;
            for (int j = y - 1; j <= y + 1; j++)
                for (int i = x - 1; i <= x + 1; i++) {
                    if ((j == y && i == x) || j < 0 || j > 31 || i < 0 || i > 15) continue;
                    if (soft(p) ? a[j][i] == p : !soft(a[j][i]) && a[j][i] != 12) like++;
                    n[a[j][i]]++;
                }
            for (int k = 1; k < 16; k++)
                if (n[k] > n[best]) best = k;
            if (like < 2 && n[best] > 3) b[y][x] = (uint8_t)best;
        }
    // an edge: what most of the pixels above and below are
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 16; x++) {
            if (!soft(b[y][x])) {
                tile[y][x >> 1] = (uint8_t)(x & 1 ? (tile[y][x >> 1] & 0xF0) | b[y][x] : (tile[y][x >> 1] & 15) | b[y][x] << 4);
                continue;
            }
            int n[16] = {0}, best = b[y][x];
            for (int j = y - EDGE_V; j <= y + EDGE_V; j++)
                for (int i = x - 1; i <= x + 1; i++) {
                    if (j < 0 || j > 31 || i < 0 || i > 15) continue;
                    const uint8_t p = b[j][i];
                    if (p == 0 || p == 2 || p == 5 || p == 7) n[p]++;
                }
            if (best != 0 && best != 2 && best != 5 && best != 7) best = 0;
            if (n[2] > n[best]) best = 2;
            if (n[5] > n[best]) best = 5;
            if (n[7] > n[best]) best = 7;
            if (n[0] > n[best]) best = 0;
            tile[y][x >> 1] = (uint8_t)(x & 1 ? (tile[y][x >> 1] & 0xF0) | best : (tile[y][x >> 1] & 15) | best << 4);
        }
}

void vid_ready(void) {
    for (int t = 0; t < 128; t++) simplify(vid_bg[t]);
    for (int c = 0; c < 256; c++) {
        uint8_t small[SPR][SPR];
        for (int y = 0; y < SPR; y++)
            for (int x = 0; x < SPR; x++) {
                unsigned v = px4(vid_spr[c][keep13[y]], keep13[x]);
                if (!v) v = px4(vid_spr[c][keep13[y]], with13[x]);
                if (!v) v = px4(vid_spr[c][with13[y]], keep13[x]);
                if (!v) v = px4(vid_spr[c][with13[y]], with13[x]);
                small[y][x] = (uint8_t)v;
            }
        memset(vid_spr[c], 0, sizeof vid_spr[c]);
        for (int y = 0; y < SPR; y++)
            for (int x = 0; x < SPR; x++) vid_spr[c][y][x >> 1] |= (uint8_t)(small[y][x] << (x & 1 ? 0 : 4));
    }
}

// ---- a picture ------------------------------------------------------------------------------
static struct {
    uint16_t two[256];                  // a byte of a background tile: its two pixels' colours (the left one low)
    uint16_t owt[256];                  // the same, mirrored
    uint8_t spr_c[16];                  // the sprites' pens
    uint8_t text[4];
    int32_t scroll;                     // the background's scroll, kept from the start, with no wrap
    int32_t top;                        // and the console's line 0 in the background brought to 4/5
    uint16_t sx;
    int n;
    struct { int16_t x, y; uint8_t code, flip; } s[128];        // the sprites to draw, the front one first
    int8_t line[24];                    // the text line in each of the console's rows, or -1
} v;

static inline int scale45(int a) { return (a * 4 + 2000) / 5 - 400; }   // (a * 4 / 5, rounded down, for a >= -500)

// The text has 30 lines of 30 characters for the board's 240 x 240, and the
// console has 24 rows. A line goes in the row nearest to where it belongs,
// or the next one free: no page has more than 24 in use.
static void text_rows(const spy_pic_t *p) {
    uint8_t used[30], at[30];
    int n = 0;
    for (int l = 0; l < 30; l++) {
        const uint8_t *const row = p->alpha + (l + 1) * 32;
        bool any = false;
        for (int c = 0; c < 30 && !any; c++) any = vid_alpha_pen[row[c]] != 0;
        if (any) used[n++] = (uint8_t)l;
    }
    memset(v.line, -1, sizeof v.line);
    if (n > 24) n = 24;
    for (int i = 0, next = 0; i < n; i++, next++) {
        const int r = (used[i] * 4 + 2) / 5;
        if (r > next) next = r;
        at[i] = (uint8_t)next;
    }
    for (int i = n - 1, last = 23; i >= 0; i--, last--) {
        if (at[i] < last) last = at[i];
        v.line[last] = (int8_t)used[i];
    }
}

void HOT(vid_begin)(const spy_pic_t *p) {
    uint8_t bg[16];
    for (int i = 0; i < 16; i++) {
        bg[i] = tms9(p->pal[48 + i]);
        v.spr_c[i] = tms9(p->pal[i]);
    }
    // The leaves' highlights go: with one more colour the trees would cost the
    // console twice the bytes, and the picture rate would nearly halve.
    for (unsigned i = 0; i < sizeof ground / sizeof *ground; i++)
        if (p->pal[48 + ground[i].pen] == ground[i].c) bg[ground[i].pen] = ground[i].tms;
    bg[3] = bg[1] = bg[7];
    for (unsigned i = 0; i < sizeof trees / sizeof *trees; i++)
        if (p->pal[48 + 11] == trees[i].c) bg[9] = bg[11] = trees[i].tms;
    if (p->pal[48 + 1] == C9(7, 6, 1) && p->pal[48 + 5]) bg[1] = 11;        // (but the lane marks on a dirt road are the same pen)
    for (int i = 0; i < 256; i++) {
        v.two[i] = (uint16_t)(bg[i >> 4] | bg[i & 15] << 8);
        v.owt[i] = (uint16_t)(bg[i & 15] | bg[i >> 4] << 8);
    }
    v.text[1] = 3;
    v.text[2] = 5;
    v.text[3] = 15;
    // The line left out of every 5 is the same one of the road wherever it's on the screen, so the road moves as one
    int d = (p->sx - v.sx) & 0x7FF;
    if (d >= 0x400) d -= 0x800;
    v.sx = p->sx;
    v.scroll += d;
    if (v.scroll < 0) v.scroll += 2048 * 5;
    if (v.scroll >= 2048 * 5) v.scroll -= 2048 * 5;     // (a multiple of 5 and of the map)
    v.top = (v.scroll + 8) * 4 / 5;
    v.n = 0;
    for (int o = 0x1FC; o >= 0; o -= 4) {
        const uint8_t *const s = p->spr + o;
        if (!s[0]) continue;
        const int u = s[0] - 17, w = s[3] - 9;          // its place in 240 x 240
        v.s[v.n].x = (int16_t)(VID_LEFT + scale45(u));
        v.s[v.n].y = (int16_t)scale45(w);
        v.s[v.n].code = s[2];
        v.s[v.n].flip = s[1] & 0x30;
        v.n++;
    }
    text_rows(p);
}

static void HOT(background)(const spy_pic_t *p, int r, uint8_t *out) {
    const unsigned X = (unsigned)((v.top + r) * 5 / 4) & 2047;
    const unsigned col = X >> 5, line = X & 31;
    const unsigned Y = 239u + p->sy;
    const uint8_t *const map = p->vid + (col << 4);
    uint16_t buf[8 * 17];
    uint16_t *b = buf;
    for (int k = 0; k < 16; k++) {
        const unsigned row = ((Y >> 4) - (unsigned)k) & 31;
        const unsigned d = map[(row & 15) | (row & 16) << 6];
        const uint8_t *const t = vid_bg[(d & 0x3F) | (d >> 1 & 0x40)][line];
        if (d & 0x40) {
            for (int i = 0; i < 8; i++) b[i] = v.owt[t[7 - i]];
        } else {
            for (int i = 0; i < 8; i++) b[i] = v.two[t[i]];
        }
        b += 8;
    }
    const uint8_t *s = (const uint8_t *)buf + (15 - (Y & 15));
    for (int k = 0; k < VID_W; k += 4, s += 5) {
        out[k] = s[0];
        out[k + 1] = s[1];
        out[k + 2] = s[2];
        out[k + 3] = s[3];
    }
}

void HOT(vid_band)(const spy_pic_t *p, int band, uint8_t px[8][256]) {
    const int top = band * 8;
    memset(px, ARC_BLACK, 8 * 256);
    for (int r = 0; r < 8; r++) background(p, top + r, px[r] + VID_LEFT);
    // the sprites, the front one first: a place taken stays taken, by pen 8 too, which shows the background
    uint32_t taken[8][8];
    memset(taken, 0, sizeof taken);
    for (int i = 0; i < v.n; i++) {
        const int y0 = v.s[i].y, x0 = v.s[i].x;
        if (y0 >= top + 8 || y0 + SPR <= top) continue;
        const uint8_t flip = v.s[i].flip;
        for (int y = y0 < top ? top - y0 : 0; y < SPR && y0 + y < top + 8; y++) {
            const uint8_t *const line = vid_spr[v.s[i].code][flip & 0x10 ? SPR - 1 - y : y];
            const int r = y0 + y - top;
            for (int x = 0; x < SPR; x++) {
                const int X = x0 + x;
                if (X < VID_LEFT || X >= VID_LEFT + VID_W) continue;
                const unsigned pen = px4(line, (unsigned)(flip & 0x20 ? SPR - 1 - x : x));
                if (!pen) continue;
                const uint32_t m = 1u << (X & 31);
                if (taken[r][X >> 5] & m) continue;
                taken[r][X >> 5] |= m;
                if (pen != 8) px[r][X] = v.spr_c[pen];
            }
        }
    }
    // the text, a character a cell, on black
    if (v.line[band] < 0) return;
    const uint8_t *const row = p->alpha + (v.line[band] + 1) * 32;
    for (int c = 0; c < 30; c++) {
        const uint8_t ch = row[29 - c];
        if (!vid_alpha_pen[ch]) continue;
        const uint8_t col = v.text[vid_alpha_pen[ch]];
        for (int y = 0; y < 8; y++) {
            const uint8_t bits = vid_alpha[ch][y];
            for (int x = 0; x < 8; x++) px[y][8 + c * 8 + x] = bits & 0x80 >> x ? col : ARC_BLACK;
        }
    }
}

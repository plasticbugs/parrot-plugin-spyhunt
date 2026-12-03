// pilot.h -- a simple driver for long runs of play: it finds the car's
// sprites, looks at the road ahead of it and steers for the middle of the
// lane it's in. Steering is -1, 0 or 1, as with the console's stick.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "spy.h"
#include "spyvid.h"

typedef struct { bool on; int u, v, steer; bool boat; } pilot_t;

// the background's pen at v down and u across of the 240 x 240 picture
// (the RAM now, which may be a frame ahead of the picture)
static inline unsigned pilot_pen(int v, int u) {
    const unsigned X = (unsigned)(v + spy.sx + 8) & 2047, Y = (unsigned)(239 - u + spy.sy) & 511;
    const unsigned col = X >> 5, row = Y >> 4;
    const unsigned d = spy.vid[(col << 4) | (row & 15) | (row & 16) << 6];
    const unsigned y = d & 0x40 ? 15 - (Y & 15) : Y & 15;
    const uint8_t b = vid_bg[(d & 0x3F) | (d >> 1 & 0x40)][X & 31][(15 - y) >> 1];
    return (15 - y) & 1 ? b & 15 : b >> 4;
}

static inline void pilot(pilot_t *p) {
    // the game's own RAM: the car's place (or the boat's) in F000 and F001,
    // and F003, 80 when no game is on
    p->on = spy.work[3] != 0x80 && (spy.work[2] == 8 || spy.work[2] == 7 || spy.work[2] == 0);
    p->u = spy.work[0] - 10;            // its middle
    p->v = spy.work[1] - 7;             // its nose
    p->steer = 0;
    if (!p->on) return;
    // the drivable run nearest to the car, over the next lines; the narrowest wins
    int lo = 0, hi = 239;
    const unsigned here = pilot_pen(p->v + 8, p->u);
    const unsigned good = here == 2 || here == 6 || here == 10 ? 2 : 0;
    for (int dv = 8; dv <= 56; dv += 8) {
        const int v = p->v - dv;
        if (v < 0) break;
        int c = p->u < lo ? lo : p->u > hi ? hi : p->u, best = -1;
        for (int d = 0; d < 120 && best < 0; d++) {
            if (c + d < 240 && pilot_pen(v, c + d) == good && pilot_pen(v, c + d + 2 > 239 ? 239 : c + d + 2) == good) best = c + d;
            else if (c - d >= 0 && pilot_pen(v, c - d) == good && pilot_pen(v, c - d < 2 ? 0 : c - d - 2) == good) best = c - d;
        }
        if (best < 0) break;
        int a = best, b = best;
        while (a > 1 && (pilot_pen(v, a - 1) == good || pilot_pen(v, a - 2) == good)) a--;
        while (b < 238 && (pilot_pen(v, b + 1) == good || pilot_pen(v, b + 2) == good)) b++;
        if (a > lo) lo = a;
        if (b < hi) hi = b;
        if (lo >= hi) { lo = a; hi = b; }
    }
    int mid = (lo + hi) / 2;
    // another car close ahead or beside: to the side of it with more road
    for (int o = 0; o < 0x200; o += 4) {
        const uint8_t *q = spy.spr + o;
        if (!q[0] || q[2] == 0x21 || q[2] == 0x22 || q[2] == 0x1A || q[2] == 0x1B) continue;
        const int u = q[0] - 9, v = q[3] - 9;
        if (v > p->v + 20 || v < p->v - 56 || u < p->u - 18 || u > p->u + 18) continue;
        mid = u - lo > hi - u ? u - 24 : u + 24;
        break;
    }
    p->steer = mid > p->u + 5 ? 1 : mid < p->u - 5 ? -1 : 0;
}

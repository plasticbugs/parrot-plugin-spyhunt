// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// game.c -- Spy Hunter a list at a time (game.h).
#include "game.h"

#include <string.h>

#include "font8.h"
#include "pico/platform.h"
#include "spyvid.h"

#define BUDGET_US 12500                 // of the list's 16,770, for the board and the picture's bands
#define LEAD_U    (SPY_HZ / 1000)       // the sound's distance behind the board

arc_screen_t game_screen;
arc_run_t game_run;
arc_heal_t game_heal;
static arc_dac_t dac;
static arc_parts_t parts;
static arc_coin_t coin;
static spy_pic_t pic[2], *drawing;
static int16_t pcm[ARC_PCM_N];
static uint8_t px[8][256];

void spy_vblank(void) { spy_snapshot(&pic[arc_run_vblank(&game_run, spy_time())]); }

void game_start(void) {
    arc_screen_init(&game_screen);
    arc_heal_init(&game_heal);
    arc_dac_init(&dac);
    coin = (arc_coin_t){0};
    spy.wheel = SPY_WHEEL_MID;
    spy.gas = SPY_GAS_UP;
    arc_run_start(&game_run, 0, ARC_CYCLES_Q16(SPY_HZ), LEAD_U, 8);
    arc_parts_start(&parts, 24, BUDGET_US, 4);
    spy_init();
}

// ---- the controls -------------------------------------------------------------------------
static void controls(const game_in_t *in) {
    static bool gear_was;
    uint32_t b = spy.in & SPY_GEAR;
    if (in->gear && !gear_was) b ^= SPY_GEAR;           // (a lever: it stays where it's put)
    gear_was = in->gear;
    // The car can't pull away in high gear, and nobody can see the lever
    // here, so it drops to low whenever the car has stopped (F080, its speed).
    if (!spy.work[0x80] && !spy.work[0x81]) b &= ~(uint32_t)SPY_GEAR;
    if (arc_coin(&coin, in->coin)) b |= SPY_COIN1;
    if (in->start || in->van) b |= SPY_START;
    if (in->gun) b |= SPY_GUN;
    if (in->missile) b |= SPY_MISSILE;
    if (in->oil) b |= SPY_OIL;
    if (in->smoke) b |= SPY_SMOKE;
    spy.in = b;
    // the wheel follows the stick and comes back to the middle
    int want = SPY_WHEEL_MID;
    if (in->wheel) want += in->wheel * (SPY_WHEEL_RIGHT - SPY_WHEEL_MID) / 2048;
    else if (in->left != in->right) want = in->left ? SPY_WHEEL_LEFT : SPY_WHEEL_RIGHT;
    int w = spy.wheel;
    const int step = in->wheel ? 64 : 12;
    w = w < want - step ? w + step : w > want + step ? w - step : want;
    spy.wheel = (uint8_t)w;
    // the pedal: up is the gas
    int g = spy.gas;
    if (in->up != in->down) g += in->up ? 8 : -12;
    spy.gas = (uint8_t)(g < SPY_GAS_UP ? SPY_GAS_UP : g > SPY_GAS_DOWN ? SPY_GAS_DOWN : g);
}

// ---- the picture --------------------------------------------------------------------------
// The cabinet's wheel has a lamp in each weapon's button, lit while you have
// it, and the shift lever shows its gear. Here they're words beside the road:
// white when lit, dark blue when not.
#define MARGIN_COL 28
#define SIGNS 6
static const struct { uint8_t row; char on[4], off[4]; uint8_t lamp; } signs[SIGNS] = {
    {3, "HI ", "LOW", 0},                               // (the gear)
    {7, "GUN", "GUN", 1 << 4}, {9, "MIS", "MIS", 1 << 1}, {11, "OIL", "OIL", 1 << 0}, {13, "SMK", "SMK", 1 << 3}, {15, "VAN", "VAN", 1 << 2},
};

static void sign(int i, uint8_t b[8][256]) {
    const bool on = signs[i].lamp ? (spy.lamps & signs[i].lamp) != 0 : (spy.in & SPY_GEAR) != 0;
    const uint8_t colour = on || !signs[i].lamp ? 15 : 4;
    for (int k = 0; k < 3; k++)
        for (int y = 0; y < 8; y++) {
            const uint8_t bits = font8[(on ? signs[i].on[k] : signs[i].off[k]) - 32][y];
            for (int x = 0; x < 8; x++) b[y][(MARGIN_COL + k) * 8 + x] = bits & 0x80 >> x ? colour : ARC_BLACK;
        }
}

static void __not_in_flash_func(band)(int b) {
    vid_band(drawing, b, px);
    for (int i = 0; i < SIGNS; i++)
        if (signs[i].row == b) sign(i, px);
    unsigned a = (unsigned)b * 256;
    for (int c = 0; c < 32; c++)
        for (int r = 0; r < 8; r++, a++) arc_screen_span(&game_screen, a, px[r] + c * 8);
    arc_screen_band(&game_screen, (unsigned)b);
}

size_t __not_in_flash_func(game_list)(uint8_t *list, const game_in_t *in) {
    const uint32_t t0 = game_us();
    controls(in);
    spy_run_to(arc_run_next(&game_run));
    snd_samples(pcm, ARC_PCM_N);
    if (arc_parts_idle(&parts)) {
        const int k = arc_run_picture(&game_run, arc_heal_busy(&game_heal, &game_screen));
        if (k >= 0) {
            drawing = &pic[k];
            vid_begin(drawing);
            arc_parts_begin(&parts);
        }
    } else {
        arc_run_wait(&game_run);
    }
    while (arc_parts_next(&parts, t0, game_us())) {
        band(parts.next);
        if (arc_parts_done(&parts, game_us())) arc_screen_done(&game_screen);
    }
    arc_heal_tables(&game_heal, &game_screen, 32);
    return arc_heal_list(&game_heal, &game_screen, list, arc_screen_pcm_list(&game_screen, list, arc_dac_samples(&dac, pcm, ARC_PCM_N)));
}

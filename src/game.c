// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// game.c -- Spy Hunter a list at a time (game.h).
#include "game.h"

#include <string.h>

#include "font8.h"
#include "hot.h"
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

void game_init(void) {
    arc_screen_init(&game_screen);
    arc_heal_init(&game_heal);
    arc_dac_init(&dac);
}

void game_start(void) {
    coin = (arc_coin_t){0};
    spy.in = 0;
    spy.wheel = SPY_WHEEL_MID;
    spy.gas = SPY_GAS_UP;
    spy_init();
    arc_run_start(&game_run, spy_time(), ARC_CYCLES_Q16(SPY_HZ), LEAD_U, 8);
    game_back();
}

void game_back(void) { arc_parts_start(&parts, 24, BUDGET_US, 4); }

// ---- the controls -------------------------------------------------------------------------
// The game's own RAM: the car's speed (F081, a word: 0 when it stands, 9FC
// at the top of low gear and 13FC of high, 100 being a line of the road a
// frame), and the coins a credit takes (F42B, kept in the battery-backed
// RAM; the cabinet comes with 2).
#define COINS_1 0x42B
bool game_auto_gear, game_two_coins, game_hold;

bool game_playing(void) { return spy.work[3] != 0x80; }         // (F003: 80 when no game is on)

// The first weapon there is. Each one's lamp is its button's bit (spy.h).
static uint32_t weapon(void) {
    static const uint32_t order[3] = {SPY_MISSILE, SPY_SMOKE, SPY_OIL};
    for (int i = 0; i < 3; i++)
        if (spy.lamps & order[i] >> 8) return order[i];
    return 0;
}

unsigned game_speed(void) { return spy.work[0x81] | (unsigned)spy.work[0x82] << 8; }

static void controls(const game_in_t *in) {
    static bool shift_was;
    const bool press = in->shift && !shift_was;
    shift_was = in->shift;
    uint32_t b = spy.in & SPY_GEAR;                     // (a lever: it stays where it's put)
    if (game_auto_gear) {
        if (game_speed() >= 0x980) b = SPY_GEAR;
        if (in->shift) b |= weapon();
    } else if (press) {
        b ^= SPY_GEAR;
    }
    // The car can't pull away in high gear, and nobody can see the lever
    // here, so it drops to low whenever the car has stopped.
    if (!game_speed()) b &= ~(uint32_t)SPY_GEAR;
    if (arc_coin(&coin, in->coin)) b |= SPY_COIN1;
    if (in->van) b |= SPY_START;
    if (in->gun) b |= SPY_GUN;
    if (in->missile) b |= SPY_MISSILE;
    if (in->oil) b |= SPY_OIL;
    if (in->smoke) b |= SPY_SMOKE;
    spy.in = b;
    if (spy.frames > 60) spy.work[COINS_1] = game_two_coins ? 2 : 1;    // (once the game has looked its RAM over)
    // the wheel follows the stick and comes back to the middle
    int want = SPY_WHEEL_MID;
    if (in->wheel) want += in->wheel * (SPY_WHEEL_RIGHT - SPY_WHEEL_MID) / 2048;
    else if (in->left != in->right) want = in->left ? SPY_WHEEL_LEFT : SPY_WHEEL_RIGHT;
    int w = spy.wheel;
    const int step = in->wheel ? 64 : 12;
    w = w < want - step ? w + step : w > want + step ? w - step : want;
    spy.wheel = (uint8_t)w;
    // the pedal stays where it is until the stick moves it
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

static void HOT(band)(int b) {
    vid_band(drawing, b, px);
    for (int i = 0; i < SIGNS; i++)
        if (signs[i].row == b) sign(i, px);
    unsigned a = (unsigned)b * 256;
    for (int c = 0; c < 32; c++)
        for (int r = 0; r < 8; r++, a++) arc_screen_span(&game_screen, a, px[r] + c * 8);
    arc_screen_band(&game_screen, (unsigned)b);
}

size_t HOT(game_list)(uint8_t *list, const game_in_t *in) {
    const uint32_t t0 = game_us();
    controls(in);
    spy_run_to(arc_run_next(&game_run));
    snd_samples(pcm, ARC_PCM_N);
    if (game_hold) {
        arc_run_wait(&game_run);
    } else if (arc_parts_idle(&parts)) {
        const int k = arc_run_picture(&game_run, arc_heal_busy(&game_heal, &game_screen));
        if (k >= 0) {
            drawing = &pic[k];
            vid_begin(drawing);
            arc_parts_begin(&parts);
        }
    } else {
        arc_run_wait(&game_run);
    }
    while (!game_hold && arc_parts_next(&parts, t0, game_us())) {
        band(parts.next);
        if (arc_parts_done(&parts, game_us())) arc_screen_done(&game_screen);
    }
    arc_heal_tables(&game_heal, &game_screen, 32);
    return arc_heal_list(&game_heal, &game_screen, list, arc_screen_pcm_list(&game_screen, list, arc_dac_samples(&dac, pcm, ARC_PCM_N)));
}

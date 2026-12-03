// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// game.h -- Spy Hunter a list at a time: the controls on the board's
// switches, the board run for the list's time, its picture and sound in the
// list. Nothing here knows the console or the card, so the tests and the
// benches run it too.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "arcade/arcdac.h"
#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"
#include "spy.h"

// what the player does, once a list
typedef struct {
    bool left, right, up, down;         // the stick
    int16_t wheel;                      // a pad's stick across, -2048 to 2047, or 0
    int16_t pedal;                      // a pad's right trigger or its like (not used yet)
    bool gun, missile, oil, smoke;      // the weapons
    bool van, gear;                     // the weapons van (the wheel's middle), and the gear shift
    bool coin, start;
} game_in_t;

extern arc_screen_t game_screen;
extern arc_run_t game_run;
extern arc_heal_t game_heal;

uint32_t game_us(void);                 // the plugin's clock

void game_start(void);                  // the ROMs decoded, spy.work and spy.dips set: power on
size_t game_list(uint8_t *list, const game_in_t *in);   // the next list (CVF_LIST_MAX of room): its length

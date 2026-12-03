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
    bool left, right, up, down;         // the stick: up is the gas, and the pedal stays where it's left
    int16_t wheel;                      // a pad's stick across, -2048 to 2047, or 0
    bool gun, missile, oil, smoke;      // the weapons
    bool shift;                         // the gear shift; with automatic gears, the weapon there is
    bool van;                           // the wheel's middle button: start, and the weapons van
    bool coin;
} game_in_t;

extern arc_screen_t game_screen;
extern arc_run_t game_run;
extern arc_heal_t game_heal;

uint32_t game_us(void);                 // the plugin's clock

extern bool game_auto_gear, game_two_coins;             // the settings page's
extern bool game_hold;                  // true: no picture work in the next list (the card is being written)

void game_init(void);                   // the screen and the sound, once
void game_start(void);                  // the ROMs decoded, spy.work and spy.dips set: power on
void game_back(void);                   // the settings page has gone: the picture again
bool game_playing(void);                // a game is on
unsigned game_speed(void);              // and its speed: 9FC the top of low gear, 13FC of high
size_t game_list(uint8_t *list, const game_in_t *in);   // the next list (CVF_LIST_MAX of room): its length

// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// spyhunt_dips.h -- the settings page (lib/dips). Port 0 is the cabinet's
// DIP switches, the table tools/mkdips.py writes from MAME 0.288's spyhunt
// (tools/mkdips.py spyhunt --title "SPY HUNTER"). Port 1 is the plugin's
// own: the coins a credit takes, which the cabinet keeps in its
// battery-backed RAM and sets in a service mode too small to read here, and
// who changes the gears.
#pragma once
#include "dips/dips.h"

#define SET_TWO_COINS 0x01              // port 1: two coins a credit, as the cabinet comes
#define SET_AUTO_GEAR 0x02              // port 1: the gears change by themselves

static const dips_switch_t spyhunt_dips_sw[] = {
    {"GAME TIMER", 0, 0x01, 0, 2},      // ssio:IP3 Game Timer
    {"GEAR SHIFT", 1, SET_AUTO_GEAR, 2, 2},
    {"DEMO SOUNDS", 0, 0x02, 4, 2},     // ssio:IP3 Demo Sounds
    {"COINS", 1, SET_TWO_COINS, 6, 2},
};

static const dips_option_t spyhunt_dips_opt[] = {
    {0x00, DIPS_ALWAYS, 0, 0, "1:00"},
    {0x01, DIPS_ALWAYS, 0, 0, "1:30"},
    {0x00, DIPS_ALWAYS, 0, 0, "RIGHT FIRE"},
    {SET_AUTO_GEAR, DIPS_ALWAYS, 0, 0, "AUTOMATIC"},
    {0x02, DIPS_ALWAYS, 0, 0, "OFF"},
    {0x00, DIPS_ALWAYS, 0, 0, "ON"},
    {0x00, DIPS_ALWAYS, 0, 0, "1 COIN 1 CREDIT"},
    {SET_TWO_COINS, DIPS_ALWAYS, 0, 0, "2 COINS 1 CREDIT"},
};

static const dips_game_t spyhunt_dips = {
    "SPY HUNTER", "spyhunt", 2, 4, 0,
    {0x01, 0x00},
    {0x03, SET_AUTO_GEAR | SET_TWO_COINS},
    spyhunt_dips_sw, spyhunt_dips_opt,
};

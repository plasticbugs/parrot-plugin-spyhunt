// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// Spy Hunter: runs the arcade game Spy Hunter (1983) from your own ROM set.
//
// This file is the plugin around the game: the ROMs from the card, the
// controls, the settings page (keypad 3), the high scores kept beside the
// set, and the loop that gives the console a list at a time. The game is
// in game.c, the board in spy.c (the CPUs), spycsd.c and spysnd.c (the
// sound) and spyvid.c (the picture).
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "arcade/arcdac.h"
#include "arcade/arcroms.h"
#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"
#include "cvdiag.h"
#include "cvframes.h"
#include "cvinput.h"
#include "cvsd.h"
#include "cvusb.h"
#include "dips/dipsarc.h"
#include "dips/dipscard.h"
#include "font8.h"
#include "game.h"
#include "gbkernel.h"                   // made by the build: the frame kernel
#include "handoff.h"                    // made by the build
#include "spyhunt_dips.h"
#include "spyvid.h"

#ifndef CVPLUGIN_NEED0
#define CVPLUGIN_NEED0 "/ARCADE/spyhunt.zip"
#endif

static uint8_t list[CVF_LIST_MAX];
static arc_dac_t quiet;                 // (for the silence of messages and the settings page)
static arc_late_t late;
static char note[64];

uint32_t game_us(void) { return time_us_32(); }

// ---- the console ---------------------------------------------------------------------------
static void tick(void) { cvf_task(time_us_32()); }

static void send(size_t n) {
    while (!cvf_publish(list, n)) {
        cvf_task(time_us_32());
        cvusb_task();
    }
    arc_late_published(&late);
    cvf_task(time_us_32());
}

static void text(int row, const char *s, uint8_t colour) {
    dips_arc_text(&game_screen, (32 - (int)strlen(s)) / 2, row, s, colour);
}

// n plain lists, for what's been drawn to reach the console
static void show(int n) {
    uint8_t psg[10];
    const int np = arc_dac_silence(&quiet, psg);
    while (n-- > 0) send(arc_screen_plain_list(&game_screen, list, psg, np));
}

// The screen's copy made afresh, black, with nothing known of what the
// console has: everything goes again.
_Static_assert(sizeof game_screen >= ROM_SPARE, "the last ROMs go through the screen's copy");
static void screen_again(void) {
    game_init();
    dips_arc_open(&game_screen);
    for (unsigned i = 0; i < ARC_BYTES; i++) {
        game_screen.vram_pat[i] = (uint8_t)~game_screen.want_pat[i];
        game_screen.vram_col[i] = (uint8_t)~game_screen.want_col[i];
    }
}

// a message that stays until RESET
static void __attribute__((noreturn)) stop(const char *l1, const char *l2, const char *l3, const char *why) {
    dips_arc_open(&game_screen);
    text(4, "SPY HUNTER", 11);
    text(9, l1, 15);
    text(11, l2, 15);
    text(13, l3, 14);
    text(20, "RESET: BACK TO THE MENU", 14);
    cvf_note(why);
    for (;;) show(1);
}

// ---- the card: the ROMs, the settings and the high scores ------------------------------------
static fs_t fs;                         // (big: an open file's map is in it)
static fs_file_t nv_file;
static uint8_t sector[512];
static char folder[FS_LNAME];
static dips_t dips;

// The cabinet's battery-backed RAM is the main CPU's F000-F7FF, and MAME
// keeps it as nvram/spyhunt/nvram, so spyhunt.nv beside the set is those 2 KB
// too. What lasts between games is in F400-F5FF, one sector: the counters,
// the coins and the table of high scores.
#define NV_FILE   "spyhunt.nv"
#define NV_SIZE   0x800
#define NV_SECTOR 2
#define NV_TABLE  0x440                 // the high scores and their names,
#define NV_TABLE_N 0x60                 // to F49F
static bool nv_ok, nv_dirty;
static uint8_t nv_table[NV_TABLE_N];    // the table as it was last saved

static void nv_start(void) {
    fs_set_writer(&fs, cvsd_write);
    uint16_t name[16];
    int n = 0;
    for (; NV_FILE[n]; n++) name[n] = (uint8_t)NV_FILE[n];
    bool made = false;
    if (fs_create(&fs, folder, name, n, NV_SIZE, &nv_file, &made) != FS_OK || fs_open(&fs, &nv_file) != FS_OK) return;
    nv_ok = true;
    if (made) {                         // (a new file has whatever the card had there)
        memset(sector, 0, sizeof sector);
        for (uint32_t k = 0; k < NV_SIZE / 512; k++)
            if (fs_write_sec(&fs, k, sector) != FS_OK) nv_ok = false;
    } else if (nv_file.size >= NV_SIZE) {
        for (uint32_t k = 0; k < NV_SIZE / 512; k++) {
            if (!cvsd_read(fs_lba(&fs, k), sector)) return;
            memcpy(spy.work + k * 512, sector, 512);
        }
    } else {
        nv_ok = false;                  // some other file: leave it alone
    }
    memcpy(nv_table, spy.work + NV_TABLE, sizeof nv_table);
}

static bool nv_write(void) {
    if (!nv_ok) return false;
    memcpy(sector, spy.work + NV_SECTOR * 512, 512);
    memcpy(nv_table, spy.work + NV_TABLE, sizeof nv_table);
    nv_dirty = false;
    return fs_write_sec(&fs, NV_SECTOR, sector) == FS_OK;
}

// Once a list, between games: a table that has changed and then stood still
// for 2 seconds goes to the card.
static void nv_step(void) {
    static uint32_t steady;
    static uint8_t last[NV_TABLE_N];
    if (!nv_ok || spy.frames < 120 || game_playing()) {
        steady = 0;
        game_hold = false;
        return;
    }
    if (memcmp(last, spy.work + NV_TABLE, sizeof last)) {
        memcpy(last, spy.work + NV_TABLE, sizeof last);
        steady = 0;
    } else {
        steady++;
    }
    nv_dirty = memcmp(nv_table, last, sizeof last) != 0;
    if (game_hold) {                    // (the last list had no picture to draw, so this one has the time)
        nv_write();
        game_hold = false;
    } else if (nv_dirty && steady > 118) {
        game_hold = true;
    }
}

static void nv_exit(void) {             // on the way back to the menu
    if (nv_ok && spy.frames >= 120 && memcmp(nv_table, spy.work + NV_TABLE, sizeof nv_table)) nv_write();
}

static void roms(void) {
    if (!cvsd_card_in()) stop("THE CARD IS OUT", "", "", "Spy Hunter: no card");
    if (!cvsd_init() || fs_mount(&fs, cvsd_read) != FS_OK) stop("THE CARD CAN'T BE READ", "", "", "Spy Hunter: card not read");
    text(12, "LOADING", 15);
    show(8);
    for (int g = 0; g < ROM_GROUPS; g++) {
        rom_load_t l;
        rom_group(g, &l, (uint8_t *)&game_screen);      // (the last group's pieces go through the screen's copy)
        bool menu;
        const uint32_t found = arc_roms_need(&fs, 0, CVPLUGIN_NEED0, "/SPYHUNT", "/SPYHUNT.ZIP", l.roms, l.n, l.buf, l.max, tick, &menu);
        if (found != ARC_ROMS_ALL(l.n)) {
            if (menu) cvsd_need_bad(0);         // the menu asks for another set next time
            const char *first = "";
            arc_roms_missing(l.roms, l.n, found, &first);
            if (!strncmp(first, "spy-hunter_", 11)) first += 11;        // (all of them start so, and a line is 32 long)
            fs_file_t zip;
            const bool there = menu || fs_find(&fs, CVPLUGIN_NEED0, &zip) == FS_OK;
            screen_again();
            static char l2[33];
            snprintf(l2, sizeof l2, "NO %s", first);
            if (there) stop("SPYHUNT.ZIP ISN'T THE RIGHT SET", l2, "IT NEEDS MAME'S SET SPYHUNT", "Spy Hunter: not the right set");
            stop("NO SPYHUNT.ZIP ON THE CARD", "IT GOES IN /ARCADE", "IT NEEDS MAME'S SET SPYHUNT", "Spy Hunter: no spyhunt.zip");
        }
        rom_decode(g);
    }
    screen_again();
    vid_ready();
}

// ---- the settings page -------------------------------------------------------------------------
static void settings(void) {
    spy.dips = dips_port(&dips, 0, 0xFF);
    game_auto_gear = dips.port[1] & SET_AUTO_GEAR;
    game_two_coins = dips.port[1] & SET_TWO_COINS;
}
static void page_open(void *ctx) {
    (void)ctx;
    dips_arc_open(&game_screen);
}
static void page_list(void *ctx) {
    (void)ctx;
    uint8_t psg[10];
    send(dips_arc_list(&dips, &game_screen, list, psg, arc_dac_silence(&quiet, psg)));
}
static void page_back(void *ctx, bool changed) {
    (void)ctx;
    if (changed) {
        settings();
        game_start();                   // (the battery-backed RAM is kept)
    } else {
        game_back();
    }
    arc_late_start(&late, cvf_frames(), cvf_waiting());
}
static const dips_calls_t page = {page_open, page_list, page_back};

// ---- the controls ----------------------------------------------------------------------------
// The ColecoVision controller: the stick steers and works the pedal, the
// left fire is the guns and the right one the gear shift; keypad 4, 5 and 6
// are the oil slick, the missiles and the smoke, 1 starts and calls the
// weapons van. A USB pad has all of it on its buttons.
static game_in_t in;

static unsigned controls(void) {
    uint8_t joy, fire, lines;
    cvf_input(&joy, &fire, &lines);                     // low = pressed
    const int key = cvin_decode_key(lines);
    gamepad_t p = {0};
    uint32_t b = 0, d = 0;
    if (cvusb_pad(0, &p)) {
        b = p.buttons;
        d = cvusb_pad_dirs(&p);
    }
    in.up = !(joy & 1) || (d & GP_UP) || (b & GP_ZR);
    in.right = !(joy & 2) || (d & GP_RIGHT);
    in.down = !(joy & 4) || (d & GP_DOWN) || (b & GP_ZL);
    in.left = !(joy & 8) || (d & GP_LEFT);
    const bool dpad = b & (GP_LEFT | GP_RIGHT);
    in.wheel = !dpad && (p.lx > 200 || p.lx < -200) ? p.lx : 0;         // a pad's stick turns the wheel as far as it's pushed
    if ((joy & 10) != 10) in.wheel = 0;
    in.gun = !(fire & 1) || (b & (GP_SOUTH | GP_R));
    in.shift = !(fire & 2) || (b & GP_EAST);
    in.oil = key == 4 || (b & GP_WEST);
    in.missile = key == 5 || (b & GP_NORTH);
    in.smoke = key == 6 || (b & GP_L);
    in.van = key == 1 || (b & GP_PLUS);
    in.coin = key == CVIN_STAR || key == CVIN_HASH || (b & GP_MINUS);
    return dips_keys(in.up, in.down, in.left, in.right, (fire & 3) != 3 || (b & (GP_SOUTH | GP_EAST)), key, -1, b & GP_HOME);
}

int main(void) {
    // First thing: the console is parked, waiting for a cartridge to appear.
    static const cvf_config_t cfg = {gbkernel_bin, GBKERNEL_BIN_LEN, handoff_bin, HANDOFF_BIN_LEN};
    cvf_start(&cfg);
    cvd_start();
    cvf_note("Spy Hunter");
    game_init();
    arc_dac_init(&quiet);
    dips_arc_open(&game_screen);
    roms();
    dips_init(&dips, &spyhunt_dips);
    dips_folder(&fs, NULL, folder);
    nv_start();
    dips_load(&dips, &fs, folder, sector);
    settings();
    cvf_on_exit(nv_exit);
    cvusb_start();
    dips_arc_open(&game_screen);
    show(8);
    game_start();

    arc_late_start(&late, cvf_frames(), cvf_waiting());
    uint32_t t_note = time_us_32(), pictures = 0;
    for (;;) {
        cvusb_task();
        const unsigned keys = controls();
        if (!dips_frame(&dips, keys, &fs, folder, sector, &page, NULL)) continue;
        nv_step();
        send(game_list(list, &in));
        const uint32_t now = time_us_32();
        if (now - t_note >= 1000000) {                  // (32 characters on the menu's bottom line)
            snprintf(note, sizeof note, "Spy Hunter: %lu/s %lu late", (unsigned long)(game_run.pictures - pictures),
                     (unsigned long)arc_late(&late, cvf_frames(), cvf_waiting()));
            cvf_note(note);
            pictures = game_run.pictures;
            t_note += 1000000;
        }
    }
}

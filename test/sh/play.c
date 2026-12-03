// play.c -- the plugin's game loop (game.c) on the Mac, a list at a time,
// with an input script, for the picture as the console would show it and
// the numbers about it.
//
//   play LISTS [-script f] [-ppm DIR -every n] [-lists f] [-stats n] [-pilot FRAME]
// (-pilot: from that frame pilot.h drives)
// The ROMs come decoded from $ROMS_IN (host.c's ROMS_OUT). The script is
// host.c's, with frames (30 a second): left right up down gun missile oil
// smoke van gear coin start, 1 down and 0 up. In the environment:
//   AUTO=1     automatic gears
//   TIMER=1    the game's timer held, to see the later stages
//   WEAPONS=1  the car given its weapons every 50 frames, and their counts printed
//   STAGES=1   when the season changes; LAMPS=1 the weapons' lamps as they change
// The ppm pictures are drawn from the lists' copy of the console's tables.
// A few bytes the heal is sending again can show wrong in them, and don't on
// the console: for an exact picture, give -lists' file to tools/mame-replay.sh.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../tools/mame-compare/mame_compare.h"
#include "game.h"
#include "pilot.h"
#include "spyvid.h"
#include "tms9918_rgb.h"

static pilot_t pl;
static struct { uint32_t lists, pics, bytes; } by[4];
static uint32_t fake_us;
uint32_t game_us(void) { return fake_us += PLAY_US; }

static bool get(const char *dir, const char *n, void *p, size_t size) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir, n);
    FILE *f = fopen(path, "rb");
    const bool ok = f && fread(p, 1, size, f) == size;
    if (f) fclose(f);
    if (!ok) fprintf(stderr, "no %s\n", path);
    return ok;
}

int main(int argc, char **argv) {
    const char *dir = getenv("ROMS_IN"), *script = NULL, *ppm = NULL, *lf = NULL;
    uint32_t lists = argc > 1 ? (uint32_t)atoi(argv[1]) : 600, every = 60, stats = 0, pilot_from = 0;
    for (int i = 2; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "-script")) script = argv[i + 1];
        else if (!strcmp(argv[i], "-ppm")) ppm = argv[i + 1];
        else if (!strcmp(argv[i], "-every")) every = (uint32_t)atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "-lists")) lf = argv[i + 1];
        else if (!strcmp(argv[i], "-pilot")) pilot_from = (uint32_t)atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "-stats")) stats = (uint32_t)atoi(argv[i + 1]);
    }
    if (!dir || !get(dir, "spy_rom", spy_rom, sizeof spy_rom) || !get(dir, "spy_snd_rom", spy_snd_rom, sizeof spy_snd_rom) ||
        !get(dir, "spy_csd_rom", spy_csd_rom, sizeof spy_csd_rom) || !get(dir, "vid_bg", vid_bg, sizeof vid_bg) ||
        !get(dir, "vid_spr", vid_spr, sizeof vid_spr) || !get(dir, "vid_alpha", vid_alpha, sizeof vid_alpha) ||
        !get(dir, "vid_alpha_pen", vid_alpha_pen, sizeof vid_alpha_pen)) return 1;
    vid_ready();
    game_init();
    if (getenv("TILES_OUT")) {
        FILE *o = fopen(getenv("TILES_OUT"), "wb");
        fwrite(vid_bg, 1, sizeof vid_bg, o);
        fclose(o);
    }
    mc_script_t s;
    if (mc_script_load(script, &s) != 0) return 1;
    FILE *lists_f = lf ? fopen(lf, "wb") : NULL;
    static uint8_t list[4096], shown[256 * 192];
    game_in_t in = {0};
    spy.dips = 0xFD;
    game_start();
    game_auto_gear = getenv("AUTO") != NULL;
    uint32_t last_pic = 0, last_bytes = 0, ms = 0;
    for (uint32_t n = 1; n <= lists; n++) {
        for (int i = 0; i < s.n; i++) {
            if (s.ev[i].frame != spy.frames && !(s.ev[i].frame == 0 && n == 1)) continue;
            const char *k = s.ev[i].name;
            const bool on = s.ev[i].value != 0;
            if (!strcmp(k, "left")) in.left = on;
            else if (!strcmp(k, "right")) in.right = on;
            else if (!strcmp(k, "up")) in.up = on;
            else if (!strcmp(k, "down")) in.down = on;
            else if (!strcmp(k, "gun")) in.gun = on;
            else if (!strcmp(k, "missile")) in.missile = on;
            else if (!strcmp(k, "oil")) in.oil = on;
            else if (!strcmp(k, "smoke")) in.smoke = on;
            else if (!strcmp(k, "van")) in.van = on;
            else if (!strcmp(k, "gear")) in.shift = on;
            else if (!strcmp(k, "coin")) in.coin = on;
            else if (!strcmp(k, "start")) in.van = on;
        }
        if (pilot_from && spy.frames >= pilot_from) {
            pilot(&pl);
            in.up = true;
            in.shift = !game_auto_gear && game_speed() >= 0x980 && !(spy.in & SPY_GEAR);
            in.left = pl.steer < 0;
            in.right = pl.steer > 0;
            in.gun = (spy.frames >> 3 & 3) == 0;
            in.van = in.coin = false;
            if (!pl.on && spy.frames % 400 < 4) in.coin = true;
            if (!pl.on && (spy.frames + 350) % 400 < 4) in.van = true;
        }
        if (getenv("TIMER") && spy.work[3] != 0x80 && spy.work[0x37F] == 8) spy.work[0x37F] = 9;        // (to see the later stages: the timer held, so the cars don't run out)
        if (getenv("WEAPONS") && spy.work[3] != 0x80 && spy.frames % 50 == 0) {        // (to see the weapons without the van: F012 has which, and 3 of each)
            spy.work[0x12] |= 0x8A;
            spy.work[0xFE] = spy.work[0xD2] = spy.work[0xD4] = 3;
        }
        if (getenv("WEAPONS") && n % 2 == 0 && spy.frames % 10 == 5)
            printf("frame %u: oil %u, missiles %u, smoke %u, lamps %02X\n", spy.frames, spy.work[0xD2], spy.work[0xFE], spy.work[0xD4], spy.lamps);
        const size_t len = game_list(list, &in);
        if (getenv("STAGES")) {                 // the seasons, as they come (the palette's place in the ROM)
            static uint32_t was;
            const uint32_t now = spy.work[0xA7] | (uint32_t)spy.work[0xA8] << 8;
            if (now != was) printf("list %u frame %u: palette %04X\n", n, spy.frames, now);
            was = now;
        }
        if (getenv("LAMPS")) {
            static uint8_t was;
            if (spy.lamps != was) printf("frame %u lamps %02X, in %02X, player %02X%02X\n", spy.frames, spy.lamps, (unsigned)(spy.in & 0xFF), spy.work[2], spy.work[3]);
            was = spy.lamps;
        }
        if (lists_f) {
            ms = (uint32_t)((uint64_t)n * ARC_PCM_PERIOD_T * 1000 / ARC_CONSOLE_HZ);
            const uint8_t h[9] = {'F', 0, 0, (uint8_t)len, (uint8_t)(len >> 8), (uint8_t)ms, (uint8_t)(ms >> 8), (uint8_t)(ms >> 16), 1};
            fwrite(h, 1, 9, lists_f);
            fwrite(list, 1, len, lists_f);
        }
        // The console's tables. The heal marks a few bytes a list as unknown
        // by the opposite of what they should be, so vram_pat and vram_col
        // can't be shown as they are: those bytes keep what was sent last.
        static uint8_t tv_pat[ARC_BYTES], tv_col[ARC_BYTES];
        for (int i = 0; ppm && i < ARC_BYTES; i++) {
            if (game_screen.vram_pat[i] != (uint8_t)~game_screen.want_pat[i]) tv_pat[i] = game_screen.vram_pat[i];
            if (game_screen.vram_col[i] != (uint8_t)~game_screen.want_col[i]) tv_col[i] = game_screen.vram_col[i];
        }
        if (ppm && n % every == 0) {
            static arc_screen_t tv;
            tv = game_screen;
            memcpy(tv.vram_pat, tv_pat, sizeof tv_pat);
            memcpy(tv.vram_col, tv_col, sizeof tv_col);
            arc_screen_shown(&tv, shown);
            char path[512];
            snprintf(path, sizeof path, "%s/p%05u.ppm", ppm, n);
            FILE *f = fopen(path, "wb");
            fprintf(f, "P6\n256 192\n255\n");
            for (int i = 0; i < 256 * 192; i++) fwrite(tms9918_rgb[shown[i]], 1, 3, f);
            fclose(f);
        }
        {                               // the picture rate by speed: 0 stopped, 1 to 10 half pixels a frame, 2 faster
            static uint32_t lp, lb;
            const uint32_t b = game_screen.stats.pat_bytes + game_screen.stats.col_bytes;
            if (n % 60 == 0) {
                const int k = !game_playing() || game_speed() < 0x80 ? 0 : game_speed() < 0x600 ? 1 : game_speed() < 0xC00 ? 2 : 3;
                by[k].lists += 60;
                by[k].pics += game_run.pictures - lp;
                by[k].bytes += b - lb;
                lp = game_run.pictures;
                lb = b;
            }
        }
        if (stats && n % stats == 0) {
            const uint32_t b = game_screen.stats.pat_bytes + game_screen.stats.col_bytes;
            printf("list %u frame %u: %.1f pictures/s, %.0f bytes a picture, %u coins, speed %03X, credits %02X, score %02X%02X%02X\n", n, spy.frames,
                   (double)(game_run.pictures - last_pic) * 59.3 / stats,
                   game_run.pictures == last_pic ? 0.0 : (double)(b - last_bytes) / (game_run.pictures - last_pic), spy.coins,
                   game_speed(), spy.work[0x42F], spy.alpha[0], spy.alpha[1], spy.alpha[2]);
            last_pic = game_run.pictures;
            last_bytes = b;
        }
    }
    if (lists_f) fclose(lists_f);
    static const char *const names[4] = {"stopped, or no car", "slow (to 6 a frame)", "fast (to 12)", "faster"};
    for (int k = 0; k < 4; k++)
        if (by[k].pics) printf("%-20s %5.0f s: %.1f pictures/s, %u bytes a picture\n", names[k], by[k].lists / 59.304,
                               by[k].pics * 59.304 / by[k].lists, by[k].bytes / by[k].pics);
    printf("%u lists, %u pictures, %.2f s of the game in %.2f\n", lists, game_run.pictures, spy.frames / 30.0, lists / 59.304);
    return 0;
}

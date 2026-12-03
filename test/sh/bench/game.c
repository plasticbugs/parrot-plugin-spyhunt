// game.c -- the plugin's game loop for tools/armcount: whole lists (the
// board, the picture and the sound), with pilot.h driving from frame 810.
// build.sh builds it, and run.sh runs it with the decoded ROMs.
#include <stdint.h>
#include <string.h>
#include "benchclock.h"
#include "game.h"
#include "pilot.h"
#include "spyvid.h"
uint32_t game_us(void) { return bench_us(); }
static uint8_t list[4096];
static pilot_t pl;
static game_in_t in;
uint32_t bench_lists, bench_pictures, bench_by[4][3];
static void bench_list(void) {
    const uint32_t f = spy.frames;
    in.coin = (f >= 640 && f < 643) || (f >= 655 && f < 658);
    in.van = f >= 740 && f < 745;
    if (f >= 810) {
        pilot(&pl);
        in.up = true;
        in.shift = game_speed() >= 0x980 && !(spy.in & SPY_GEAR);
        in.left = pl.steer < 0;
        in.right = pl.steer > 0;
        in.gun = (f >> 3 & 3) == 0;
    }
    game_list(list, &in);
    // (for who looks in the RAM afterwards: the lists, pictures and bytes by the car's speed, as play.c has them)
    static uint32_t pics, bytes;
    const uint32_t b = game_screen.stats.pat_bytes + game_screen.stats.col_bytes;
    if (++bench_lists % 60 == 0) {
        uint32_t *k = bench_by[!game_playing() || game_speed() < 0x80 ? 0 : game_speed() < 0x600 ? 1 : game_speed() < 0xC00 ? 2 : 3];
        k[0] += 60;
        k[1] += game_run.pictures - pics;
        k[2] += b - bytes;
        pics = game_run.pictures;
        bytes = b;
    }
    bench_pictures = game_run.pictures;
}
void __attribute__((noinline)) bench_mark(void) { __asm volatile("" ::: "memory"); }
int main(void) {
    vid_ready();
    game_init();
    spy.dips = 0xFD;
    game_start();
    for (;;) { bench_list(); bench_mark(); }
}
extern uint32_t __stack_top;
void __attribute__((naked, noreturn)) _start(void) { __asm volatile("ldr sp, =__stack_top\n bl main\n b ."); }
void *_sbrk(int n) { (void)n; return (void *)-1; }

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

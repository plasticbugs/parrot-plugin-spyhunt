// csdtest.c -- spycsd.c against MAME's log of the 68000's writes to the DAC
// (csd.lua's: "D time port data mask pc", in 8 MHz cycles). Each sample the
// model makes is compared with MAME's, in order, and their times too.
//
//   csdtest ROM LOG SECONDS [t:v ...]      commands: v 0-3 at 8 MHz cycle t, or 4 and 5: the music's flag set and cleared
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spycsd.h"

static uint32_t *mt, nm;
static uint16_t *ml;
static uint32_t at, same, diff;
static int64_t worst, drift;

static void trace(uint32_t t, unsigned level) {
    if (at >= nm) return;
    if (ml[at] >> 2 != level >> 2 || ml[at] != level) {
        if (diff < 12) printf("sample %u: MAME %u at %u, model %u at %u\n", at, ml[at], mt[at], level, t);
        diff++;
    } else same++;
    drift = (int64_t)t - mt[at];
    if (llabs(drift) > worst) worst = llabs(drift);
    at++;
}

int main(int argc, char **argv) {
    static uint8_t rom[0x8000];
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(rom, 1, sizeof rom, f) != sizeof rom) return 1;
    fclose(f);
    f = fopen(argv[2], "r");
    mt = malloc(4u * 12000000);
    ml = malloc(2u * 12000000);
    char s[128];
    unsigned dac = 0, pend = 0;
    while (fgets(s, sizeof s, f)) {
        unsigned long long t;
        unsigned a, d, m, pc;
        if (sscanf(s, "D %llu %x %x %x %x", &t, &a, &d, &m, &pc) != 5 || t < 12700000) continue;
        if (a == 0x18000 && pc == 0x25fc) {             // (quiet: port A only, and the settled ones left out)
            dac = (d >> 8) << 2 | (dac & 3);
            if (nm && d >> 8 == 0x7F && ml[nm - 1] >> 2 == 0x7F) continue;
            mt[nm] = (uint32_t)t;
            ml[nm++] = (uint16_t)dac;
        } else if (a == 0x18000) {
            dac = (d >> 8) << 2 | (dac & 3);
            pend = (unsigned)t;
        } else {
            dac = (dac & 0x3FC) | (d & 0xFF) >> 6;
            mt[nm] = pend;
            ml[nm++] = (uint16_t)dac;
        }
    }
    fclose(f);
    static csd_t c;
    csd_init(&c, rom);
    csd_trace = trace;
    const uint32_t end = (uint32_t)(atof(argv[3]) * 8000000);
    int k = 4;
    uint32_t ct = 0;
    int cv = -1;
    for (uint32_t t = 0; t < end; t += 700) {
        for (;;) {
            if (cv < 0 && k < argc && sscanf(argv[k], "%u:%d", &ct, &cv) == 2) k++;
            if (cv < 0 || ct >= t + 700) break;
            if (cv < 4) csd_command(&c, ct, (uint8_t)cv);
            else c.on = cv == 4;
            cv = -1;
        }
        csd_mean(&c, t + 700);
    }
    printf("MAME %u samples, model %u: %u the same, %u not; the last %lld cycles off in time, %lld at worst\n", nm, at, same,
           diff, (long long)drift, (long long)worst);
    return diff != 0;
}

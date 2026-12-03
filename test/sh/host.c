// host.c -- the board on the Mac, against MAME (tools/mame-compare): the
// plugin's spy.c, spysnd.c and spycsd.c, run a frame at a time, with MAME's
// input script, and the same records as spyhunt.desc.
//
//   host spyhunt.zip FRAMES [-script f] [-dump f] [-pix f -every n] [-taps f] [-wav f] [-nvram f]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../tools/mame-compare/mame_compare.h"
#include "arcade/arcdac.h"
#include "spy.h"
#include "spycsd.h"
#include "pilot.h"
#include "spyvid.h"

static FILE *taps;
static uint32_t done;
static void ay_tap(int chip, unsigned addr, uint8_t v, uint64_t t) {
    if (taps) mc_tap(taps, chip ? "ay1" : "ay0", done, addr, v, (uint32_t)(t / SPY_HZ), (int64_t)(t % SPY_HZ * 25000000000ull / 3));
}

void ref_draw(const spy_pic_t *p, uint32_t *rgb);       // ref.c: all 480 x 480, as MAME draws it
void ref_load(const uint8_t *zip, uint32_t size, uint8_t *spare);

static spy_pic_t pic;
static bool vb;
void spy_vblank(void) {
    spy_snapshot(&pic);
    vb = true;
}

static uint32_t rgb9(unsigned p) {
    const unsigned r = p >> 6 & 7, g = p & 7, b = p >> 3 & 7;
#define P3(v) ((v) << 5 | (v) << 2 | (v) >> 1)
    return P3(r) << 16 | P3(g) << 8 | P3(b);
}

// pilot.h at the wheel from -pilot FRAME on: the coins and start too. What
// it changes goes to -record FILE as a script for MAME and for this.
static bool gear;                       // a press of the gear shift, seen a frame later
static void drive(const char *recf) {
    static FILE *rec;
    static pilot_t p;
    static struct { const char *n; uint32_t m, v, field; } k[] = {{"coin", SPY_COIN1, 0, 1}, {"start", SPY_START, 0, 4}, {"gun", SPY_GUN, 0, 0x10},
        {"oil", SPY_OIL, 0, 1}, {"smoke", SPY_SMOKE, 0, 8}, {"missile", SPY_MISSILE, 0, 2}};
    static uint32_t idle;
    if (recf && !rec) rec = fopen(recf, "w");
    pilot(&p);
    idle = p.on ? 0 : idle + 1;
    const uint32_t c = idle % 400;
    uint32_t want = 0;
    if (!p.on && idle > 200) want = (c > 250 && c < 256) || (c > 270 && c < 276) ? SPY_COIN1 : c > 310 && c < 316 ? SPY_START : 0;
    if (p.on) {
        if ((done >> 3 & 3) == 0) want |= SPY_GUN;
        if ((done & 127) < 6) want |= (uint32_t)(spy.lamps & 15) << 8;          // what's lit: oil, missiles, the van, smoke
    }
    for (unsigned i = 0; i < sizeof k / sizeof *k; i++) {
        const uint32_t v = want & k[i].m ? k[i].field : 0;
        if (v != k[i].v && rec) fprintf(rec, "%u %s %x\n", done, k[i].n, v);
        k[i].v = v;
        spy.in = v ? spy.in | k[i].m : spy.in & ~k[i].m;
    }
    const int aim = SPY_WHEEL_MID + p.steer * (SPY_WHEEL_RIGHT - SPY_WHEEL_MID);
    const int w = spy.wheel < aim - 24 ? spy.wheel + 24 : spy.wheel > aim + 24 ? spy.wheel - 24 : aim;
    if (w != spy.wheel && rec) fprintf(rec, "%u wheel %x\n", done, w);
    spy.wheel = (uint8_t)w;
    const int g = p.on ? spy.gas > 0xEF ? 0xFF : spy.gas + 16 : SPY_GAS_UP;
    if (g != spy.gas && rec) fprintf(rec, "%u gas %x\n", done, g);
    spy.gas = (uint8_t)g;
    static uint32_t pressed;
    const unsigned spd = spy.work[0x81] | (unsigned)spy.work[0x82] << 8;         // (game_speed())
    const bool high = spy.in & SPY_GEAR, want_high = spd >= 0x980 ? true : !spd ? false : high;
    if (pressed == done - 2 && rec) fprintf(rec, "%u gear 0\n", done);
    if (want_high != high && done > pressed + 6) {
        gear = true;
        pressed = done;
        if (rec) fprintf(rec, "%u gear 10\n", done);
    }
    if (rec) fflush(rec);
}

int main(int argc, char **argv) {
    const char *script = NULL, *dumpf = NULL, *pixf = NULL, *wavf = NULL, *tapf = NULL, *nv = NULL, *recf = NULL;
    uint32_t frames = argc > 2 ? (uint32_t)atoi(argv[2]) : 0, every = 1, pilot_from = 0;
    for (int i = 3; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "-script")) script = argv[i + 1];
        else if (!strcmp(argv[i], "-dump")) dumpf = argv[i + 1];
        else if (!strcmp(argv[i], "-pix")) pixf = argv[i + 1];
        else if (!strcmp(argv[i], "-every")) every = (uint32_t)atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "-taps")) tapf = argv[i + 1];
        else if (!strcmp(argv[i], "-wav")) wavf = argv[i + 1];
        else if (!strcmp(argv[i], "-nvram")) nv = argv[i + 1];
        else if (!strcmp(argv[i], "-record")) recf = argv[i + 1];
        else if (!strcmp(argv[i], "-pilot")) pilot_from = (uint32_t)atoi(argv[i + 1]);
    }
    static uint8_t zip[1 << 20], buf[ROM_SPARE];
    FILE *f = argc > 2 ? fopen(argv[1], "rb") : NULL;
    if (!f) {
        fprintf(stderr, "host spyhunt.zip FRAMES ...\n");
        return 1;
    }
    const uint32_t size = (uint32_t)fread(zip, 1, sizeof zip, f);
    fclose(f);
    ref_load(zip, size, buf);
    for (int g = 0; g < ROM_GROUPS; g++) {
        rom_load_t l;
        rom_group(g, &l, buf);
        if (arc_roms_take_mem(zip, size, l.roms, l.n, 0, l.buf, l.max) != ARC_ROMS_ALL(l.n)) {
            fprintf(stderr, "ROM group %d isn't in %s\n", g, argv[1]);
            return 1;
        }
        rom_decode(g);
    }
    if (getenv("ROMS_OUT")) {           // the ROMs as the plugin has them in RAM, for the bench (armcount's --load)
        static const struct { const char *n; const void *p; size_t size; } a[] = {{"spy_rom", spy_rom, sizeof spy_rom},
            {"spy_snd_rom", spy_snd_rom, sizeof spy_snd_rom}, {"spy_csd_rom", spy_csd_rom, sizeof spy_csd_rom},
            {"vid_bg", vid_bg, sizeof vid_bg}, {"vid_spr", vid_spr, sizeof vid_spr}, {"vid_alpha", vid_alpha, sizeof vid_alpha},
            {"vid_alpha_pen", vid_alpha_pen, sizeof vid_alpha_pen}};
        for (unsigned i = 0; i < sizeof a / sizeof *a; i++) {
            char path[512];
            snprintf(path, sizeof path, "%s/%s", getenv("ROMS_OUT"), a[i].n);
            FILE *o = fopen(path, "wb");
            if (!o || fwrite(a[i].p, 1, a[i].size, o) != a[i].size) return 1;
            fclose(o);
        }
    }
    if (nv && (f = fopen(nv, "rb"))) {
        if (fread(spy.work, 1, sizeof spy.work, f) != sizeof spy.work) fprintf(stderr, "a short NVRAM\n");
        fclose(f);
    }
    mc_script_t s;
    if (mc_script_load(script, &s) != 0) {
        perror(script);
        return 1;
    }
    FILE *dump = dumpf ? fopen(dumpf, "wb") : NULL, *pix = pixf ? fopen(pixf, "wb") : NULL, *wav = wavf ? fopen(wavf, "wb") : NULL;
    taps = tapf ? fopen(tapf, "w") : NULL;
    if (pixf) mc_pix_rot(pixf, 90, 0, 0);
    spy_ay_hook = ay_tap;
    spy.wheel = SPY_WHEEL_MID;
    spy.gas = SPY_GAS_UP;
    spy.dips = 0xFD;
    spy_init();
    static uint32_t shown[480 * 480], drawn[480 * 480];
    static int16_t pcm[ARC_PCM_N];
    uint64_t made = 0;
    for (done = 0; done < frames;) {
        vb = false;
        // to the VBLANK, and no further (each record is the board as it is then)
        spy_run_to((uint64_t)(done + 1) * SPY_FRAME_U);
        if (!vb) {
            fprintf(stderr, "no VBLANK in frame %u\n", done + 1);
            return 1;
        }
        done++;
        if (pix && done % every == 0) mc_pix(pix, done, 480, 480, shown);
        if (pix && (done + 1) % every == 0) {
            ref_draw(&pic, drawn);
            memcpy(shown, drawn, sizeof shown);
        }
        // (MAME's gear shift is a toggle: a press flips it, and the port shows it a frame after a plain button)
        if (gear) spy.in ^= SPY_GEAR;
        gear = false;
        for (int i = 0; i < s.n; i++) {
            if (s.ev[i].frame != done) continue;
            const char *n = s.ev[i].name;
            const unsigned v = s.ev[i].value;
            static const struct { const char *n; uint32_t m; } key[] = {{"coin", SPY_COIN1}, {"oil", SPY_OIL},
                {"missile", SPY_MISSILE}, {"start", SPY_START}, {"smoke", SPY_SMOKE}, {"gun", SPY_GUN}};
            if (!strcmp(n, "wheel")) spy.wheel = (uint8_t)v;
            else if (!strcmp(n, "gas")) spy.gas = (uint8_t)v;
            else if (!strcmp(n, "gear")) gear = v != 0;
            for (unsigned k = 0; k < sizeof key / sizeof *key; k++)
                if (!strcmp(n, key[k].n)) spy.in = v ? spy.in | key[k].m : spy.in & ~key[k].m;
        }
        if (pilot_from && done >= pilot_from) drive(recf);
        if (dump) {
            mc_begin(dump, "SHFR", done);
            mc_bytes(dump, spy.vid, sizeof spy.vid);
            mc_bytes(dump, spy.alpha, sizeof spy.alpha);
            mc_bytes(dump, spy.work, sizeof spy.work);
            mc_bytes(dump, spy.spr, sizeof spy.spr);
            uint32_t c[64];
            for (int i = 0; i < 64; i++) c[i] = rgb9(spy.pal[i]);
            mc_palette(dump, c, 64);
            mc_u16(dump, spy.sx);
            mc_u16(dump, spy.sy);
            mc_u8(dump, spy.mux);
            mc_u8(dump, spy.op4);
            for (int cpu = 0; cpu < 2; cpu++) {
                spy_regs_t r;
                spy_get_regs(cpu, &r);
                mc_u16(dump, r.pc); mc_u16(dump, r.sp); mc_u16(dump, r.af); mc_u16(dump, r.bc);
                mc_u16(dump, r.de); mc_u16(dump, r.hl); mc_u16(dump, r.ix); mc_u16(dump, r.iy);
                if (cpu == 0) {
                    mc_bytes(dump, spy.snd_ram, sizeof spy.snd_ram);
                    mc_bytes(dump, spy.latch, 4);
                    mc_u8(dump, spy.status);
                }
            }
            static uint8_t csd_ram[0x1000];     // (the 68000's own RAM: spycsd.c keeps it another way)
            mc_bytes(dump, csd_ram, sizeof csd_ram);
            mc_u8(dump, 0);
            mc_u16(dump, 0);
        }
        // the sound: lists of samples, two a frame, a little behind the board
        if (wav) {
            const uint64_t have = spy_time() / (SPY_HZ / 1000);         // ms
            while ((made + 1) * 1686 / 100 + 4 < have) {
                snd_samples(pcm, ARC_PCM_N);
                fwrite(pcm, 2, ARC_PCM_N, wav);
                made++;
            }
        }
    }
    if (dump) fclose(dump);
    if (pix) fclose(pix);
    if (wav) fclose(wav);
    if (taps) fclose(taps);
    printf("%u frames, %u resets\n", done, spy.resets);
    return 0;
}

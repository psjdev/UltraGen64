// The emulator on the PC, with the interpreters and the plain renderer.
// usage: host ROM FRAMES OUTPREFIX [shot every N] [input script: frame:hexpad,...]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/md.h"
#include "../src/wait.h"
#include "../src/render.h"
#include "../src/replay.h"
u8 *md_rom_at(const u8 *a) { return (u8 *)a; }
void md_window(int w, const u8 *at) {}
int md_hide(u32 from, u32 to, int on) { return 0; }
static frame_t fr; static u8 img[240][320]; static u8 ramb[65536], vr[65536], sr[65536];
// WAITS=1: with the waiting loops left out (src/wait.c), wherever the same state comes back
static int waits; static u32 looked, found, turns;
static void wait_look(void) {
    static m68k_t was; static u32 n, next = 1; static wait_t w[64];
    if (cpu68k.pc == was.pc && !memcmp(was.r, cpu68k.r, sizeof was.r)) { s32 c = cpu68k.cycles; looked++; if (wait_skip(&w[was.pc >> 1 & 63]) > 0) found++, turns += c - cpu68k.cycles; n = 0; next = 1; }
    if (++n >= next) { was = cpu68k; n = 0; next = next >= 256 ? 1 : next * 2; }
}
void md_run68k(s32 cycles) {
    cpu68k.cycles = cycles;
    while (cpu68k.cycles > 0) {
        if (cpu68k.irq && m68k_take_irq() && (cpu68k.cycles -= IRQ_CYCLES) <= 0) return;      // (on the N64 too a turn can end before the first instruction)
        if (cpu68k.stopped) { cpu68k.cycles = 0; return; }
        cpu68k.cycles -= m68k_step();
        if (waits && cpu68k.cycles > 0) wait_look();
    }
}
void md_vblank(void) { memset(img, 0, sizeof img); render_mid(&fr, img[0], 320); mid_drawn(); }
static u32 hash(const u8 *p, int n, int snd) { u32 h = 2166136261u; for (; n > 0; n -= 4, p += 4) { u32 w = snd ? (u32)p[1] << 24 | p[0] << 16 | p[3] << 8 | p[2] : (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; h = (h ^ w) * 16777619u; } return h; }
int main(int c, char **v) {
    FILE *f = fopen(v[1], "rb"); u8 *rom = calloc(1, 0x800000); int n = fread(rom, 1, 0x800000, f); fclose(f);
    if (n % 16384 == 512 && rom[8] == 0xaa && rom[9] == 0xbb) {      // a dump of a Super Magic Drive, as in tools/pack.py
        u8 *r = calloc(1, 0x800000); n -= 512; for (int i = 0; i < n; i++) r[i] = rom[512 + (i & ~16383) + ((i & 16383) >> 1) + (i & 1 ? 0 : 8192)]; free(rom); rom = r;
    }
    mdcart_small(rom, n);
    int frames = atoi(v[2]), every = c > 4 ? atoi(v[4]) : 60; char *in = c > 5 ? v[5] : 0; char nm[300];
    memset(sr, 0xff, 65536); if (getenv("SAVE") && (f = fopen(getenv("SAVE"), "rb"))) { fread(sr, 1, 65536, f); fclose(f); }      // SAVE=file: battery memory, read and written
    frame = &fr; if (getenv("NPADS")) md.npads = atoi(getenv("NPADS")); md.three = getenv("THREE") != 0; md.lockstep = getenv("HASH") != 0; waits = getenv("WAITS") != 0; md_init(rom, n, ramb, vr, sr); md_reset(); fmref_reset();
    // REPLAY=file: plays a recording to its end (FRAMES counts for nothing) and counts the checks that are right; CHECK=1 writes them instead
    char *rp = getenv("REPLAY"); int remake = getenv("CHECK") != 0; u8 *play = 0, *sums = 0; u32 pc = 0, right = 0, late = 0; if (rp) { play = calloc(1, 1 << 24); if (!(f = fopen(rp, "rb")) || fread(play, 1, 1 << 24, f) < REPLAY_HEAD) return puts("no recording"), 1; fclose(f); frames = __builtin_bswap32(*(u32 *)(play + 4)); sums = play + REPLAY_HEAD + frames * 2; if (memcmp(play + 8, rom + 0x18c, 4)) return puts("this is another game's recording"), 1; }
    if (getenv("PADS")) { char *q = getenv("PADS"); for (int i = 0; i < 4 && *q; i++) { md.pad[i] = strtoul(q, &q, 16); if (*q == ',') q++; } }
    sprintf(nm, "%s.wav.raw", v[3]); FILE *a = fopen(nm, "wb"); static s16 snd[2400];
    for (int i = 0; i < frames; i++) {
        if (getenv("ROBOT")) {      // the same play as the N64 build's with PROF (src/main.c)
            u32 n = i + 1, k = n & 127; md.pad[0] = n < 1500 ? k < 6 ? 0x80 : k > 63 && k < 70 ? n & 128 ? 0x40 : 0x10 : 0
                : (n % 1000 < 800 ? 8 : 4) | (n % 50 < 12 ? 0x20 : 0) | (n % 24 < 6 ? 0x40 : 0) | (n % 170 < 8 ? 0x10 : 0) | (n % 600 < 5 ? 0x80 : 0);
        }
        while (in && atoi(in) <= i) { md.pad[0] = strtol(strchr(in, ':') + 1, 0, 16); in = strchr(in, ','); if (in) in++; }
        if (rp) { u8 *q = play + REPLAY_HEAD + i * 2; md.pad[1] = q[0]; md.pad[0] = q[1]; }
        md_frame(); if (rp) {
            pc = replay_check(pc, i, ramb);
            if ((i + 1) % REPLAY_EVERY == 0) { u8 *q = sums + i / REPLAY_EVERY * 2; if (remake) q[0] = REPLAY_BITS(pc) >> 8, q[1] = REPLAY_BITS(pc); int ok = (q[0] << 8 | q[1]) == REPLAY_BITS(pc); right += ok; late = late << 1 | ok; }
        }
        int k = snd_frame_end(); snd_expand(k); fmref_run(snd, k); snd_frame_next(k); fwrite(snd, 4, k, a);
        if (getenv("RAMLOG") && (atoi(getenv("RAMLOG")) < 2 || i == frames - 1)) { printf("F %d res", i + 1); for (int q = 0, e = atoi(getenv("RAMLOG")) > 1 ? atoi(getenv("RAMLOG")) : 120; q < e; q++) printf(" %02x", ramb[q]); puts(""); }
        if (getenv("PIXHASH")) { int w = fr.h40 ? 320 : 256; u32 h = 2166136261u; for (int y = 0; y < fr.height; y++) for (int x = 0; x < w; x += 4) { u32 v = 0; for (int q = 0; q < 4; q++) v = v << 8 | img[y][x + q]; h = (h ^ v) * 16777619u; } printf("PH %d %08x\n", i, h); }
        if (getenv("LEVELS")) { static unsigned short lv[76800]; static FILE *raw; if (!raw && getenv("RAWL")) raw = fopen(getenv("RAWL"), "wb"); static u16 pals[MAXH + 1][64]; int w = fr.h40 ? 320 : 256; u32 h = 2166136261u; frame_palettes(&fr, pals);     // the picture in 8 steps a colour, to compare with gpgx_run.c
            for (int y = 0; y < fr.height; y++) for (int x = 0; x < w; x++) { u8 p = img[y][x]; u16 q = vdp_rgb555(pals[fr.line[y].pal][p & 63 ? p & 63 : fr.line[y].bg], p >> 6); int r = ((q >> 11) * 255 / 31 + 17) * 2 / 69, g = ((q >> 6 & 31) * 255 / 31 + 17) * 2 / 69, b = ((q >> 1 & 31) * 255 / 31 + 17) * 2 / 69; h = (h ^ (r << 6 | g << 3 | b)) * 16777619u; if (raw && x < 320 && y < 240) lv[y * 320 + x] = r << 6 | g << 3 | b; }
            printf("LH %d %08x %d %d\n", i, h, w, fr.height); if (raw) fwrite(lv, 2, 76800, raw); }
        if (getenv("HASH")) { printf("F %d %08x %08x", i, hash(img[0], sizeof img, 0), hash((u8 *)snd, k * 4, 1)); printf(getenv("COLOURS") ? " %08x\n" : "\n", frame_colours(&fr)); }
        int near = getenv("NEAR") ? atoi(getenv("NEAR")) : 0; if ((i + 1 + near) % every <= 2 * near) {      // NEAR=n: also the n pictures before and after
            int w = fr.h40 ? 320 : 256; sprintf(nm, "%s_%05d.ppm", v[3], i + 1); FILE *o = fopen(nm, "wb"); static u16 pals[MAXH + 1][64]; frame_palettes(&fr, pals); fprintf(o, "P6 %d %d 255\n", w, fr.height);
            for (int y = 0; y < fr.height; y++) for (int x = 0; x < w; x++) {
                u8 p = img[y][x]; u16 q = pals[fr.line[y].pal][p & 63 ? p & 63 : fr.line[y].bg]; q = vdp_rgb555(q, p >> 6);
                fputc((q >> 11) * 255 / 31, o); fputc((q >> 6 & 31) * 255 / 31, o); fputc((q >> 1 & 31) * 255 / 31, o);
            }
            fclose(o);
        }
    }
    if (rp && remake) { f = fopen(rp, "wb"); fwrite(play, 1, REPLAY_HEAD + frames * 2 + frames / REPLAY_EVERY * 2, f); fclose(f); printf("replay: %d pictures, %d checks written\n", frames, frames / REPLAY_EVERY); }
    else if (rp) printf("replay: end, %d pictures, %d of %d checks right, %s\n", frames, right, frames / REPLAY_EVERY, replay_same(right, frames / REPLAY_EVERY, __builtin_popcount(late)) ? "same as recorded" : "NOT as recorded");
    if (getenv("HASH")) printf("RAM %08x\n", hash(ramb, 2560, 0));
    if (waits) fprintf(stderr, "waits %u %u, %u of %u clocks\n", looked, found, turns, frames * 128000);
    if (getenv("SAVE") && md.sram && (f = fopen(getenv("SAVE"), "wb"))) { fwrite(sr, 1, md.save_bytes ? md.save_bytes : 65536, f); fclose(f); }
    fclose(a); return 0;
}

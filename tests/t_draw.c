// The RSP drawing code against the plain C renderer, on every frame of a game. The game behind this ROM (tools/pack.py)
// plays by itself; SKIP frames pass before the comparison starts.
#include <libdragon.h>
#include <malloc.h>
#include <string.h>
#include "../src/jit.h"
#include "../src/md.h"
#include "../src/render.h"
#include "../src/rcp.h"
#ifndef FRAMES
#define FRAMES 230
#endif
#ifndef SKIP
#define SKIP 0
#endif
#ifndef WARM            // pictures drawn, not compared, before that
#define WARM 0
#endif
static frame_t fr; static u8 img[240][320] __attribute__((aligned(16))); static s16 snd[2400] __attribute__((aligned(16)));
void md_window(int w, const u8 *at) { jit_window(w, at); }
int md_hide(u32 from, u32 to, int on) { return 0; }
void md_run68k(s32 cycles) { jit_run(cycles); }
void md_vblank(void) {}
static u8 got[240][320] __attribute__((aligned(16)));
static u32 hash(const void *p, int n) { const u32 *q = p; u32 h = 2166136261u; for (; n > 0; n -= 4) h = (h ^ *q++) * 16777619u; return h; }
// the picture for the screen, as the RDP makes it of the colour numbers
static u16 screen[240][320] __attribute__((aligned(64))); static u16 pals[MAXH + 1][64]; static int bad_screens;
static void check_screen(int i, int w) {
    data_cache_hit_invalidate(screen, sizeof screen); frame_palettes(&fr, pals); int n = 0, fx = 0, fy = 0, y0 = (240 - fr.height) / 2; u16 want = 0;
    for (int y = 0; y < 240; y++) {
        int l = y - y0, in = l >= 0 && l < fr.height; if (l < 0) l = 0; if (l >= fr.height) l = fr.height - 1;
        for (int x = 0; x < w; x++) {
            int p = in ? got[l][x] : 0; u16 c = vdp_rgb555(pals[fr.line[l].pal][p & 63 ? p & 63 : fr.line[l].bg], p >> 6);
            if (screen[y][x] != c) { if (!n++) fx = x, fy = y, want = c; }
        }
    }
    if (n && bad_screens++ < 8) debugf("screen %d: %d dots differ, first at %d,%d: %04x, should be %04x\n", i, n, fx, fy, screen[fy][fx], want);
}
int main(void) {
    debug_init_isviewer();
    // all of it: many a header tells less than there is
    u32 size = 0x400000; u8 *rom = memalign(0x100000, size), *ram = memalign(0x10000, 0x10000), *vr = memalign(0x10000, 0x10000), *sr = memalign(16, 0x10000);
    data_cache_hit_writeback_invalidate(rom, size); dma_read(rom, 0x10200000, size);
    jit_init(512 * 1024); jit_map(rom, size, ram);
    frame = &fr; md_init(rom, size, ram, vr, sr); md_reset(); fmref_reset();
    rcp_init(); rcp_colors(); draw_init(640 * 1024); u32 tot = 0, max = 0, cpu = 0; int bad = 0; struct { u32 n, tot, max; } part[20] = { 0 };     // by part of the test game (bench/)
    for (int i = -SKIP; i < FRAMES; i++) {
        // the play of the PROF build (src/main.c)
        if (SKIP) { u32 n = i + SKIP + 1, k = n & 127; md.pad[0] = n < 1500 ? k < 6 ? 0x80 : k > 63 && k < 70 ? n & 128 ? 0x40 : 0x10 : 0 : (n % 1000 < 800 ? 8 : 4) | (n % 50 < 12 ? 0x20 : 0) | (n % 24 < 6 ? 0x40 : 0) | (n % 170 < 8 ? 0x10 : 0) | (n % 600 < 5 ? 0x80 : 0); }
        md_frame(); int k = snd_frame_end(); snd_frame_next(k);
        if (i < 0) { if (i >= -WARM) { draw_frame(&fr, got[0]); rcp_wait(); } continue; }
        memset(img, 0, sizeof img); render_ref(&fr, img[0], 320); memset(screen, 0x55, sizeof screen); data_cache_hit_writeback_invalidate(screen, sizeof screen); rcp_picture(&fr, got[0], screen[0], 320);
        u32 t0 = TICKS_READ(); draw_frame(&fr, got[0]); u32 t1 = TICKS_READ(); rcp_wait(); u32 t2 = TICKS_READ(); rcp_wait_rdp(); cpu += t1 - t0; t2 -= t1; tot += t2; if (t2 > max) max = t2; if (*(u32 *)ram == 0x42454e43 && ram[5] < 20) { typeof(&part[0]) q = &part[ram[5]]; q->n++; q->tot += t2; if (t2 > q->max) q->max = t2; }
        data_cache_hit_invalidate(got, sizeof got); for (u8 *p = got[0]; p < got[0] + sizeof got; p++) if ((*p & 0x3f) == 16) *p &= 0xc0;    // the backdrop too
        int w = fr.h40 ? 320 : 256, n = 0, fx = 0, fy = 0; for (int y = 0; y < fr.height; y++) if (memcmp(got[y], img[y], w)) for (int x = 0; x < w; x++) if (got[y][x] != img[y][x]) { if (!n) fx = x, fy = y; n++; }
        if (n && bad++ < 8) debugf("frame %d: %d pixels differ, first at %d,%d: %02x, should be %02x\n", i, n, fx, fy, got[fy][fx], img[fy][fx]);
        check_screen(i, w);
    }
    // the last picture again with the first and the last colour changed on every line, in shadow and highlight: the most that the palette can take
    fr.any_sh = 1; fr.nchanges = 0; fr.npals = fr.height; for (int l = 0; l < fr.height; l++) {
        fr.line[l].pal = l; fr.line[l].flags |= LF_SH; if (l) fr.change[fr.nchanges++] = CHANGE_NEW | CHANGE(1, l * 0x26e & 0xeee), fr.change[fr.nchanges++] = CHANGE(63, l * 0x4a2 & 0xeee);
    }
    memset(screen, 0x55, sizeof screen); data_cache_hit_writeback_invalidate(screen, sizeof screen); rcp_picture(&fr, got[0], screen[0], 320); draw_frame(&fr, got[0]); rcp_wait(); rcp_wait_rdp(); data_cache_hit_invalidate(got, sizeof got);
    { int was = bad_screens; check_screen(FRAMES, fr.h40 ? 320 : 256); debugf("MANY COLOURS: %s\n", bad_screens == was ? "right" : "wrong"); }
    for (int i = 0; i < 20; i++) if (part[i].n) debugf("part %d: RSP avg %ldk max %ldk\n", i + 1, part[i].tot / part[i].n * 4 / 3000, part[i].max * 4 / 3000);
    debugf("SCREEN: %d of %d differ\n", bad_screens, FRAMES); debugf("DRAW: %d of %d frames differ; RSP avg %ldk max %ldk cycles, CPU %ldk\nDONE\n", bad, FRAMES, tot / FRAMES * 4 / 3000, max * 4 / 3000, cpu / FRAMES * 2 / 1000);
    while (1) {}
}

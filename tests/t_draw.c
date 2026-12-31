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
#ifndef SIZE
#define SIZE 0x300000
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
    // more than the header tells: with many a game that is less than there is
    u32 size = SIZE; u8 *rom = memalign(0x100000, size), *ram = memalign(0x10000, 0x10000), *vr = memalign(0x10000, 0x10000), *sr = memalign(16, 0x10000);
    data_cache_hit_writeback_invalidate(rom, size); dma_read(rom, 0x10200000, size);
    jit_init(352 * 1024); jit_map(rom, size, ram);
    frame = &fr; md_init(rom, size, ram, vr, sr); md_reset(); fmref_reset();
    rcp_init(); draw_init(928 * 1024); u32 tot = 0, max = 0, cpu = 0; int bad = 0, parts = 0; struct { u32 n, tot, max; } part[20] = { 0 };     // by part of the test game (bench/)
    for (int i = -SKIP; i < FRAMES; i++) {
        // the play of the PROF build (src/main.c)
        if (SKIP) { u32 n = i + SKIP + 1, k = n & 127; md.pad[0] = n < 1500 ? k < 6 ? 0x80 : k > 63 && k < 70 ? n & 128 ? 0x40 : 0x10 : 0 : (n % 1000 < 800 ? 8 : 4) | (n % 50 < 12 ? 0x20 : 0) | (n % 24 < 6 ? 0x40 : 0) | (n % 170 < 8 ? 0x10 : 0) | (n % 600 < 5 ? 0x80 : 0); }
        md_frame(); int k = snd_frame_end(); snd_frame_next(k);
        if (i < 0) { if (i >= -WARM) { render_mid(&fr, img[0], 320); draw_frame(&fr, got[0]); rcp_wait(); } continue; }
        memset(img, 0, sizeof img); parts += render_mid(&fr, img[0], 320) > 0; memset(screen, 0x55, sizeof screen); data_cache_hit_writeback_invalidate(screen, sizeof screen); rcp_picture(&fr, got[0], screen[0], 320);
        u32 t0 = TICKS_READ(); draw_frame(&fr, got[0]); u32 t1 = TICKS_READ(); rcp_wait(); u32 t2 = TICKS_READ(); rcp_wait_rdp(); cpu += t1 - t0; t2 -= t1; tot += t2; if (t2 > max) max = t2; if (*(u32 *)ram == 0x42454e43 && ram[5] < 20) { typeof(&part[0]) q = &part[ram[5]]; q->n++; q->tot += t2; if (t2 > q->max) q->max = t2; }
        data_cache_hit_invalidate(got, sizeof got); for (u8 *p = got[0]; p < got[0] + sizeof got; p++) if ((*p & 0x3f) == 16) *p &= 0xc0;    // the backdrop too
        int w = fr.h40 ? 320 : 256, n = 0, fx = 0, fy = 0; for (int y = 0; y < fr.height; y++) if (memcmp(got[y], img[y], w)) for (int x = 0; x < w; x++) if (got[y][x] != img[y][x]) { if (!n) fx = x, fy = y; n++; }
        if (n && bad++ < 8) debugf("frame %d: %d pixels differ, first at %d,%d: %02x, should be %02x\n", i, n, fx, fy, got[fy][fx], img[fy][fx]);
        check_screen(i, w);
    }
    // the last picture again with the first and the last colour changed on every line, in shadow and highlight: the most that the palette can take, three times without a wait
    fr.any_sh = 1; fr.any_win = 1; fr.nchanges = 0; fr.npals = fr.height; memset(fr.more, 0, sizeof fr.more); for (int l = 0; l < fr.height; l++) {
        fr.line[l].pal = l; fr.line[l].flags |= LF_SH; if (l) fr.change[fr.nchanges++] = CHANGE_NEW | CHANGE(1, l * 0x26e & 0xeee), fr.change[fr.nchanges++] = CHANGE(63, l * 0x4a2 & 0xeee);
    }
    memset(screen, 0x55, sizeof screen); data_cache_hit_writeback_invalidate(screen, sizeof screen); for (int i = 0; i < 3; i++) { rcp_picture(&fr, got[0], screen[0], 320); draw_frame(&fr, got[0]); } rcp_wait(); rcp_wait_rdp(); data_cache_hit_invalidate(got, sizeof got); for (u8 *p = got[0]; p < got[0] + sizeof got; p++) if ((*p & 0x3f) == 16) *p &= 0xc0;
    { int was = bad_screens; check_screen(FRAMES, fr.h40 ? 320 : 256); debugf("MANY COLOURS: %s\n", bad_screens == was ? "right" : "wrong"); }
    // sprites that a game uses again further down: up to 12 lists in a picture, 240 sprites in all, some of them in two lists that follow each other
    int wrong = 0, most = 0; u32 seed = 1; fr.any_sh = 0; fr.any_win = 1; fr.interlace = 0; for (int l = 0; l < fr.height; l++) fr.line[l].flags &= ~LF_SH, fr.line[l].pal = 0;
    for (int t = 0; t < 40; t++) {
        #define RND(n) ((seed = seed * 1103515245 + 12345) >> 16 & 0x7fff) % (n)
        int g = fr.ngroups = 1 + t % 12, each = 240 / g > 60 ? 60 : 240 / g, was = 0; fr.nspr = 0; memset(img, 0, sizeof img);
        for (int k = 0; k < g; k++) {
            int from = fr.group[k].from = k * fr.height / g + (k ? RND(8) : 0), to = fr.group[k].to = k == g - 1 ? fr.height : (k + 1) * fr.height / g; if (k) fr.group[k - 1].to = from; int first = fr.nspr;
            for (int i = 0; i < each; i++) {
                spr_t s = { .y = from - 24 + RND(to - from + 24), .x = RND(40) ? RND(360) - 32 : -128, .w = 1 + RND(4), .h = 1 + RND(4), .attr = seed >> 8, .group = k };
                if (k && i & 1 && was < first) { s = fr.spr[was++]; s.group = k; }      // goes on from the list before
                if (s.y + s.h * 8 > from && s.y < to + 7) fr.spr[fr.nspr++] = s;
            }
            was = first;
        }
        if (fr.nspr > most) most = fr.nspr;
        fr.any_sh = t % 3 > 0; for (int l = 0; l < fr.height; l++) if (fr.any_sh && (t % 3 == 1 || l / 20 & 1)) fr.line[l].flags |= LF_SH; else fr.line[l].flags &= ~LF_SH;     // with shadow and highlight, all over or in bands
        render_ref(&fr, img[0], 320); draw_frame(&fr, got[0]); rcp_wait(); data_cache_hit_invalidate(got, sizeof got); for (u8 *p = got[0]; p < got[0] + sizeof got; p++) if ((*p & 0x3f) == 16) *p &= 0xc0;
        int n = 0; for (int y = 0; y < fr.height; y++) for (int x = 0; x < (fr.h40 ? 320 : 256); x++) n += got[y][x] != img[y][x]; if (n) wrong++, debugf("%d lists, %d sprites: %d dots differ\n", g, fr.nspr, n);
    }
    fr.any_sh = 0; for (int l = 0; l < fr.height; l++) fr.line[l].flags &= ~LF_SH;
    debugf("MANY SPRITES: %d of 40 differ, up to %d sprites\n", wrong, most);
    // graphics that change before and while the picture is shown, some KBs of them twice, at any line
    wrong = 0; int two = 0; extern u8 in_display; for (int t = 0; t < 200; t++) {
        #define SCRIBBLE(k) do { int k_ = k; DIRTY(k_ << 10); for (int q = 0; q < 1024; q += 4) if (!(q >> 5 & 3)) *(u32 *)(vram + k_ * 1024 + q) ^= seed * (q + 1); } while (0)
        mid_begin(); in_display = 0; for (int i = RND(10); i--;) SCRIBBLE(RND(64));
        mid_begin(); in_display = 1; int line = 0; for (int i = RND(14); i--;) { line += RND(30); mid_t = line * MCLK_LINE + 1; mid_from = 0x10000; int k = RND(64); if (i & 1) mid_run(mid_t, k << 10, 1024, 4 + RND(60)); SCRIBBLE(k); }      // (every other one at a pace)
        mid_t = 0; in_display = 0; draw_sync(); memset(img, 0, sizeof img); two += render_mid(&fr, img[0], 320) > 0;
        draw_frame(&fr, got[0]); rcp_wait(); data_cache_hit_invalidate(got, sizeof got); for (u8 *p = got[0]; p < got[0] + sizeof got; p++) if ((*p & 0x3f) == 16) *p &= 0xc0;
        int n = 0; for (int y = 0; y < fr.height; y++) for (int x = 0; x < (fr.h40 ? 320 : 256); x++) n += got[y][x] != img[y][x]; if (n) wrong++, debugf("changes %d: %d dots differ\n", t, n);
    }
    debugf("MANY CHANGES: %d of 200 differ, %d were drawn in two parts\n", wrong, two);
    // planes that scroll by columns, in bands with and without, heights of their own or all the same, any layout, with a window; for every other one graphics change on the way
    wrong = two = 0; fr.any_on |= LF_COLS; for (int t = 0; t < 120; t++) {
        int wide = t % 4 == 1, n = wide ? 1 + RND(3) : 1 + RND(10); u8 h40 = fr.h40 ? LF_H40 : 0; fr.nsets = 8; fr.ncols = n;
        for (int k = 0; k < 8; k++) { int sh = wide ? 7 - RND(2) : 5 + RND(2); fr.set[k] = (planes_t){ RND(8) << 13, RND(8) << 13, RND(32) << 11, sh, 0, (1 << sh) - 1, sh == 7 ? 31 : RND(2) ? 63 : 31 }; }
        for (int k = 0; k < n; k++) for (int c = 0; c < 40; c++) fr.cols[k][c] = c > 1 && RND(3) ? fr.cols[k][c - 2] : k && !RND(3) ? fr.cols[k - 1][c] : RND(1024);
        for (int k = 0; k < n; k++) if (!RND(4)) for (int c = 2; c < 40; c++) fr.cols[k][c] = fr.cols[k][c & 1];
        for (int l = 0, k = 0, ha = 0, hb = 0, win = 0, end = 0, set = 0, on = 0; l < fr.height; l++) {
            if (l == end) { end = k == n - 1 ? fr.height : l + RND(2 * fr.height / n) + 1; if (wide) end = (end + 7) & ~7; if (k < n - 1) k++; ha = RND(64) * 16; hb = RND(64) * 16; set = RND(8); win = RND(3) || wide ? 0 : RND(21) << 8 | RND(21); on = (RND(8) ? LF_ON : 0) | (RND(5) ? LF_COLS : 0); }
            line_t *q = &fr.line[l]; q->hs_a = ha + 1 + RND(16); q->hs_b = hb + (l & 32 ? 16 : 1 + RND(16)); q->vs_a = on & LF_COLS ? RND(1024) : ha + l; q->vs_b = on & LF_COLS ? RND(1024) : hb + l; q->flags = on | h40; q->win0 = (win >> 8) * 2; q->win1 = (win & 255) * 2; q->set = set; q->cols = k;
            fr.more[l] = 0;
        }
        // every other one of those: each line somewhere else sideways, in a layout that rsp_gather.S knows
        if (t & 1 && !wide || t % 8 == 6) {
            fr.nsets = 1; fr.set[0].wsh = 5 + RND(2); fr.set[0].wmask = (1 << fr.set[0].wsh) - 1; fr.set[0].hmask = 31;
            for (int l = 0; l < fr.height; l++) { fr.line[l].set = 0; if (fr.line[l].flags & LF_COLS) fr.line[l].hs_a = RND(1024), fr.line[l].hs_b = RND(1024); }
        }
        mid_begin(); in_display = 1; int line = 0; if (t % 4 == 2) for (int i = 6; i--;) { line += RND(40); mid_t = line * MCLK_LINE + 1; mid_from = 0x10000; SCRIBBLE(RND(64)); }
        mid_t = 0; in_display = 0; draw_sync(); memset(img, 0, sizeof img); two += render_mid(&fr, img[0], 320) > 0;
        draw_frame(&fr, got[0]);
        draw_sync(); memset(fr.line, 0x5a, sizeof fr.line); memset(fr.cols, 0xa5, sizeof fr.cols); data_cache_hit_writeback(fr.line, sizeof fr.line); data_cache_hit_writeback(fr.cols, sizeof fr.cols);       // (the next picture's are written over them from now on)
        rcp_wait(); data_cache_hit_invalidate(got, sizeof got); for (u8 *p = got[0]; p < got[0] + sizeof got; p++) if ((*p & 0x3f) == 16) *p &= 0xc0;
        int d = 0, fx = 0, fy = 0; for (int y = 0; y < fr.height; y++) for (int x = 0; x < (fr.h40 ? 320 : 256); x++) if (got[y][x] != img[y][x] && !d++) fx = x, fy = y; if (d && wrong++ < 8) debugf("columns %d: %d dots differ, first at %d,%d, %d bands\n", t, d, fx, fy, n);
    }
    debugf("MANY COLUMNS: %d of 120 differ, %d were drawn in two parts\n", wrong, two);
    for (int i = 0; i < 20; i++) if (part[i].n) debugf("part %d: RSP avg %ldk max %ldk\n", i + 1, part[i].tot / part[i].n * 4 / 3000, part[i].max * 4 / 3000);
    debugf("SCREEN: %d of %d differ, %d were drawn in two parts\n", bad_screens, FRAMES, parts); debugf("DRAW: %d of %d frames differ; RSP avg %ldk max %ldk cycles, CPU %ldk\nDONE\n", bad, FRAMES, tot / FRAMES * 4 / 3000, max * 4 / 3000, cpu / FRAMES * 2 / 1000);
    while (1) {}
}

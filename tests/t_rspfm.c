// FM on the RSP against the C model: random patches, every sample compared, and timed.
#include <libdragon.h>
#include <string.h>
#include <stdlib.h>
#include "../src/jit.h"
#include "../src/md.h"
#include "../src/fm.h"
#include "../src/rcp.h"
static s16 want[2100], got[2200] __attribute__((aligned(16)));
static u32 seed = 99; static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static void wr(u32 t, int b, int r, int v) { fm_write(t, b * 2, r); fm_write(t, b * 2 + 1, v); }
void md_run68k(s32 c) {} void md_vblank(void) {} void md_window(int w, const u8 *at) {} int md_hide(u32 from, u32 to, int on) { return 0; }
int main(void) {
    md.lines = 262; debug_init_isviewer(); jit_init(256 * 1024); rcp_init(); snd_reset(); fmref_reset();   // (jit_init: its interrupts wake SLEEP())
    int bad = 0; u32 tmax = 0, ttot = 0, frames = 300;
    for (int f = 0; f < frames; f++) {
        u32 t = 0;
        if (f % 20 == 0) {
            if (f % 60 == 0) wr(t, 0, 0x22, rnd() & 15);
            for (int ch = 0; ch < 6; ch++) {
                int b = ch / 3, c = ch % 3; wr(t, 0, 0x28, b * 4 + c);
                for (int o = 0; o < 16; o += 4) {
                    wr(t, b, 0x30 + c + o, rnd()); wr(t, b, 0x40 + c + o, rnd() & (rnd() & 1 ? 0x1f : 0x3f)); wr(t, b, 0x50 + c + o, rnd() | (rnd() & 1 ? 0x1c : 8));
                    wr(t, b, 0x60 + c + o, rnd()); wr(t, b, 0x70 + c + o, rnd()); wr(t, b, 0x80 + c + o, rnd());
                }
                wr(t, b, 0xb0 + c, rnd()); wr(t, b, 0xb4 + c, rnd());
            }
            wr(t, 0, 0x27, rnd() & 0x40); wr(t, 0, 0x2b, f % 40 ? 0x80 : 0);
        }
        if (f % 10 == 5) for (int k = 0; k < 40; k++) wr(20000 * k, 0, 0x22, 8 | rnd());        // other rates while the LFO runs
        if (f % 50 == 7) for (int k = 0; k < 4000; k++) wr(200 * k, rnd() & 1, 0x30 + rnd() % 0x60, rnd());        // more changes than there is room for
        for (int k = 0; k < 6; k++) {
            t += rnd() % 140000; int ch = rnd() % 6, b = ch / 3, c = ch % 3;
            wr(t, b, 0xa4 + c, rnd() & 0x3f); wr(t, b, 0xa0 + c, rnd()); wr(t, 0, 0x28, (rnd() & 0xf0) | b * 4 | c);
            for (int d = 0; d < 10; d++) wr(t + d * 1500, 0, 0x2a, rnd());
        }
        for (int k = 0; f % 7 && k < 60; k++) { u32 v = rnd(), at = (k * 14000 + (v >> 20)); psg_write(at, f % 3 ? 0x80 | (v & 0x7f) : v & 63); if (v & 0x700000) psg_write(at, 0x90 | (k & 3) << 5 | (v >> 8 & 15)); fm_write(at, 0, 0x2a); fm_write(at, 1, v >> 12); }
        int n = snd_frame_end(); snd_expand(n); fmref_run(want, n);
        memset(fm_stream, 0x55, n * 4); data_cache_hit_writeback_invalidate(fm_stream, n * 4);        // (the RSP makes it itself)
        u32 t0 = TICKS_READ(); rcp_fm(got, n); rcp_wait(); t0 = TICKS_READ() - t0; ttot += t0; if (t0 > tmax) tmax = t0;
        data_cache_hit_invalidate(got, sizeof got);
        for (int i = 0; i < n * 2 && bad < 10; i++) if (want[i] != got[i]) { debugf("frame %d sample %d.%d: %d, should be %d\n", f, i / 2, i & 1, got[i], want[i]); bad++; break; }
        if (bad >= 10) break;
        snd_frame_next(n);
    }
    // RCP cycles: ticks are 46.875 MHz, the RSP runs at 62.5
    debugf("FM: %s, avg %ldk max %ldk RSP cycles a frame of about 1043k\nDONE\n", bad ? "DIFFERS" : "equal", ttot / frames * 4 / 3000, tmax * 4 / 3000);
    while (1) {}
}

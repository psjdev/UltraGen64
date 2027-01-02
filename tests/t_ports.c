// The sound chips' assembly (src/ports.S) against the same in C (src/sound.c as the PC has it): random writes, reads and frames for
// both. The orders for the synthesis, the lists for the RSP and every answer must be equal.
#include <rdk.h>
#include <string.h>
#include "../src/md.h"
#include "../src/fm.h"
#include "../src/z80.h"
#undef N64
#undef PLACE
#define PLACE(x)
#define SHARED(type, name, ...) static type name __VA_ARGS__
#define ref(x) x##_c
#define fm_write ref(fm_write)
#define fm_reset ref(fm_reset)
#define fm_status ref(fm_status)
#define fm_status_late ref(fm_status_late)
#define fm_status_68k ref(fm_status_68k)
#define fm_echo ref(fm_echo)
#define fm_wait ref(fm_wait)
#define fm_stays ref(fm_stays)
#define wr_more ref(wr_more)
#define psg_write ref(psg_write)
#define snd_expand ref(snd_expand)
#define snd_reset ref(snd_reset)
#define snd_frame_end ref(snd_frame_end)
#define snd_frame_next ref(snd_frame_next)
#define snd_stretch ref(snd_stretch)
#define snd_lists ref(snd_lists)
#define fm_cmd ref(fm_cmd)
#define fm_stream ref(fm_stream)
#define fm_ncmd ref(fm_ncmd)
#define snd_full ref(snd_full)
#define fm_ran ref(fm_ran)
#define snd_busy ref(snd_busy)
#define snd_told ref(snd_told)
extern u32 *fm_cmd; extern s16 *fm_stream; extern int fm_ncmd; extern snd_lists_t snd_lists;
void fm_write(u32 t, int port, u32 v), fm_reset(u32 t), psg_write(u32 t, u32 v), snd_reset(void), snd_frame_next(int n), snd_stretch(s32 t), snd_expand(int n);
u32 fm_status(u32 t), fm_status_68k(u32 t), fm_echo(void), fm_wait(u32 t); int snd_frame_end(void);
#include "../src/sound.c"
#undef fm_write
#undef fm_reset
#undef fm_status
#undef fm_status_68k
#undef fm_echo
#undef fm_wait
#undef psg_write
#undef snd_reset
#undef snd_frame_end
#undef snd_frame_next
#undef snd_stretch
#undef snd_lists
#undef fm_cmd
#undef fm_ncmd
u32 fm_wait(u32 t);
extern void md_vblank(void), md_run68k(s32 c), md_window(int w, const u8 *at); void md_vblank(void) { } void md_run68k(s32 c) { } void md_window(int w, const u8 *at) { } int md_hide(u32 a, u32 b, int on) { return 0; }
static u32 seed = 12345; static u32 rnd(void) { seed = seed * 1664525 + 1013904223; return seed >> 12; }
static u32 bad, checks; static void same(const char *what, u32 a, u32 b, u32 at) { checks++; if (a != b && bad++ < 10) debugf("%s: %lx, C %lx (%lx)\n", what, a, b, at); }
int main(void) {
    debug_init_isviewer(); md.lines = 262; snd_reset(); ref(snd_reset)(); u32 frames = 0, writes = 0;
    for (; frames < 400 && !bad; frames++) {
        static const u8 r[16] = { 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90, 0xa0, 0xa4, 0xb0, 0xb4, 0x28, 0x27, 0x2a, 0x22, 0x24 }; static u8 key[6];
        int kind = frames % 8, n = kind == 7 ? 6000 : 20 + rnd() % 600; if (!(frames % 97)) { md.lines = rnd() & 1 ? 262 : 313; }
        u32 t = 0, end = md.lines * MCLK_LINE; if (!(rnd() % 40)) fm_reset(0), ref(fm_reset)(0);
        for (int i = 0; i < n; i++) {
            t += rnd() % (2 * end / n); if (rnd() & 1) t += rnd() & 15; int port = 0, reg = r[rnd() & 15], v = rnd() & 255, half = reg >= 0x30 ? rnd() & 1 : 0;
            if (kind == 1 && rnd() & 7) reg = 0x2a, half = 0, v = rnd() & 1 ? v : 0x80; if (kind == 2 && rnd() & 3) reg = 0x28, v = key[rnd() % 6];
            if (reg == 0x28) { if (rnd() & 3) v = key[rnd() % 6]; else key[rnd() % 6] = v; }
            if (reg == 0x27 && rnd() & 3) v = 0x15 | (v & 0x20); if (reg == 0x90 && rnd() & 15) v = 0; if (reg == 0x22 && rnd() & 3) v = 0;
            if (reg == 0x24) reg += rnd() % 3; else if (reg >= 0x30) reg += rnd() % (reg < 0xa0 ? 16 : 3); if (reg == 0x28 && !(rnd() & 63)) half = 1; if (!(rnd() & 63)) reg = rnd() & 255;
            port = half * 2; fm_write(t, port, reg); ref(fm_write)(t, port, reg); port |= 1;
            for (int k = 1 + !(rnd() & 3); k--; ) { fm_write(t, port, v); ref(fm_write)(t, port, v); writes++; }
            if (kind != 1 && !(rnd() & 3)) { v = rnd() & 255; if (rnd() & 1) v = 0x90 | (v & 0x6f); psg_write(t, v); ref(psg_write)(t, v); }
            if (!(rnd() & 1)) { u32 u = t + rnd() % 3000; same("status", fm_status(u), ref(fm_status)(u), u); }
            if (!(rnd() & 7)) same("status, 68000", fm_status_68k(t), ref(fm_status_68k)(t), t);
            if (!(rnd() & 7)) same("other address", fm_echo(), ref(fm_echo)(), t);
            if (!(rnd() & 15)) same("wait", fm_wait(t), ref(fm_wait)(t), t);
        }
        int a = snd_frame_end(), b = ref(snd_frame_end)(); same("samples", a, b, frames); same("orders", fm_ncmd, ref(fm_ncmd), frames);
        for (int i = 0; i < fm_ncmd && !bad; i++) same("order", fm_cmd[i], ref(fm_cmd)[i], i);
        same("samples of the DAC", snd_lists.nword, ref(snd_lists).nword, frames); same("edges", snd_lists.nedge, ref(snd_lists).nedge, frames); same("start", snd_lists.start, ref(snd_lists).start, frames);
        for (int i = 0; i < snd_lists.nword && !bad; i++) same("DAC", snd_lists.word[i], ref(snd_lists).word[i], i);
        for (int i = 0; i < snd_lists.nedge && !bad; i++) same("edge", snd_lists.edge[i], ref(snd_lists).edge[i], i);
        if (!(rnd() & 7)) { s32 s = rnd() & 8 ? (s32)(rnd() % 4000) - 2000 : (s32)(rnd() % 160000) - 10000; snd_frame_next(a); ref(snd_frame_next)(b); snd_stretch(s); ref(snd_stretch)(s); } else { snd_frame_next(a); ref(snd_frame_next)(b); }
    }
    debugf("PORTS TEST: %ld frames, %ld writes, %ld checks, %ld wrong\nDONE\n", frames, writes, checks, bad); for (;;) ;
}

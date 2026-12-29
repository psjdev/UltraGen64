// The marks that sprites leave in the video chip's status, on the PC: two dots in one place, and too many sprites on a line.
#include <stdio.h>
#include <string.h>
#include "../src/md.h"
#include "../src/m68k.h"
static u8 rom[0x80000], ram[65536], vr[65536], sr[65536]; static frame_t fr; static s16 dots[4]; static int bad;
void md_vblank(void) {} void md_run68k(s32 c) {} void md_window(int w, const u8 *at) {} int md_hide(u32 a, u32 b, int on) { return 0; }
u8 *md_rom_at(const u8 *a) { return (u8 *)a; }
static void w16(u32 a, u32 v) { vr[a] = v >> 8; vr[a + 1] = v; }
static void at_line(int l) { md.held = 0; cpu68k.cycles = 0; md.slice_end = (l * MCLK_LINE + 1500) / 7; }
static void sprite(int k, int x, int y, int cell, int link) {
    vdp_write(4, 0x8f02); vdp_write(4, 0x4000 | (0xe000 + k * 8 & 0x3fff)); vdp_write(4, 3);
    vdp_write(0, y + 128); vdp_write(0, link); vdp_write(0, cell); vdp_write(0, x + 128);
}
static u32 ask(int bit, int line) {      // btst #bit,$c00005 in that line, 0: after the picture
    static const u8 op[8] = { 8, 0x39, 0, 0, 0, 0xc0, 0, 5 }; memcpy(rom + 0x200, op, 8); rom[0x203] = bit; cpu68k.pc = 0x208;
    at_line(line ? line : 230); return vdp_read(4) >> bit & 1;
}
static void is(const char *what, u32 got, u32 want) { if (got != want) printf("marks: %s: %d, not %d\n", what, got, want), bad = 1; }
static void begin(int wide) {
    vdp_reset(); at_line(0); vdp_write(4, 0x8164); vdp_write(4, wide ? 0x8c81 : 0x8c00); vdp_write(4, 0x8570); w16(32, 0xf000);
    for (int k = 0; k < 8; k++) vr[64 + k * 4] = vr[65 + k * 4] = vr[66 + k * 4] = vr[67 + k * 4] = 0x11;      // cell 1: one dot, cell 2: full
    vdp_frame_start();
}
static void end(void) { at_line(225); vdp_frame_end(); }
int main(void) {
    frame = &fr; md_init(rom, sizeof rom, ram, vr, sr); md_reset();
    begin(1); sprite(0, 50, 100, 2, 1); sprite(1, 57, 107, 1, 0); is("a dot on the corner", (ask(5, 90), ask(5, 120)), 1); is("read away", ask(5, 130), 0); end();
    begin(1); sprite(0, 50, 100, 2, 1); sprite(1, 58, 107, 1, 0); is("side by side", ask(5, 120), 0); end();
    begin(1); sprite(0, 50, 100, 1, 1); sprite(1, 51, 100, 1, 0); is("empty dots", ask(5, 120), 0); end();
    begin(1); sprite(0, 50, 100, 1, 1); sprite(1, 43, 100, 0x801, 0); is("mirrored", ask(5, 120), 1); end();
    begin(1); sprite(0, -8, 100, 2, 1); sprite(1, -8, 100, 2, 0); is("outside", ask(5, 120), 0); end();
    begin(1); sprite(0, 50, 100, 2, 1); sprite(1, 50, 100, 2, 0); is("not there yet", ask(5, 90), 0); is("but then", ask(5, 105), 1); end();
    for (int wide = 0; wide < 2; wide++) for (int more = 0; more < 2; more++) {
        int n = (wide ? 20 : 16) + more; begin(wide); for (int k = 0; k < n; k++) sprite(k, k * 9, 60, 2, k == n - 1 ? 0 : k + 1);
        is(more ? "one too many" : "as many as fit", ask(6, 80), more); end();
    }
    begin(1); sprite(0, 50, 200, 2, 1); sprite(1, 50, 200, 2, 0); ask(5, 100); end(); is("after the picture", ask(5, 0), 1);
    if (!bad) puts("the sprites' marks are right"); return bad;
}

// Writes to the video chip that games make by the thousand, for the translated code (jit_entry.S). The Makefile has the
// compiler keep the registers that hold the 68000's: what isn't simple is left to vdp.c, and nothing outside is called.
#include "vdp_queue.h"
#include "z80.h"
#define R(n) vdp.reg[n]
extern u64 vram_dirty; extern u8 copying;
// (in one copy each: small enough to stay in the part of the instruction cache that is kept free for them)
static __attribute__((noinline)) int word(u32 v) {
    u32 a = vdp.addr; if (a & 1 || a - sat_base < 640) return 0;
    if (in_display) {
        if (a - hs_base < 1024) return 0;
        if (R(1) & 0x40) queue_put(R(12) & 1, 1);
    }
    *(u16 *)(vram + a) = v; vram_dirty |= 1ull << (63 - (a >> 10)); vdp.addr = a + R(15); return 1;
}
// Colours, n of them, as long as they are for a line that has been noted up to the one before (color() in vdp.c)
static __attribute__((noinline)) int colors(u32 v, int n) {
    if (in_display) {
        u32 t = TO_MCLK(md.slice_end - md.held - cpu68k.cycles), q = R(1) & 0x40 ? queue[(queue_at + n - 1) & 3] : 0;
        if ((s32)((q > t ? q : t) + 30 + MCLK_LINE - (3326 + 1280)) >= vdp.line_done * MCLK_LINE || frame->nchanges > MAXCHANGE - 2) return 0;
    }
    if (n == 1) v <<= 16;
    for (; n--; v <<= 16) {
        if (in_display && R(1) & 0x40) queue_put(R(12) & 1, 0);
        u32 i = vdp.addr >> 1 & 63, c = v >> 16 & 0xeee; vdp.addr += R(15);
        if (vdp.cram[i] == c) continue;
        vdp.cram[i] = c; if (!in_display) continue;
        int k = frame->nchanges++; vdp.pal_dirty = 1; frame->change[k].pal = frame->npals; frame->change[k].i = i; frame->change[k].v = c;
    }
    vdp.pending = 0; return 1;
}
int fast_w(u32 v) {
    if ((vdp.code & 15) == 3 && !vdp.fill) return colors(v, 1);
    if ((vdp.code & 15) != 1 || vdp.fill || copying) return 0;
    if (!word(v)) return 0;
    vdp.pending = 0; return 1;
}
int fast_l(u32 v) {
    if ((vdp.code & 15) == 3 && !vdp.fill) return colors(v, 2);
    if ((vdp.code & 15) != 1 || vdp.fill || copying) return 0;
    u32 a = vdp.addr, b = (u16)(a + R(15)); if (a & 1 || b & 1 || a - sat_base < 640 || b - sat_base < 640 || a - hs_base < 1024 || b - hs_base < 1024) return 0;
    for (int k = 2; k--; v <<= 16) word(v >> 16);
    vdp.pending = 0; return 1;
}
int fast_cmd(u32 v) {
    if (vdp.pending || v >> 30 == 2 || v & 0x80) return 0;
    vdp.addr = (v >> 16 & 0x3fff) | (v & 3) << 14; vdp.code = v >> 30 | (v >> 2 & 0x3c); return 1;
}
// The Z80's memory while the Z80 stands still. x: address and value (jit_entry.S)
static inline __attribute__((always_inline)) int zread(u32 *x, int sign) {
    if (!md.z80_bus || x[0] & 0x4000) return 0;
    u32 v = z80_ram[x[0] & 0x1fff]; cpu68k.cycles--; x[1] = sign ? (u32)(s8)v : v; return 1;
}
int fast_zlb(u32 *x) { return zread(x, 1); }
int fast_zlbu(u32 *x) { return zread(x, 0); }
int fast_zsb(u32 *x) {
    if (!md.z80_bus || x[0] & 0x4000) return 0;
    u8 *p = &z80_ram[x[0] & 0x1fff], v = x[1]; if (*p != v) { if (p[0x2000]) return 0; *p = v; }      // (the marks of its translated code lie behind it)
    cpu68k.cycles--; return 1;
}

// Writes to the video chip that games make by the thousand, for the translated code (jit_entry.S). The Makefile has the
// compiler keep the registers that hold the 68000's: what isn't simple is left to vdp.c, and nothing outside is called.
#include "vdp_queue.h"
#include "z80.h"
#include "eeprom.h"
#include "jit.h"
#define R(n) vdp.reg[n]
__attribute__((noinline)) void waited(void) {
    if (md.stepping || jit_x[8] == (u32)fast_late) return;
    struct late *l = LATE_OF(jit_x[8]); if (l->ra == jit_x[8] && l->gen == jit_flushes && cpu68k.cycles >= l->rest) return;       // (most of the time: there's enough for the rest of it)
    jit_x[10] = jit_x[8], jit_x[8] = (u32)fast_late;
}
_Static_assert(__builtin_offsetof(md_t, per_clk) == 80 && __builtin_offsetof(md_t, clk) == 84, "queue_wait() in jit_entry.S has these");
_Static_assert(__builtin_offsetof(vdp_t, addr) == 240 && __builtin_offsetof(vdp_t, code) == 242 && __builtin_offsetof(vdp_t, pending) == 243 && __builtin_offsetof(vdp_t, fill) == 260, "vram_put in jit_entry.S has these");
extern const u16 queue_slots[2][32] __attribute__((alias("slots")));
extern u8 copying;
#define FIRST(a) ((long long)(vram_dirty << ((a) >> 10)) >= 0)       // the first change of its KB is for vdp.c
// (in one copy each: small enough to stay in the part of the instruction cache that is kept free for them)
static __attribute__((noinline)) int word(u32 v) {
    u32 a = vdp.addr, o = a - sat_base; if (a & 1 || FIRST(a)) return 0;
    if (o < 640) {              // the sprite table, of which the chip keeps a part for itself: while the picture is shown only if nothing changes
        u32 *c = &vdp.satcache[o >> 3]; if (in_display && (*(u16 *)(vram + a) != v || (!(o & 4) && (u16)(*c >> (o & 2 ? 0 : 16)) != v))) return 0;
        if (!(o & 4)) ((u16 *)c)[o >> 1 & 1] = v;
    }
    if (in_display) {
        if (a - hs_base < 1024) return 0;
        if (R(1) & 0x40) queue_put(R(12) & 1, 1);
    }
    *(u16 *)(vram + a) = v; vdp.addr = a + R(15); return 1;
}
// Colours, n of them, as long as they are for a line that has been noted up to the one before (color() in vdp.c)
// With queue_put() of vdp_queue.h in it, so that nothing is worked out twice.
static __attribute__((noinline)) int colors(u32 v, int n) {
    u32 a = vdp.addr, inc = R(15); if (n == 1) v <<= 16;
    if (!in_display) {
        for (; n--; v <<= 16, a += inc) vdp.cram[a >> 1 & 63] = v >> 16 & 0xeee;
        vdp.addr = a; vdp.pending = 0; return 1;
    }
    frame_t *f = frame; int at = queue_at, on = R(1) & 0x40; s32 cycles = cpu68k.cycles; u32 base = md.slice_end - md.held, t = TO_MCLK(base - cycles);
    if (on) { u32 q = queue[(at + n - 1) & 3]; if (q < t) q = t; if ((s32)(q + 30 + MCLK_LINE - (3326 + 1280)) >= vdp.line_done * MCLK_LINE || q + 30 >= queue_end) return 0; }
    else if ((s32)(t + MCLK_LINE - (3326 + 1280)) >= vdp.line_done * MCLK_LINE) return 0;
    if (f->nchanges > MAXCHANGE - 10) return 0;
    u16 *note = &f->change[f->nchanges], *first = note; u32 fresh = vdp.pal_dirty ? 0 : CHANGE_NEW, last = queue[(at + 3) & 3], line = queue_line; int k = queue_slot, wide = R(12) & 1;
    if (on && wide != queue_wide) k = -1, queue_wide = wide;
    for (;;) {
        if (on) {
            u32 q = queue[at], w = 0; if (q > t) { w = TO_68K(q - t) + 1; cycles -= w; t += TO_MCLK(w); }
            if (last < t) last = t;
            k++; while (last - line >= MCLK_LINE) { line += MCLK_LINE; k -= wide ? 18 : 16; }
            if (k < 0) k = 0;
            const u16 *s = &slots[wide][k]; u32 x = last - line; while (x >= *s) s++, k++;
            queue[at] = last = line + *s; at = (at + 1) & 3; if (w) t = TO_MCLK(base - cycles);
        }
        u32 i = a >> 1 & 63, c = v >> 16 & 0xeee; a += inc;
        if (vdp.cram[i] != c) { vdp.cram[i] = c; FRESH(note); *note++ = fresh | CHANGE(i, c); fresh = 0; }
        if (!--n) break;
        v <<= 16;
    }
    if (on) { queue_at = at, queue_slot = k, queue_line = line; cpu68k.cycles = cycles; WAITED(); }
    if (note != first) f->nchanges += note - first, vdp.pal_dirty = 1;
    vdp.addr = a; vdp.pending = 0; return 1;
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
    u32 a = vdp.addr, b = (u16)(a + R(15)); if (a & 1 || b & 1 || a - sat_base < 640 || b - sat_base < 640 || a - hs_base < 1024 || b - hs_base < 1024 || FIRST(a) || FIRST(b)) return 0;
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
    u8 *p = &z80_ram[x[0] & 0x1fff], v = x[1]; if (*p != v) { if (p[0x3000]) return 0; *p = v; }      // (the marks of its translated code lie behind it)
    cpu68k.cycles--; return 1;
}
// The Z80's bus (A11100), as in md.c, as long as the Z80 has nothing to do before: sound drivers take it, ask whether they have it,
// and give it back, for each note. While it stands still its clock is only put right at the end.
static inline __attribute__((always_inline)) u32 clocks_now(void) { return TO_MCLK(md.slice_end - md.held - cpu68k.cycles); }
static __attribute__((noinline)) int bus_asked(u32 *x, int sign) {
    if ((x[0] & 0xffff) != 0x1100 || !md.z80_bus) return 0;
    u32 v = (seen_word() >> 8 & 0xfe) | (md.z80_reset != 0); x[1] = sign ? (u32)(s8)v : v; return 1;       // (last_word() in md.c)
}
__attribute__((noinline)) int fast_bus(u32 *x, int bit) {
    if ((x[0] & 0xffffff) != 0xa11100) return 0;
    u32 t = clocks_now(); if (!md.z80_bus && !md.z80_reset && (s32)(t - md.z80_t) >= 15) return 0;
    if ((md.z80_bus || md.z80_reset) && (s32)(t - md.z80_t) > 0) md.z80_t = t;
    md.z80_bus = x[1] >> bit & 1; return 1;
}
// The controllers, as pad_r() and io_w() in md.c have them, but for four on an adapter: some games ask for them all the time.
static inline __attribute__((always_inline)) u32 pad_time(void) { return md.frames * (u32)(LINES * MCLK_LINE) + TO_MCLK(md.slice_end - md.held - cpu68k.cycles); }
#define PAD_PORT(a) (((a) >> 1 & 0x7fff) - 1)       // 0, 1: a pad's lines
static inline __attribute__((always_inline)) int pad_read(u32 *x, int sign) {
    u32 p = PAD_PORT(x[0]), ctrl, data, v = 0x7f; if (p > 1) return bus_asked(x, sign); if (md.tap || md.pad_low[p]) return 0;
    ctrl = md.pad_ctrl[p]; data = md.pad_data[p];
    if (p < md.npads) {
        u32 b = ~md.pad[p]; int n = md.pad_th[p] >> 1; if (n && (md.three || pad_time() - md.pad_t[p] > 90000)) n = 0;
        if (((data & ctrl) | ~ctrl) & 0x40) v = 0x40 | (n == 3 ? (b >> 8 & 15) | (b & 0x30) : b & 0x3f);
        else { v = (b >> 2 & 0x30) | (b & 3); if (n == 2) v &= 0x30; else if (n == 3) v |= 15; }
    }
    v = (v & ~ctrl) | (data & (ctrl | 0x80)); x[1] = sign ? (u32)(s8)v : v; return 1;
}
int fast_plb(u32 *x) { return pad_read(x, 1); }
int fast_plbu(u32 *x) { return pad_read(x, 0); }
int fast_psb(u32 *x) {
    u32 p = PAD_PORT(x[0]), v = x[1] & 0xff, ctrl, n, th; if (p > 1) return fast_bus(x, 0); if (md.tap) return 0;
    md.pad_data[p] = v; ctrl = md.pad_ctrl[p]; th = ((v & ctrl) | ~ctrl) >> 6 & 1; n = md.pad_th[p];
    if ((n ^ th) & 1 || n > 1) {
        u32 t = pad_time(); if (t - md.pad_t[p] > 90000) n &= 1;
        if (th && !(n & 1)) { if (n < 8) n += 2; md.pad_t[p] = t; }
        md.pad_th[p] = (n & ~1) | th;
    }
    return 1;
}
// Bytes for a serial EEPROM, as mdcart_w() in cart.c has them: some games read a whole save bit by bit as they start
int fast_csb(u32 *x) {
    u32 a = x[0] & 0xffffff, v = x[1]; int scl = v >> 1 & 1, sda = v & 1; if (md.sram_on) return 0;
    if (cart_wire == CODE) { if (a - 0x300000 >= 0x80000 || !ee.bits) return 0; }
    else if (a >= 0x300000) return 0;
    else if (cart_wire == ACC32) { if (a & 1) scl = ee.scl; else scl = sda, sda = ee.sda; }
    else if (cart_wire == SEGA) { if (!(a & 1)) return 1; }
    else if (cart_wire != ACC16) return 0;
    ee_line(scl, sda); return 1;
}

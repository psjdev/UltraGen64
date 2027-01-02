// Writes to the video chip that games make by the thousand, for the translated code (jit_entry.S). The Makefile has the
// compiler keep the registers that hold the 68000's: what isn't simple is left to vdp.c, and nothing outside is called.
#include "vdp_queue.h"
#include "z80.h"
#include "eeprom.h"
#include "jit.h"
#define R(n) vdp.reg[n]
__attribute__((noinline)) void waited(void) {
    if (md.stepping || jit_x[8] == (u32)fast_late) return;
    u32 ra = jit_x[8]; struct late *l = LATE_OF(ra, 0); if (l->ra != ra) l = LATE_OF(ra, 1); if (IS_LATE(l, ra) && cpu68k.cycles >= l->rest) return;       // (most of the time: there's enough for the rest of it)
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
        if (a - hs_base < 1024 && *(u16 *)(vram + a) != v) return 0;
        if (R(1) & 0x40) queue_put(R(12) & 1, 1);
    }
    *(u16 *)(vram + a) = v; vdp.addr = a + R(15); return 1;
}
static inline __attribute__((always_inline)) u32 clocks_now(void) { return TO_MCLK(md.slice_end - md.held - cpu68k.cycles); }
// Is a change at this time for a line that has been noted up to the one before? (before_change() in vdp.c, of which s comes)
static inline __attribute__((always_inline)) int noted(u32 t, int s) { return (s32)(t + s) < vdp.line_done * MCLK_LINE; }
enum { S_VS = MCLK_LINE - 2526, S_NOW = MCLK_LINE - (3326 + 1280) };
extern u8 cols_new; extern u32 line_mask;
static __attribute__((noinline)) int several_lines(int upto) {
    frame_t *f = frame; int l = vdp.line_done, wy = (R(18) & 0x1f) * 8, hm = R(11) & 3;
    typedef u64 __attribute__((may_alias)) four; four *o = (four *)&f->line[l];
    if (upto > f->height) upto = f->height; if (l >= upto) return 1;
    if (!l || vdp.line_dirty | vdp.set_dirty | f->interlace || (wy >= l && wy < upto) || o[-1] >> 56 & LF_COLS) return 0;
    if (vdp.pal_dirty) f->npals++, vdp.pal_dirty = 0;
    u64 what = (o[-1] & ~(0xffull << 48)) | (u64)(f->npals - 1) << 48; u32 m = (8u << f->set[o[-1] >> 24 & 0xff].wsh) - 1, both = m << 16 | m, va = vdp.vsram[0], vb = vdp.vsram[1]; vdp.line_done = upto;
    for (const u8 *hs = vram + hs_base; l < upto; ) {
        int to = hm == 0 ? upto : hm == 2 ? (l | 7) + 1 : l + 1; if (to > upto) to = upto; f->more[l] = to - l - 1;
        u32 v = *(const u32 *)(hs + (hm == 0 ? 0 : hm == 3 ? l * 4 : hm == 2 ? (l >> 3) * 32 : (l & 7) * 4)); u64 a = (u64)(((0u - (v & 0xffff0000u)) | (-v & 0xffff)) & both) << 32;
        do { CLAIM(o); o[0] = a | (u64)((va + l) & 0xffff) << 16 | ((vb + l) & 0xffff); o[1] = what; o += 2; } while (++l < to);
    }
    return 1;
}
// Notes the lines up to the one that this time (with s, as above) lies in, as vdp_catch_up() would, if they are like the line before
// but for the scrolling and the colours. Games that change something on every line come here for each. (vdp_catch_up() asks here too.)
// One line, the usual case, has a way of its own that needs few registers.
__attribute__((noinline)) int note_lines(int upto) {
    int l = vdp.line_done; if (upto != l + 1) return several_lines(upto);
    frame_t *f = frame; typedef u64 __attribute__((may_alias)) four;
    if (upto > f->height) return 1;
    if (!l || vdp.line_dirty | vdp.set_dirty | f->interlace || (R(18) & 0x1f) * 8 == l) return 0;
    four *o = (four *)&f->line[l]; u64 what = o[-1]; if (what >> 56 & LF_COLS) return 0;
    CLAIM(o); o[1] = what; f->more[l] = 0; vdp.line_done = upto;
    if (vdp.pal_dirty) f->npals++, vdp.pal_dirty = 0;
    ((u8 *)o)[9] = f->npals - 1;
    int hm = R(11); u32 at = (hm & 2 ? hm & 1 ? l : l & ~7 : hm & 1 ? l & 7 : 0) * 4, v = *(const u32 *)(vram + hs_base + at);
    ((u32 *)o)[0] = ((0u - (v & 0xffff0000u)) | (-v & 0xffff)) & line_mask;
    ((u32 *)o)[1] = (vdp.vsram[0] + l) << 16 | ((vdp.vsram[1] + l) & 0xffff);
    return 1;
}
static inline __attribute__((always_inline)) int line_at(s32 t) { int l = vdp.line_done; if (t >= (l + 1) * MCLK_LINE) return t / MCLK_LINE + 1; return l + (t >= l * MCLK_LINE); }      // (the first line behind it; most often the next)
// Colours, n of them, as long as they are for a line that has been noted up to the one before (color() in vdp.c)
// With queue_put() of vdp_queue.h in it, so that nothing is worked out twice.
static __attribute__((noinline)) int colors(u32 v, int n) {
    u32 a = vdp.addr, inc = R(15); if (n == 1) v <<= 16;
    if (!in_display) {
        for (; n--; v <<= 16, a += inc) vdp.cram[a >> 1 & 63] = v >> 16 & 0xeee;
        vdp.addr = a; vdp.pending = 0; return 1;
    }
    frame_t *f = frame; int at = queue_at, on = R(1) & 0x40; s32 cycles = cpu68k.cycles; u32 base = md.slice_end - md.held, t = TO_MCLK(base - cycles);
    if (f->nchanges > MAXCHANGE - 10 || (copying && !f->nchanges)) return 0;
    u32 late = t; if (on) { u32 q = queue[(at + n - 1) & 3]; if (late < q) late = q; late += 30; if (late >= queue_end) return 0; }
    int same = vdp.cram[a >> 1 & 63] == (v >> 16 & 0xeee) && (n == 1 || vdp.cram[(a + inc) >> 1 & 63] == (v & 0xeee));     // (then nothing has to be noted for it)
    if (!same && !noted(late, S_NOW)) { u32 q = queue[at]; if (!on || q < t) q = t; int l = line_at(late + S_NOW); if (noted(q, S_NOW) || line_at(q + S_NOW) != l || !note_lines(l)) return 0; }      // (all of them in one line)
    u16 *note = &f->change[f->nchanges], *first = note; u32 fresh = vdp.pal_dirty ? 0 : CHANGE_NEW, last = queue[(at + 3) & 3], line = queue_line; int k = queue_slot, wide = R(12) & 1;
    if (on && wide != queue_wide) k = -1, queue_wide = wide;
    for (;;) {
        if (on) {
            u32 q = queue[at], w = 0; if (q > t) { w = TO_68K(q - t) + 1; cycles -= w; t += TO_MCLK(w); }
            if (last < t) last = t;
            k++; while (last - line >= MCLK_LINE) { line += MCLK_LINE; k -= wide ? 18 : 16; }
            u32 x = last - line; if (k <= 0) k = SLOT_NEAR(x);
            const u16 *s = &slots[wide][k]; while (x >= *s) s++, k++;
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
// Words for the scroll memory, n of them, in the same way
// (from vsram_put in jit_entry.S: a change at `first` that the chip gets to by `late`, for a line that isn't noted yet)
int note_vs(u32 first, u32 late) { int l = line_at(late + S_VS); return (s32)(first + S_VS) >= (l - 1) * MCLK_LINE && note_lines(l); }
_Static_assert(__builtin_offsetof(vdp_t, vsram) == 160 && __builtin_offsetof(vdp_t, line_done) == 264 && S_VS == 894, "vsram_put in jit_entry.S has these");
static __attribute__((noinline)) int scroll(u32 v, int n) {
    u32 a = vdp.addr, inc = R(15); if (n == 1) v <<= 16;
    if (in_display) {
        s32 cycles = cpu68k.cycles; u32 base = md.slice_end - md.held, t = TO_MCLK(base - cycles); int on = R(1) & 0x40, at = queue_at; if (t >= queue_end) return 0;
        u32 first = t, late = t; if (on) { u32 q = queue[at]; if (q > t) first = q; q = queue[(at + n - 1) & 3]; if (q > t) late = q; late += 30; if (late >= queue_end) return 0; }
        #define IS(a, x) (((a) >> 1 & 63) >= 40 || vdp.vsram[(a) >> 1 & 63] == ((x) & 0x7ff))
        if (!(IS(a, v >> 16) && (n == 1 || IS(a + inc, v))) && !noted(late, S_VS)) { int l = line_at(late + S_VS); if ((s32)(first + S_VS) < (l - 1) * MCLK_LINE || !note_lines(l)) return 0; }       // (all of them for one line)
        if (on) {
            u32 last = queue[(at + 3) & 3], line = queue_line; int k = queue_slot, wide = R(12) & 1; const u16 *row = slots[wide]; if (wide != queue_wide) k = -1, queue_wide = wide;
            for (int i = n; ; ) {
                u32 q = queue[at]; if (q > t) { u32 w = TO_68K(q - t) + 1; cycles -= w; t += TO_MCLK(w); }
                if (last < t) last = t;
                k++; u32 x = last - line; while (x >= MCLK_LINE) line += MCLK_LINE, x -= MCLK_LINE, k -= wide ? 18 : 16;
                if (k <= 0) k = SLOT_NEAR(x);
                while (x >= row[k]) k++;
                queue[at] = last = line + row[k]; at = (at + 1) & 3; if (!--i) break;
            }
            queue_at = at; queue_slot = k; queue_line = line; if (cycles != cpu68k.cycles) { cpu68k.cycles = cycles; WAITED(); }
        }
    }
    for (;;) {
        u32 i = a >> 1 & 63, x = v >> 16 & 0x7ff; if (i < 40 && vdp.vsram[i] != x) vdp.vsram[i] = x, cols_new = 1;
        a += inc; if (!--n) break;
        v <<= 16;
    }
    vdp.addr = a; vdp.pending = 0; return 1;
}
int fast_w(u32 v) {
    if ((vdp.code & 15) == 5 && !vdp.fill) return scroll(v, 1);
    if ((vdp.code & 15) == 3 && !vdp.fill) return colors(v, 1);
    if ((vdp.code & 15) != 1 || vdp.fill || copying) return 0;
    if (!word(v)) return 0;
    vdp.pending = 0; return 1;
}
int fast_l(u32 v) {
    if ((vdp.code & 15) == 5 && !vdp.fill) return scroll(v, 2);
    if ((vdp.code & 15) == 3 && !vdp.fill) return colors(v, 2);
    if ((vdp.code & 15) != 1 || vdp.fill || copying) return 0;
    u32 a = vdp.addr, b = (u16)(a + R(15)); if (a & 1 || b & 1 || a - sat_base < 640 || b - sat_base < 640 || a - hs_base < 1024 || b - hs_base < 1024 || FIRST(a) || FIRST(b)) return 0;
    for (int k = 2; k--; v <<= 16) word(v >> 16);
    vdp.pending = 0; return 1;
}
// A register (reg_w() in vdp.c): 0 for those that more hangs on, or if lines have to be noted first
static __attribute__((noinline)) int plain_reg(u32 r, u32 v) {
    if (r >= 24 || R(r) == v) return 1;
    if (r > 10 && !(R(1) & 4)) return 0;
    if (r == 10) return !md_wide.on;
    if (r == 15 || r >= 19) return 1;
    // 5, 12 and 13 move tables, bits of 0 and 1 let interrupts in or change the whole chip
    if (0x3020 >> r & 1 || (r < 2 && (R(r) ^ v) & (r ? 0x24 : 0x10))) return 0;
    if (!in_display) return 1;
    u32 t = clocks_now(); return noted(t, S_NOW) || note_lines(line_at(t + S_NOW));
}
static __attribute__((noinline)) void set_reg(u32 r, u32 v) {
    if (r >= 24 || R(r) == v) return;
    R(r) = v; if (r == 10 || r == 15 || r >= 19) return;
    vdp.line_dirty = 1; if (0x1001c >> r & 1) vdp.set_dirty = 1;
}
// Words for the control port, and long ones: registers and addresses, but not what starts a copy
int fast_ctl(u32 v) {
    if (vdp.pending) {
        if (v & 0x80 && R(1) & 0x10) return 0;
        vdp.pending = 0; vdp.addr = (vdp.addr & 0x3fff) | (v & 3) << 14; vdp.code = (vdp.code & 3) | (v >> 2 & 0x3c); return 1;
    }
    if ((v & 0xc000) != 0x8000) { vdp.pending = 1; vdp.addr = (vdp.addr & 0xc000) | (v & 0x3fff); vdp.code = (vdp.code & 0x3c) | v >> 14; return 1; }
    u32 r = v >> 8 & 31; v &= 0xff; if (!plain_reg(r, v)) return 0;
    set_reg(r, v); vdp.code &= 0x3c; return 1;
}
int fast_cmd(u32 v) {
    if (vdp.pending) return 0;
    if (v >> 30 == 2) {
        if ((v & 0xc000) != 0x8000) return 0;
        u32 r = v >> 24 & 31, x = v >> 16 & 0xff, q = v >> 8 & 31, y = v & 0xff; if (!plain_reg(r, x) || !plain_reg(q, y)) return 0;
        set_reg(r, x); set_reg(q, y); vdp.code &= 0x3c; return 1;
    }
    if (v & 0x80 && R(1) & 0x10) return 0;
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
    u32 p = PAD_PORT(x[0]), ctrl, data, v = 0x7f; if (p > 1) return bus_asked(x, sign); if (TAP_ON || md.pad_low[p]) return 0;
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
    u32 p = PAD_PORT(x[0]), v = x[1] & 0xff, ctrl, n, th; if (p > 1) return fast_bus(x, 0); if (md.tap && (TAP_ON || (v & 0x6f) == 0x60)) return 0;     // (see tap_ask() in md.c)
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

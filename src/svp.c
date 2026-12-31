// A cartridge with a processor of its own: SEGA's SVP (Virtua Racing), known by "SV" in the header at 1c8. The processor is
// an SSP1601, a signal processor that draws the 3D pictures into 128 KB of memory on the board; the 68000 copies them from
// there to the video chip. Written from the published descriptions of the chip and from what the game's own program does.
#include <string.h>
#include <stdlib.h>
#include <malloc.h>
#include "svp.h"

u8 *own_ram;                    // the 128 KB, big endian
svp_t S __attribute__((aligned(16)));
#ifdef N64
#include "jit.h"
static int jit;
#define FRESH if (jit) svpjit_fresh()
#define FORGET S.stack[S.sp >> 3].code = svpjit_go
#else
#define FRESH
#define FORGET
#endif

// ---- the memory as the 68000 sees it ----
// From 300000 on it is a picture of 256 bytes a line. At 390000 and 3a0000 the same picture is read as tiles, column after
// column in strips of 32 or 16 lines.
static u32 own_at(u32 a) {
    if (a < 0x380000) return a & 0x1ffff;
    int tall = a >> 16 == 0x39 ? 5 : a >> 16 == 0x3a ? 4 : 0; if (!tall) return ~0u;
    u32 row = a >> 2 & ((1 << tall) - 1), column = a >> (2 + tall) & 63, strip = (a & 0xffff) >> (8 + tall);
    return ((strip << tall) + row) * 256 + column * 4 + (a & 3);
}
static void svp_catch(int least);
static u32 asks __attribute__((section(".bss.apart")));      // the word a waiting loop reads; 1: more than one, or where the 68000 writes without asking
#define LEAST 600                                       // clocks worth starting the processor for
// A short loop that writes nothing may only wait for the 68000. Then the second time round nothing at all has changed, and the
// rest of the time can go by at once.
int svp_quiet(u32 from, u32 to) {
    if (to - from >= 24) return 0;
    for (u32 at = from; at < to; at++) {
        u32 op = at < 0x400 ? S.fast[at] : SVP16(md.win[0] + at * 2), g = op >> 9, d = op >> 4 & 15, s = op & 15;
        int src = g & 15, to_r = d < 4 || d == 14;
        if (g < 16 && (src == 0 ? !to_r || s == 5 : src == 4 ? !to_r : src != 3 && !(src == 1 && to_r && (s < 3 || (s & 3) == 3)))) return 0;
        if (g >= 32 && g < 48 && at + 2 < to) return 0;
        if ((g >= 16 && g < 32) || g == 0x25 || g == 0x48 || g == 0x4a || g == 0x4b || g == 0x5b || g >= 0x70) return 0;
        if (g >= 48 && src != 4 && src != 12 && src != 3 && !(src == 0 && s != 5)) return 0;
        if (src == 4 || (g >= 32 && g < 48)) at++;
    }
    return 1;
}
int svp_waits(u32 to) {
    u32 xy = S.x << 16 | S.y; int same = to == S.was_pc && S.a == S.was_a && xy == S.was_xy && S.pmc == S.was_pmc && !memcmp(S.from, S.was_from, 32);
    if (!same) S.was_pc = to, S.was_a = S.a, S.was_xy = xy, S.was_pmc = S.pmc, memcpy(S.was_from, S.from, 32);
    return same;
}
static u32 svp_peek(u32 a) { u32 o = a < 0x300000 ? ~0u : own_at(a); return o == ~0u ? 0xff : own_ram[o]; }
// Up to 30c000 the 68000 has it as plain memory (own_window() in jit.c). Behind, where the two talk to each other, the SVP catches up first.
#define TALK 0x30c000
u32 own_r8(u32 a) { if (a >= TALK) svp_catch(LEAST); return svp_peek(a); }
void own_w(u32 a, u32 v, int n) {
    if (a < 0x300000 || a >= 0x380000) return;
    if (a >= TALK) { svp_catch(LEAST); if (S.waits && (a >> 1 & 0xffff) == asks) S.waits = 0; }
    a &= 0x1ffff; if (n == 1) own_ram[a] = v; else own_ram[a & ~1] = v >> 8, own_ram[a | 1] = v;
}
// Where a copy to the video chip reads. It asks faster than this memory answers and gets the word before each time.
const u8 *own_source(u32 a) {
    if (!own_ram || a < 0x300000) return 0;
    if (a < 0x380000) { a &= 0x1ffff; if (!a) memcpy(own_ram - 2, own_ram + 0x1fffe, 2); return own_ram + a - 2; }
    static u8 *tiles; if (!tiles && !(tiles = malloc(0x10002))) return 0;
    for (u32 i = a & 0xffff; i < 0x10002; i++) tiles[i] = svp_peek((a & 0xff0000) + i - 2);
    return tiles + (a & 0xffff);
}
u32 own_port_r(u32 a) {
    if (a >> 4 != 0xa1500) return 0xff;
    svp_catch(0); u32 v = a & 8 ? 0 : (a & 6) < 4 ? S.xst : (a & 6) == 4 ? S.state : 0;
    if ((a & 0xf) == 5) S.state &= ~1, S.waits = 0;
    return a & 1 ? v & 0xff : v >> 8;
}
void own_port_w(u32 a, u32 v) {
    if (a >> 4 != 0xa1500) return;
    if (!(a & 1)) { S.high = v; return; }
    svp_catch(0); S.waits = 0; v = S.high << 8 | (v & 0xff);
    if ((a & 0xf) < 4) { S.xst = v; S.state |= 2; } else if ((a & 0xe) == 6) S.stop = (v & 0xff) == 0xa;
}

// ---- the ports of the processor to the memory outside ----
static const u8 steps[8] = { 0, 1, 2, 4, 8, 16, 32, 128 };
u32 svp_port(int n, int write, u32 v) {
    u32 *p = write ? &S.to[n] : &S.from[n];
    if (S.set) { *p = S.pmc; S.set = S.half_ = 0; return 0; }                // the access after PMC only sets the pointer
    S.half_ = 0;
    if (n != 4 && !(S.st & 0x60)) {
            if (n == 0) { if (write) { S.state = v; return 0; } v = S.state; if (v & 2) S.state &= ~2; return v; }
        if (n == 3) { if (write) { S.xst = v; S.state |= 1; return 0; } return S.xst; }
        return 0;
    }
    u32 at = *p, mode = at >> 16, w = at & 0xffff; u16 old = 0;
    s32 by = steps[mode >> 11 & 7]; if (mode & 0x8000) by = -by; if (mode & 0x4000) by = w & 1 ? 31 : 1;       // the 3D picture is in columns of tiles: on to the next column
    if ((mode & 0xfff0) == 0x0800) {                                        // ROM
        u32 b = (at & 0xfffff) << 1; if (!write && b < md.rom_size) v = SVP16(md.win[b >> 19] + (b & 0x7ffff)); at++;
    } else if ((mode & 0x3ff) == 0x18) {                                    // the memory; with bit 10, empty dots leave what is there
        u8 *m = own_ram + w * 2;
        if (!write) { v = SVP16(m); asks = w < (TALK >> 1 & 0xffff) || (asks && asks != w) ? 1 : w; }
        else {
            if (mode & 0x400) { old = SVP16(m); for (u32 k = 0xf; k & 0xffff; k <<= 4) if (!(v & k)) v |= old & k; }
            m[0] = v >> 8; m[1] = v;
        }
        at = mode << 16 | ((w + by) & 0xffff);
    } else if ((mode & 0x3ff) == 0x1c) {                                    // its program memory
        if (write) { S.fast[w & 0x3ff] = v; FRESH; } else v = S.fast[w & 0x3ff];
        at = mode << 16 | ((w + by) & 0xffff);
    } else if (!write) v = 0;
    S.pmc = *p = at; return v & 0xffff;
}
// read as the second half it gives the address turned by one dot: that is how two colors change places from line to line
static u32 pmc_r(void) { if (S.half_) { S.half_ = 0; S.set = 1; return (S.pmc << 4 & 0xfff0) | (S.pmc >> 4 & 15); } S.half_ = 1; S.set = 0; return S.pmc & 0xffff; }
static void pmc_w(u32 v) { if (S.half_) { S.pmc = (S.pmc & 0xffff) | v << 16; S.half_ = 0; S.set = 1; } else { S.pmc = (S.pmc & 0xffff0000) | v; S.half_ = 1; S.set = 0; } }

// ---- the processor ----
static u32 svp_reg_r(int n) {
    switch (n) {
    case 0: return 0xffff; case 1: return S.x; case 2: return S.y; case 3: return S.a >> 16; case 4: return S.st;
    case 5: S.sp = (S.sp - 8) & 56; return S.stack[S.sp >> 3].pc;      // (six deep; what comes of more is not known)
    case 6: return S.pc; case 7: return P_ >> 16; case 14: return pmc_r(); case 15: S.half_ = S.set = 0; return S.a & 0xffff;
    case 13: return 0;
    default: return svp_port(n - 8, 0, 0);
    }
}
static void svp_reg_w(int n, u32 v) {
    switch (n) {
    case 1: S.x = v; break; case 2: S.y = v; break; case 3: S.a = (S.a & 0xffff) | v << 16; break; case 4: S.st = v; S.ended = 1; break;
    case 5: S.stack[S.sp >> 3].pc = v; FORGET; S.sp = (S.sp + 8) & 56; break;
    case 6: S.pc = v; S.ended = 1; break; case 14: pmc_w(v); break; case 15: S.a = (S.a & 0xffff0000) | v; break;
    case 0: case 7: case 13: break;
    default: svp_port(n - 8, 1, v);
    }
}
// the word of data memory that a pointer names; j: bank, m: how the pointer goes on, or the word itself for the fourth
static u16 *svp_word(int j, int f) {
    int m = f >> 2 & 3, p = f & 3; if (p == 3) return &S.ram[j << 8 | m].v;
    u8 *r = &S.r[j << 2 | p]; u32 at = *r, loop = S.st & 7 ? (1 << (S.st & 7)) - 1 : 0xff;
    if (m == 1) *r = at + 1; else if (m == 2) *r = (at & ~loop) | ((at - 1) & loop); else if (m == 3) *r = (at & ~loop) | ((at + 1) & loop);
    return &S.ram[j << 8 | at].v;
}
// Program memory as data. Words of ROM take longer, and one that was fetched ahead is lost.
static u32 svp_code(u32 at) {
    if (at < 0x400) { S.left -= 2; return S.fast[at]; }
    S.left -= 2 * ROM_CLOCKS; return at * 2 + 1 < md.rom_size ? SVP16(md.win[0] + at * 2) : 0xffff;
}
static u32 svp_through(int j, int f) { int m = f >> 2 & 3, p = f & 3; u16 *w = &S.ram[j << 8 | (p == 3 ? m : S.r[j << 2 | p])].v; u32 v = svp_code(*w); (*w)++; if (p != 3) svp_word(j, f); return v; }
static void svp_flags(void) { S.st = (S.st & 0x5fff) | (S.a ? 0 : 0x2000) | (S.a >> 16 & 0x8000); }
static void svp_alu(int o, u32 v) {
    u32 a = S.a;
    switch (o) { case 1: a -= v; break; case 3: a -= v; S.st = (S.st & 0x5fff) | (a ? 0 : 0x2000) | (a >> 16 & 0x8000); return; case 4: a += v; break; case 5: a &= v; break; case 6: a |= v; break; case 7: a ^= v; break; }
    S.a = a; svp_flags();
}
static int svp_holds(u32 op) { int f = op >> 8 & 1; switch (op >> 4 & 15) { case 0: return 1; case 5: return (S.st >> 13 & 1) == f; case 7: return (S.st >> 15 & 1) == f; } return 0; }
static u32 svp_next(void) {
    u32 at = S.pc++;
    if (at < 0x400) { S.left--; return S.fast[at]; }
    S.left -= ROM_CLOCKS; return SVP16(md.win[0] + at * 2);
}
static void svp_polls(void);
void svp_step(void) {
    u32 op = svp_next(), d = op >> 4 & 15, s = op & 15, j = op >> 8 & 1, o = op >> 13, v;
    if (o == 0) switch (op >> 9) {
        case 0: if (d == 3 && s == 7) S.a = P_; else { v = svp_reg_r(s); if (op) svp_reg_w(d, v); } return;
        case 1: svp_reg_w(d, *svp_word(j, s)); return;
        case 2: v = svp_reg_r(d); *svp_word(j, s) = v; return;
        case 3: S.a = (S.a & 0xffff) | S.ram[op & 0x1ff].v << 16; return;
        case 4: v = svp_next(); svp_reg_w(d, v); return;
        case 5: svp_reg_w(d, svp_through(j, s)); return;
        case 6: v = svp_next(); *svp_word(j, s) = v; return;
        case 7: S.ram[op & 0x1ff].v = S.a >> 16; return;
        case 9: svp_reg_w(d, (s & 3) != 3 ? S.r[j << 2 | (s & 3)] : 0); return;
        case 10: v = svp_reg_r(d); if ((s & 3) != 3) S.r[j << 2 | (s & 3)] = v; return;
        case 12: case 13: case 14: case 15: if ((op >> 8 & 3) != 3) S.r[op >> 8 & 7] = op; return;
        default: return;
    }
    if (o == 2) {
        if ((op & 0xfe00) == 0x4a00) { u32 at = S.pc; svp_reg_w(d, svp_code(S.a >> 16)); if (d == 6 && S.pc < at && S.pc + 24 >= at) svp_polls(); return; }
        v = svp_next(); if (!svp_holds(op)) return;
        if (v < S.pc || (v < 0x400 && S.pc >= 0x400)) S.ended = 1;           // the time is only looked at here, as in svpjit.c
        if ((op & 0xfe00) == 0x4800) svp_reg_w(5, S.pc);
        if (v < S.pc && svp_quiet(v, S.pc) && svp_waits(v) && S.left > 0) S.left = 0;
        S.pc = v; return;
    }
    switch (op >> 9) {
    case 0x48:                                                              // on the accumulator, or on one flag
        if (op & 0x400) return;
        if (!svp_holds(op)) return;
        switch (op & 7) {
        case 0: S.a = S.a >> 1 | S.a << 31; break; case 1: S.a = S.a << 1 | S.a >> 31; break;
        case 2: S.a = (s32)S.a >> 1; break; case 3: S.a <<= 1; break; case 4: S.a += 0x10000; break; case 5: S.a -= 0x10000; break;
        case 6: S.a = -S.a; break; case 7: if ((s32)S.a < 0) S.a = -S.a; break;
        }
        svp_flags(); return;
    case 0x4a: { static const u16 bit[4] = { 0x1000, 0x80, 0x100, 0 }; u32 b = bit[op >> 1 & 3]; if (op & 1) S.st |= b; else S.st &= ~b; return; }
    case 0x1b: S.a -= P_; goto both;
    case 0x4b: S.a += P_; goto both;
    case 0x5b: S.a = 0;
    both: svp_flags(); S.x = *svp_word(1, d); S.y = *svp_word(0, s); return;
    }
    switch (op >> 9 & 15) {
    case 0: v = s == 3 ? S.a : s == 7 ? P_ : svp_reg_r(s) << 16; break;
    case 1: v = *svp_word(j, s) << 16; break;
    case 3: v = S.ram[op & 0x1ff].v << 16; break;
    case 4: v = svp_next() << 16; break;
    case 5: v = svp_through(j, s) << 16; break;
    case 9: v = (s & 3) == 3 ? 0 : S.r[j << 2 | (s & 3)] << 16; break;
    case 12: v = (op & 0xff) << 16; break;
    default: return;
    }
    svp_alu(o, v);
}
// The same for a loop that ends in a jump through a table. It may have branches, so it is run once more here: the time goes by
// only if this wrote nothing and everything is as before.
static void svp_polls(void) {
    static int busy __attribute__((section(".bss.apart"))); u32 to = S.pc; if (busy || !svp_waits(to)) return;
    busy = 1; asks = 0; int n = 0; do { u32 op = S.pc < 0x400 ? S.fast[S.pc] : SVP16(md.win[0] + S.pc * 2); if ((op & 0xfef0) != 0x4a60 && !svp_quiet(S.pc, S.pc + 1)) break; svp_step(); } while (S.pc != to && ++n < 24);
    busy = 0; if (S.pc == to && n < 24 && svp_waits(to) && S.left > 0) S.left = 0, S.waits = asks != 1;
}
// 23 MHz: three clocks for every seven of the console's
static void svp_run(u32 t, int least) {
    s32 n = (s32)(t - S.t) * 3 / 7; if (n <= 0 || n < least) return;
    S.t += n * 7 / 3; if (S.stop | S.waits) return;
    S.left += n;
#ifdef N64
    if (jit) { if (S.left > 0) svpjit_run(); return; }
#endif
    while (S.left > 0) { do svp_step(); while (!S.ended); S.ended = 0; }
}
static void svp_catch(int least) { svp_run(now_mclk(), least); }
void own_frame(void) { svp_run(LINES * MCLK_LINE, 0); S.t -= LINES * MCLK_LINE; }
void own_reset(void) { memset(own_ram, 0, 0x20000); u16 *f = S.fast; memset(&S, 0, sizeof S); S.fast = f; S.pc = md.rom[0x1ce] << 8 | md.rom[0x1cf];
#ifdef N64
    if (jit) svpjit_fresh();
#endif
}
// Its memory, asked for before the translator of the 68000's code takes what is left
void own_memory(const u8 *rom) {
    if (own_ram || rom[0x1c8] != 'S' || rom[0x1c9] != 'V' || !(own_ram = memalign(0x4000, 0x24000 + 0x800))) return;
    own_ram += 0x4000;                                  // (a word in front of it is needed, and it lies on a large page)
    memset(own_ram, 0, 0x20800);
    S.fast = (u16 *)(own_ram + 0x20000);
#ifdef N64
    jit_open = own_ram; jit = svpjit_init();
#endif
}
int own_init(void) {
    if (md.rom[0x1c8] == 'S' && md.rom[0x1c9] == 'V') own_memory(md.rom); else if (own_ram) free(own_ram - 0x4000), own_ram = 0;
#ifdef N64
    if (own_ram && jit) jit = svpjit_init();      // again: now it is known where the ROM lies
#endif
    return own_ram != 0;
}

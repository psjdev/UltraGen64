// Translates the SVP's program into VR4300 code, a stretch at a time, to the same result and the same clocks as svp.c. A stretch
// ends where the program may go elsewhere; there the time is looked at. Rare instructions go to svp_step().
// Most of the program runs in 1 KW of memory that gets other code about once a picture. What was translated stays, and is
// found again by a sum over that memory (its "image").
#include <string.h>
#include <malloc.h>
#include <libdragon.h>
#include "svp.h"
#include "jit.h"

enum { T0 = 8, T1, T2, T3, T4, T5, T6, BASE = 15, UP = 7, A = 16, R0 = 17, LEFT = 23, X = 24, Y = 25, FL = 30, A1 = 5, SP_ = 29, RA_ = 31 };
static u32 *cp, *base, *end;
#include "mips.h"
#define OFF(f) ((int)__builtin_offsetof(svp_t, f))
#define CODE_BYTES (120 * 1024)         // branches reach all of it
#define MAXB 6000
#define LONGEST 400
static const u8 rmap[8] = { R0, R0 + 1, R0 + 2, 0, R0 + 3, R0 + 4, R0 + 5, 0 };       // the pointers, times four
typedef struct { u32 key; u32 *code; int next; } sblock_t;
static sblock_t *blk; static int nblk; static s16 heads[1024];
static struct { u32 key; u32 *code; } *seen;                                        // the jumps go through this
static u64 images[31][2]; static int nimages, image;
static u32 *(*enter)(u32 *code); static u32 *port_out, *port_in, *port_in3, *set_st, *leave, *leave_step, *link_stub, *body; u32 *svpjit_go;
#define go svpjit_go            // to the place in A0

// ---- what is known while a stretch is written ----
static struct state { int fa, half, base_ok, up_ok, clocks, low0, zero, twice, known[8], put, shift, by; } k;
#define fa k.fa                 // the flags are those of A
#define half k.half             // PMC has its address (1), its mode too (2)
#define base_ok k.base_ok
#define up_ok k.up_ok           // the low half of UP is 0
#define clocks k.clocks
#define low0 k.low0             // the low half of A is 0
#define zero_a k.zero           // A is 0, but not yet in its register
#define twice k.twice           // the register has only half of A: sums of products are doubled at the end
// put: this word of data memory (its offset in S; 0: none) is known to be 1 << shift; by: X is 1 << by (0: not known)
#define known k.known           // a pointer's value, times four, that is not yet in its register; or -1
static int at_pc; static u32 mode;
static struct later { struct state at; u32 *b, to, back; int calls; } later[128]; static int nlater;       // the taken sides of branches come behind the stretch
static u32 svp_fetch(u32 at) { return at < 0x400 ? S.fast[at] : SVP16(md.win[0] + at * 2); }
static int svp_cost(u32 at) { return at < 0x400 ? 1 : ROM_CLOCKS; }
static void need_base(void) { if (!base_ok) { lui(BASE, ((u32)&S + 0x8000) >> 16); addiu(BASE, BASE, (u32)&S); base_ok = 1; } }
static void a_there(void);
static void flags_out(void) { a_there(); if (fa) move(FL, A); fa = 0; }
static void svp_call(void *f) { need_base(); IT(SH_, X, BASE, OFF(x)); jal(f); IT(SH_, Y, BASE, OFF(y)); base_ok = up_ok = 0; need_base(); IT(LH, X, BASE, OFF(x)); IT(LH, Y, BASE, OFF(y)); }

// Are the flags looked at before they are made again?
static int flags_live(u32 at, int depth) {
    for (int k = 0; k < 12; k++) {
        if (at < 0x400 && at_pc >= 0x400) return 1;
        u32 op = svp_fetch(at), g = op >> 9;
        if (g >= 32 && g < 48) {
            if ((op & 0xfe00) == 0x4a00) return 1;
            if ((op >> 4 & 15) || !depth) return 1;
            at = svp_fetch(at + 1); depth--; continue;
        }
        if (g < 16) { int s = op & 15, d = op >> 4 & 15; if ((g == 0 && (s == 4 || d == 4 || d == 6)) || ((g & 15) == 1 && (d == 4 || d == 6)) || ((g & 15) == 2 && d == 4) || ((g & 15) == 4 && (d == 4 || d == 6)) || ((g & 15) == 5 && (d == 4 || d == 6)) || ((g & 15) == 10 && d == 4)) return 1; at += (g & 15) == 4 || (g & 15) == 6 ? 2 : 1; continue; }
        if (g == 0x48 && op & 0xf0) return 1;
        if (g == 0x4a) return 1;
        return g != 0x48 && g != 0x1b && g != 0x4b && g != 0x5b && !(g & 15) && (op & 15) == 4;
    }
    return 1;
}
static void a_there(void) { if (zero_a) move(A, ZR); if (twice) addu(A, A, A); zero_a = twice = 0; }
static void a_changes(u32 next) { a_there(); if (fa) { if (flags_live(next, 1)) move(FL, A); fa = 0; } }

static void svp_sext(int d, int s) { sll(d, s, 16); sra(d, d, 16); }
// where a pointer points; the pointer goes on
static int svp_place(int j, int f, int t, int *off) {
    int m = f >> 2 & 3, p = f & 3; need_base(); *off = j << 10 | 2; if (p == 3) { *off += m * 4; return BASE; }
    if (known[j << 2 | p] >= 0) { *off += known[j << 2 | p]; return BASE; }
    addu(t, BASE, rmap[j << 2 | p]); return t;
}
static void svp_put(int r, int off) { if (r == BASE ? off == k.put : off >> 10 == k.put >> 10) k.put = 0; }     // a word is written there; by a pointer: somewhere in that bank
static void svp_x(int r, int off) { k.by = r == BASE && off == k.put ? k.shift : 0; }        // X comes from there
static void go_on(int j, int f) {
    int m = f >> 2 & 3, p = f & 3; if (p == 3 || !m) return;
    int r = rmap[j << 2 | p], loop = m == 1 || !(mode & 7) ? 0xff : (1 << (mode & 7)) - 1;
    int *kn = &known[j << 2 | p]; if (*kn >= 0) { *kn = (*kn & ~(loop * 4) & 0x3fc) | ((*kn + (m == 2 ? -4 : 4)) & loop * 4); return; }
    if (loop == 0xff) { addiu(r, r, m == 2 ? -4 : 4); andi(r, r, 0x3fc); }
    else { addiu(T6, r, m == 2 ? -4 : 4); xor_(T6, T6, r); andi(T6, T6, loop * 4); xor_(r, r, T6); }
}
// a word of data memory to the upper half of a register that is 0 below
static void svp_upper(int r, int off) { if (!up_ok) move(UP, ZR); up_ok = 1; IT(LWL, UP, r, off); }
static void svp_half(int t) { if (k.by) { sll(t, Y, k.by); return; } w(X << 21 | Y << 16 | 0x18); RT(0x12, t, 0, 0); }       // of the product
static void svp_product(int t) { svp_half(t); addu(t, t, t); }
static void svp_pops(int t) { need_base(); IT(LW, T5, BASE, OFF(sp)); addiu(T5, T5, -8); andi(T5, T5, 56); IT(SW, T5, BASE, OFF(sp)); addu(T5, T5, BASE); IT(LHU, t, T5, OFF(stack) + 6); }
// the word in T0; code: where a return to it goes on
static void svp_pushes(u32 *code) {
    need_base(); IT(LW, T5, BASE, OFF(sp)); andi(T0, T0, 0xffff); lui(T4, (u32)code >> 16); ori(T4, T4, (u32)code); addu(T6, T5, BASE); IT(SW, T4, T6, OFF(stack)); IT(SW, T0, T6, OFF(stack) + 4);
    addiu(T5, T5, 8); andi(T5, T5, 56); IT(SW, T5, BASE, OFF(sp));
}
static s16 step_of[32];      // by bits 11 to 15 of the mode
static u32 port_r(u32 *p) { return svp_port(p - S.from, 0, 0); }
static void port_w(u32 *p, u32 v) { svp_port(p - S.to, 1, v); }
static void port_fill(u32 v, int n) {
    u32 to = S.to[4], a = to & 0xffff; if ((to >> 16 & 0x47ff) != 0x4018 || a + n * 16 + 32 > 0xffff) { while (n--) svp_port(4, 1, v); return; }
    u16 *p = (u16 *)own_ram + a; if (a & 1 && n) *p = v, p += 31, n--;
    for (; n >= 2; n -= 2, p += 32) *(u32 *)p = v << 16 | v;
    if (n) *p++ = v;
    S.pmc = S.to[4] = (to & 0xffff0000) | (p - (u16 *)own_ram);
}
typedef struct { u64 v; } __attribute__((packed, aligned(2), may_alias)) four;
// n words of program memory go to port 4, one after the other: that is how its own memory is filled. Returns the clocks.
static int port_copy(u16 *from_, int n) {
    int c = 0; u32 at = *from_, to = S.to[4]; *from_ = at + n;
    if (at >= 0x400 && at + n <= 0x10000 && to >> 16 == 0x81c && (to & 0x3ff) + n <= 0x400) {
        const u16 *p = (const u16 *)(md.win[0] + at * 2); u16 *q = S.fast + (to & 0x3ff); u64 other = 0; int i = 0;
        for (; i + 4 <= n; i += 4) { u64 v = ((four *)(p + i))->v, w = ((four *)(q + i))->v; other |= w ^ v; ((four *)(q + i))->v = v; }
        for (; i < n; i++) { u16 v = p[i]; other |= q[i] ^ v; q[i] = v; }
        if (other) svpjit_fresh();
        S.pmc = S.to[4] = (to & 0xffff0000) | ((to + n) & 0xffff); return n * 2 * ROM_CLOCKS;
    }
    for (; n; n--, at = (at + 1) & 0xffff) { u32 v; if (at < 0x400) v = S.fast[at], c += 2; else v = SVP16(md.win[0] + at * 2), c += 2 * ROM_CLOCKS; svp_port(4, 1, v); }
    return c;
}
static void set_pointer(int off) { need_base(); IT(LW, T5, BASE, OFF(pmc)); IT(SW, T5, BASE, off); half = 0; }
// The register s, in the low 16 bits of the register that is returned (t or its own)
static int svp_from_reg(int s, int t) {
    switch (s) {
    case 0: ori(t, ZR, 0xffff); return t;
    case 1: case 2: return X + s - 1;
    case 3: if (zero_a) return ZR; a_there(); srl(t, A, 16); return t;
    case 4: { a_there(); int f = fa ? A : FL; need_base(); IT(LHU, t, BASE, OFF(st)); andi(t, t, 0x5fff); sltiu(T5, f, 1); sll(T5, T5, 13); or_(t, t, T5); srl(T5, f, 31); sll(T5, T5, 15); or_(t, t, T5); return t; }
    case 5: svp_pops(t); return t;
    case 6: ori(t, ZR, at_pc); return t;
    case 7: svp_product(t); srl(t, t, 16); return t;
    case 14: need_base();
        if (half == 1) { IT(LHU, T5, BASE, OFF(pmc) + 2); sll(T6, T5, 4); srl(T5, T5, 4); andi(T5, T5, 15); or_(t, T6, T5); half = 2; }
        else { IT(LHU, t, BASE, OFF(pmc) + 2); half = 1; }
        return t;
    case 15: half = 0; if (low0) return ZR; a_there(); return A;
    case 13: return ZR;
    }
    int n = s - 8;
    if (half == 2) { set_pointer(OFF(from) + n * 4); return ZR; }
    half = 0; need_base();
    if (n != 4 && !(mode & 0x60)) {
        if (n == 0) { IT(LHU, t, BASE, OFF(state)); ori(T5, t, 2); xori(T5, T5, 2); IT(SH_, T5, BASE, OFF(state)); return t; }
        if (n == 3) { IT(LHU, t, BASE, OFF(xst)); return t; }
        return ZR;
    }
    jal(port_in); addiu(A0, BASE, OFF(from) + n * 4); return V0;
}
// what is in the low 16 bits of t goes to register d; to PC: returns 1, with it in A0
static int svp_into_reg(int d, int t, u32 next) {
    switch (d) {
    case 0: case 7: case 13: return 0;
    case 1: k.by = 0; case 2: svp_sext(X + d - 1, t); return 0;
    case 3: { int l = low0; a_changes(next); if (l) sll(A, t, 16); else { sll(T6, t, 16); andi(A, A, 0xffff); or_(A, A, T6); } return 0; }
    case 4: move(A1, t); fa = 0; return 2;
    case 5: move(T0, t); svp_pushes(go); return 0;
    case 6: andi(A0, t, 0xffff); return 1;
    case 14: need_base(); IT(SH_, t, BASE, OFF(pmc) + (half == 1 ? 0 : 2)); half = half == 1 ? 2 : 1; return 0;
    case 15: if (t == A) return 0; a_changes(next); low0 = t == ZR; srl(A, A, 16); sll(A, A, 16); andi(T6, t, 0xffff); or_(A, A, T6); return 0;
    }
    int n = d - 8;
    if (half == 2) { set_pointer(OFF(to) + n * 4); return 0; }
    half = 0; need_base();
    if (n != 4 && !(mode & 0x60)) {
        if (n == 0) IT(SH_, t, BASE, OFF(state));
        if (n == 3) { IT(SH_, t, BASE, OFF(xst)); IT(LHU, T5, BASE, OFF(state)); ori(T5, T5, 1); IT(SH_, T5, BASE, OFF(state)); }
        return 0;
    }
    andi(A1, t, 0xffff); jal(port_out); addiu(A0, BASE, OFF(to) + n * 4); return 0;
}
// a word of program memory, its address in t, to t
static void svp_program(int t) {
    sltiu(T5, t, 0x400); u32 *b = cp; w(BNE(T5, ZR)); addu(T6, t, t);
    li(T5, (u32)md.win[0]); addu(T6, T6, T5); IT(LHU, t, T6, 0); u32 *b2 = cp; w(BEQ(ZR, ZR)); addiu(LEFT, LEFT, -2 * ROM_CLOCKS);
    patch(b, cp); li(T5, (u32)S.fast); addu(T6, T6, T5); IT(LHU, t, T6, 0); addiu(LEFT, LEFT, -2); patch(b2, cp);
}
static int svp_through(int j, int f, int t) {
    int o, r = svp_place(j, f, T4, &o); svp_put(r, o); IT(LHU, t, r, o); addiu(T5, t, 1); IT(SH_, T5, r, o); go_on(j, f); svp_program(t); return t;
}
// everything to where the next stretch, or svp.c, expects it
static void svp_settle(void) {
    a_there(); need_base(); for (int i = 0; i < 8; i++) if (known[i] >= 0) addiu(rmap[i], ZR, known[i]);
    if (half) { addiu(T5, ZR, half == 1); IT(SB, T5, BASE, ((int)__builtin_offsetof(svp_t, half_))); addiu(T5, ZR, half == 2); IT(SB, T5, BASE, OFF(set)); }
    if (clocks) addiu(LEFT, LEFT, -clocks);
}
// On to a known place. Forward the time isn't looked at.
#define crosses(from_, to) ((to) < 0x400 && (from_) >= 0x400)          // other code may be there by now
static void svp_onward(u32 to, u32 back) {
    if (to >= back) { if (half) { jmp(leave_step); ori(A0, ZR, to); } else if (crosses(back, to)) { jmp(go); ori(A0, ZR, to); } else { jal(link_stub); ori(A0, ZR, to); } return; }
    if (half || crosses(back, to)) { jmp(half ? leave : go); ori(A0, ZR, to); return; }
    w(BGTZ(LEFT) | 3); ori(A0, ZR, to); jmp(leave); nop(); jal(link_stub); nop();
}
static void svp_jump(u32 to, u32 back, int calls) {
    if (fa) { if (flags_live(to, 1)) flags_out(); fa = 0; }
    svp_settle(); u32 *pad = 0; if (calls) { ori(T0, ZR, back); svp_pushes(0); pad = cp - 8; }        // (its code is filled in below)
    if (to < back && svp_quiet(to, back)) {
        IT(SW, A, BASE, OFF(a)); addiu(A0, ZR, to); IT(SH_, X, BASE, OFF(x)); jal(svp_waits); IT(SH_, Y, BASE, OFF(y)); base_ok = 0; need_base(); IT(LH, X, BASE, OFF(x)); IT(LH, Y, BASE, OFF(y)); w(BEQ(V0, ZR) | 4); nop();
        w(BLEZ(LEFT) | 2); nop(); addu(LEFT, ZR, ZR);
    }
    svp_onward(to, back);
    if (calls) { u32 a = (u32)cp; pad[0] |= a >> 16; pad[1] |= a & 0xffff; w(BGTZ(LEFT) | 3); ori(A0, ZR, back); jmp(leave); nop(); jal(link_stub); nop(); }
}
static void op_mod(int o, int n) {
    switch (o) {
    case 0: srl(T5, A, 1); sll(T6, A, 31); or_(A, T5, T6); break; case 1: sll(T5, A, 1); srl(T6, A, 31); or_(A, T5, T6); break;
    case 2: sra(A, A, n); break; case 3: sll(A, A, n); break;
    case 4: lui(T5, 1); addu(A, A, T5); break; case 5: lui(T5, 1); subu(A, A, T5); break;
    case 6: subu(A, ZR, A); break; case 7: sra(T5, A, 31); xor_(A, A, T5); subu(A, A, T5); break;
    }
}
static u32 *svp_find(u32 pc);
// The places in reach that branches go to: a stretch ends there, so that no code is there twice (the instruction cache is small)
static u32 joins[LONGEST / 32 + 2], join0;
static void find_joins(u32 pc) {
    memset(joins, 0, sizeof joins); join0 = pc;
    for (u32 at = pc; at < pc + LONGEST; ) {
        if (at == 0x400 && pc < 0x400) break;
        u32 op = svp_fetch(at), g = op >> 9; if ((g & 15) == 4 || g == 6 || g == 38) { at += 2; if (g != 36 && g != 38) continue; } else { at++; continue; }
        u32 to = svp_fetch(at - 1) - pc; if (to && to < LONGEST) joins[to >> 5] |= 1u << (to & 31);
    }
}
static u32 *svp_translate(u32 pc) {
    u32 *code = cp; find_joins(pc); u32 start = pc; memset(&k, 0, sizeof k); memset(known, -1, sizeof known); base_ok = 1; mode = S.st & 0x67; nlater = 0;
    for (int count = 0; ; count++) {
        u32 jo = pc - join0; if (pc != start && ((jo < LONGEST && joins[jo >> 5] >> (jo & 31) & 1) || (!half && svp_find(pc)))) { at_pc = pc; svp_jump(pc, pc, 0); break; }
        u32 op = svp_fetch(pc), d = op >> 4 & 15, s = op & 15, j = op >> 8 & 1, o = op >> 13, g = op >> 9 & 15, v; int t = T0, off, r, dyn = 0;
        int rare = op >> 9 == 0x4a || (op & 0xfef0) == 0x4a60 || ((o & 1 || o > 4) && g == 0 && s == 5) || (o == 4 && op >> 9 != 0x4b && op >> 9 != 0x48 && g == 0 && s == 5) || (o == 0 && g == 0 && d == 4 && s == 5) || (o == 2 && (op & 0xfe00) == 0x4a00 && d == 4);
        if (rare || count > LONGEST || nlater == 128) { flags_out(); svp_settle(); jmp(rare ? leave_step : leave); ori(A0, ZR, pc); break; }
        clocks += svp_cost(pc); pc++; at_pc = pc;
        if (o == 0) {
            switch (g) {
            case 0: if (!op) break;
                if (d == 0 && s == 14) { half = half == 1 ? 2 : 1; break; } if (d == 0 && s == 15) { half = 0; break; } if (d == 0 && s < 5) break;
                if (s == 0 && half == 2 && d >= 8 && d < 13) { svp_into_reg(d, ZR, pc); break; }
                if (d == 6 && s == 5 && !half) {                            // return
                    flags_out(); svp_settle(); IT(LW, T5, BASE, OFF(sp)); addiu(T5, T5, -8); andi(T5, T5, 56); IT(SW, T5, BASE, OFF(sp)); addu(T5, T5, BASE);
                    IT(LW, T6, T5, OFF(stack)); IT(LW, A0, T5, OFF(stack) + 4); RT(8, 0, T6, 0); nop(); dyn = 3; break;
                }
                if (d == 3 && s == 7) { a_changes(pc); low0 = 0; svp_product(A); break; }
                r = svp_from_reg(s, t); dyn = svp_into_reg(d, r, pc); break;
            case 1: 
                if (d == 12 && half == 0 && (s & 3) == 3) {                 // drawing: up to 60 of the same in a row
                    int n = 1; while (svp_fetch(pc) == op) n++, clocks += svp_cost(pc), pc++;
                    at_pc = pc; if (n > 1) { need_base(); IT(LHU, A0, BASE, j << 10 | (s >> 2) * 4 | 2); addiu(A1, ZR, n); svp_call(port_fill); break; }
                }
                if (d == 3) a_changes(pc);
                r = svp_place(j, s, T4, &off); if (d == 1) svp_x(r, off); IT(d == 1 || d == 2 ? LH : d == 3 ? LWL : LHU, d == 1 || d == 2 ? X + d - 1 : d == 3 ? A : t, r, off); go_on(j, s);
                if (d > 3 || !d) dyn = svp_into_reg(d, t, pc);
                break;
            case 2: if (d >= 8 && d < 12 && !half && mode & 0x60 && ((svp_fetch(pc) ^ op) & 0xfef0) == 0 && ((svp_fetch(pc + 1) ^ op) & 0xfef0) == 0) {     // points of the 3D models
                    need_base(); jal(port_in3); addiu(A0, BASE, OFF(from) + (d - 8) * 4);
                    for (int i = 0; ; i++) { r = svp_place(op >> 8 & 1, op & 15, T4, &off); svp_put(r, off); IT(SH_, i ? i == 1 ? 3 : 6 : V0, r, off); go_on(op >> 8 & 1, op & 15); if (i == 2) break; op = svp_fetch(pc); clocks += svp_cost(pc); pc++; }
                    at_pc = pc; break;
                }
                if (d == 3 && !zero_a) { a_there(); r = svp_place(j, s, T4, &off); svp_put(r, off); IT(SWL, A, r, off); go_on(j, s); break; }
                v = svp_from_reg(d, t); r = svp_place(j, s, T4, &off); svp_put(r, off); IT(SH_, v, r, off); go_on(j, s); break;
            case 3: need_base(); a_changes(pc); IT(LWL, A, BASE, (op & 0x1ff) * 4 + 2); break;
            case 4: v = svp_fetch(pc); clocks += svp_cost(pc); pc++; if (d == 0) break; if (d == 3) { int l = low0; a_changes(pc); if (l) lui(A, v); else { andi(A, A, 0xffff); if (v) { lui(T6, v); or_(A, A, T6); } } break; } ori(t, ZR, v); dyn = svp_into_reg(d, t, pc); break;
            case 5:
                if (d == 12 && half == 0 && (s & 3) == 3) {
                    int n = 1; while (svp_fetch(pc) == op) n++, clocks += svp_cost(pc), pc++;
                    at_pc = pc; if (n > 1) { need_base(); addiu(A0, BASE, j << 10 | (s >> 2) * 4 | 2); addiu(A1, ZR, n); svp_call(port_copy); subu(LEFT, LEFT, V0); break; }
                }
                r = svp_through(j, s, t); dyn = svp_into_reg(d, r, pc); break;
            case 6: v = svp_fetch(pc); clocks += svp_cost(pc); pc++; if (v) ori(t, ZR, v); r = svp_place(j, s, T4, &off); svp_put(r, off); if (r == BASE && v && !(v & (v - 1)) && v < 0x8000) k.put = off, k.shift = __builtin_ctz(v); IT(SH_, v ? t : ZR, r, off); go_on(j, s); break;
            case 7: need_base(); svp_put(BASE, (op & 0x1ff) * 4 + 2); if (zero_a) IT(SH_, ZR, BASE, (op & 0x1ff) * 4 + 2); else { a_there(); IT(SWL, A, BASE, (op & 0x1ff) * 4 + 2); } break;
            case 9: if ((s & 3) == 3) r = ZR; else if (known[j << 2 | (s & 3)] >= 0) { addiu(t, ZR, known[j << 2 | (s & 3)] / 4); r = t; } else { srl(t, rmap[j << 2 | (s & 3)], 2); r = t; } dyn = svp_into_reg(d, r, pc); break;
            case 10: r = svp_from_reg(d, t); if ((s & 3) != 3) { known[j << 2 | (s & 3)] = -1; andi(T6, r, 0xff); sll(rmap[j << 2 | (s & 3)], T6, 2); } break;
            case 12: case 13: case 14: case 15: if ((op >> 8 & 3) != 3) known[op >> 8 & 7] = (op & 0xff) * 4; break;
            }
            if (!dyn) continue;
            if (dyn == 3) break;
            if (dyn == 1) flags_out(); svp_settle(); if (dyn == 2) { jmp(set_st); ori(A0, ZR, pc); } else { jmp(half ? leave : go); nop(); }
            break;
        }
        if (o == 2) {
            if ((op & 0xfe00) == 0x4a00) { a_there(); srl(t, A, 16); svp_program(t); if (svp_into_reg(d, t, pc)) { flags_out(); svp_settle(); jmp(half ? leave : go); nop(); break; } continue; }
            u32 to = svp_fetch(pc); clocks += svp_cost(pc); pc++; at_pc = pc; int f = j, calls = (op & 0xfe00) == 0x4800;
            if (d != 0 && d != 5 && d != 7) continue;              // never
            if (d) {
                if (fa) a_there(); int fr = fa ? A : FL; later[nlater++] = (struct later){ k, cp, to, pc, calls }; w(d == 5 ? f ? BEQ(fr, ZR) : BNE(fr, ZR) : f ? BLTZ(fr) : BGEZ(fr)); nop(); continue;
            }
            svp_jump(to, pc, calls); break;
        }
        if (o != 4 || g == 11) { if (op >> 9 == 0x1b || op >> 9 == 0x4b || op >> 9 == 0x5b) {
            int z = o == 5; if (z) zero_a = low0 = 1, twice = 0; else { z = zero_a && o == 4; low0 = 0; if (z) { zero_a = 0; twice = 1; svp_half(A); } else if (twice) svp_half(t); else { a_there(); svp_product(t); } }
            r = svp_place(1, d, T4, &off); svp_x(r, off); IT(LH, X, r, off); go_on(1, d); r = svp_place(0, s, T4, &off); IT(LH, Y, r, off); go_on(0, s);
            if (!z) { if (o == 4) addu(A, A, t); else subu(A, A, t); }      // here, because a multiplication right behind LH waits
            fa = 1;
            continue; } }
        if (op >> 9 == 0x48) {
            int n = 1, more = twice && !d && (op & 7) == 3; o = op & 7; if (more) twice = 0;
            a_there(); if (o == 2 || o == 0 || o == 1) low0 = 0;
            if (!d) { fa = 0; if (o == 2 || o == 3) while (n < 16 && svp_fetch(pc) == op) n++, clocks += svp_cost(pc), pc++; op_mod(o, n + more); fa = 1; at_pc = pc; continue; }
            if (d != 5 && d != 7) continue;
            flags_out(); u32 *b = cp; w(d == 5 ? j ? BNE(FL, ZR) : BEQ(FL, ZR) : j ? BGEZ(FL) : BLTZ(FL)); nop(); op_mod(o, 1); move(FL, A); patch(b, cp); continue;
        }
        // the accumulator with something
        int zero = 0; a_there();
        switch (g) {
        case 0: if (s == 3) r = A; else if (s == 7) { svp_product(t); r = t; } else { r = svp_from_reg(s, t); sll(t, r, 16); r = t; } break;
        case 1: r = svp_place(j, s, T4, &off); svp_upper(r, off); go_on(j, s); r = UP; break;
        case 3: need_base(); svp_upper(BASE, (op & 0x1ff) * 4 + 2); r = UP; break;
        case 4: v = svp_fetch(pc); clocks += svp_cost(pc); pc++; at_pc = pc; if (v) lui(t, v); else zero = 1; r = v ? t : ZR; break;
        case 5: svp_through(j, s, t); sll(t, t, 16); r = t; break;
        case 9: if ((s & 3) == 3) r = ZR; else if ((v = known[j << 2 | (s & 3)]) < 1024) { lui(t, v / 4); r = t; } else { sll(t, rmap[j << 2 | (s & 3)], 14); r = t; } break;
        case 12: if (op & 0xff) lui(t, op & 0xff); else zero = 1; r = op & 0xff ? t : ZR; break;
        default: continue;
        }
        if (o == 3) { if (zero) fa = 1; else { fa = 0; subu(FL, A, r); } continue; }
        fa = 0; if (o == 5 && r != A && !(g == 0 && s == 7)) low0 = 1; else if (g == 0 && s == 7) low0 = 0;
        switch (o) { case 1: subu(A, A, r); break; case 4: addu(A, A, r); break; case 5: and_(A, A, r); break; case 6: or_(A, A, r); break; case 7: xor_(A, A, r); break; }
        fa = 1;
    }
    for (int i = 0; i < nlater; i++) { k = later[i].at; patch(later[i].b, cp); svp_jump(later[i].to, later[i].back, later[i].calls); }
    return code;
}

// ---- around it ----
static void svp_written(u32 *from_) { data_cache_hit_writeback(from_, (cp - from_) * 4); inst_cache_hit_invalidate(from_, (cp - from_) * 4); }
static void svp_empty(void) { nblk = 0; memset(heads, -1, sizeof heads); memset(seen, 0, 1024 * 8); nimages = 0; image = 0; svpjit_fresh(); cp = body; }
static u32 key_of(u32 pc) { return pc | (S.st & 7) << 16 | (S.st & 0x60) << 14 | (u32)(pc < 0x400 ? image + 1 : 0) << 27; }
#undef fa
#undef half
#undef base_ok
#undef up_ok
#undef clocks
#undef low0
#undef zero_a
#undef known
#undef twice
void svpjit_fresh(void);
static u32 svp_slot(u32 pc) { return (pc < 0x400 ? pc ^ image << 5 : pc) & 1023; }
static u32 *svp_find(u32 pc) {
    u32 key = key_of(pc), h = svp_slot(pc);
    for (int i = heads[h]; i >= 0; i = blk[i].next) if (blk[i].key == key) return blk[i].code;
    return 0;
}
static u32 *svp_make(u32 pc) {
    u32 *c = svp_translate(pc); svp_written(c);
    u32 h = svp_slot(pc); blk[nblk] = (sblock_t){ key_of(pc), c, heads[h] }; heads[h] = nblk++;
    return c;
}
static int svp_full(void) { return nblk >= MAXB || end - cp < 6000; }
// a jump to a known place is taken for the first time; ra: behind the call in svp_onward()
static u32 *svp_linked(u32 pc, u32 *ra) {
    u32 *c = svp_find(pc); if (!c) { if (svp_full()) return 0; c = svp_make(pc); }
    u32 *b = ra - 6; if (ra[-1]) { b = ra - 2; *b = 2u << 26 | ((u32)c >> 2 & 0x3ffffff); } else patch(b, c); data_cache_hit_writeback(b, 4); inst_cache_hit_invalidate(b, 4); return c;
}
void svpjit_fresh(void) { S.fresh = 1; S.key = ~0u; for (int i = 0; i < 8; i++) S.stack[i].code = go; }
static void which_image(void) {
    u64 a = 0, b = 0; for (int i = 0; i < 256; i++) { u64 v = ((u64 *)S.fast)[i]; a = (a << 5 | a >> 59) + v; b = (b << 23 | b >> 41) ^ (v + a); }
    S.fresh = 0; for (image = 0; image < nimages; image++) if (images[image][0] == a && images[image][1] == b) goto out;
    if (nimages == 30) { svp_empty(); S.fresh = 0; image = 0; }
    images[nimages][0] = a; images[nimages++][1] = b;
out: S.key = (S.st & 7) << 16 | (S.st & 0x60) << 14 | (u32)(image + 1) << 27;
}
void svpjit_run(void) {
    for (;;) {
        if (S.half_ | S.set | S.ended) {
            S.ended = 0; do svp_step(); while (!S.ended && (S.half_ | S.set));
            if (S.ended) { S.ended = 0; if (S.left <= 0) return; }
            if (S.half_ | S.set) continue;
        }
        if (S.fresh) which_image(); else S.key = (S.st & 7) << 16 | (S.st & 0x60) << 14 | (u32)(image + 1) << 27;
        u32 *c = svp_find(S.pc); if (!c) { if (svp_full()) { svp_empty(); which_image(); } c = svp_make(S.pc); }
        u32 i = S.pc & 1023; seen[i].key = S.pc | S.key; seen[i].code = c;
        c = enter(c);           // 1: an instruction for svp_step() comes next
        if (c) S.ended = 2; else if (S.left <= 0) return;
    }
}
// The ports to the memory outside, for the common ways to use them. Only A0 to A2, T0 to T6, V0 and V1 change. A0: the pointer, A1: the word
static void at_goes(int t) { IT(SH_, t, A0, 2); IT(SH_, t, BASE, OFF(pmc) + 2); RT(8, 0, RA_, 0); IT(SH_, T2, BASE, OFF(pmc)); }     // mode in T2
static void at_steps(void) {            // address in T1
    lui(T4, ((u32)step_of + 0x8000) >> 16); srl(T3, T2, 11); addu(T3, T3, T3); addu(T4, T4, T3); IT(LH, T6, T4, (u32)step_of & 0xffff); addu(T1, T1, T6); at_goes(T1);
}
static u32 three[3]; static void port_r3(u32 *p) { for (int i = 0; i < 3; i++) three[i] = svp_port(p - S.from, 0, 0); }
static void port_other(void *f) {
    IT(SH_, X, BASE, OFF(x)); IT(SH_, Y, BASE, OFF(y)); IT(SW, RA_, SP_, 120); jal(f); nop(); k.base_ok = 0; need_base(); move(UP, ZR);
    if (f == port_r3) { u32 at = (u32)three; lui(T4, (at + 0x8000) >> 16); addiu(T4, T4, at); IT(LW, V0, T4, 0); IT(LW, 3, T4, 4); IT(LW, 6, T4, 8); }
    IT(LW, RA_, SP_, 120); IT(LH, X, BASE, OFF(x)); RT(8, 0, RA_, 0); IT(LH, Y, BASE, OFF(y));
}
static void make_ports(void) {
    static const u8 steps[8] = { 0, 1, 2, 4, 8, 16, 32, 128 }; for (int i = 0; i < 32; i++) step_of[i] = i & 16 ? -steps[i & 7] : steps[i & 7];
    u32 *b, *b1, *b2;
    port_out = cp; IT(LHU, T2, A0, 0); IT(LHU, T1, A0, 2); andi(T3, T2, 0x3ff); addiu(T3, T3, -0x18); lui(T4, ((u32)own_ram + 0x8000) >> 16); addu(T5, T1, T1); b = cp; w(BNE(T3, ZR)); addu(T5, T5, T4);
    andi(T6, T2, 0x400); b1 = cp; w(BEQ(T6, ZR)); srl(T3, A1, 1);
    IT(LHU, T6, T5, (u32)own_ram & 0xffff); or_(T3, T3, A1); srl(T4, T3, 2); or_(T3, T3, T4); andi(T3, T3, 0x1111); sll(T4, T3, 4); subu(T4, T4, T3); nor(T4, T4, ZR); and_(T6, T6, T4); or_(A1, A1, T6);     // empty dots
    patch(b1, cp); andi(T6, T2, 0x4000); b2 = cp; w(BEQ(T6, ZR)); IT(SH_, A1, T5, (u32)own_ram & 0xffff);
    andi(T6, T1, 1); subu(T6, ZR, T6); andi(T6, T6, 30); addiu(T1, T1, 1); addu(T1, T1, T6); at_goes(T1);
    patch(b2, cp); at_steps();
    patch(b, cp); port_other(port_w);
    int whole = !jit_paged() && md.rom && md.rom_size == 0x200000;
    port_in = cp; IT(LHU, T2, A0, 0); IT(LHU, T1, A0, 2); andi(T3, T2, 0x43ff); addiu(T3, T3, -0x18); lui(T4, ((u32)own_ram + 0x8000) >> 16); addu(T5, T1, T1); b = cp; w(BNE(T3, ZR)); addu(T5, T5, T4); IT(LHU, V0, T5, (u32)own_ram & 0xffff); at_steps();
    patch(b, cp);
    if (whole) {                                                            // ROM
        IT(LW, T1, A0, 0); lui(T4, 0x800); subu(T3, T1, T4); srl(T2, T3, 20); b = cp; w(BNE(T2, ZR)); addu(T5, T3, T3); lui(T4, ((u32)md.rom + 0x8000) >> 16); addu(T5, T5, T4); IT(LHU, V0, T5, (u32)md.rom & 0xffff);
        addiu(T1, T1, 1); IT(SW, T1, A0, 0); RT(8, 0, RA_, 0); IT(SW, T1, BASE, OFF(pmc)); patch(b, cp);
    }
    port_other(port_r);
    port_in3 = cp;                                                          // three words, to V0, V1 and A2
    if (whole) {
        IT(LW, T1, A0, 0); lui(T4, 0x800); subu(T3, T1, T4); addiu(T2, T3, 2); or_(T2, T2, T3); srl(T2, T2, 20); b = cp; w(BNE(T2, ZR)); addu(T5, T3, T3); lui(T4, ((u32)md.rom + 0x8000) >> 16); addu(T5, T5, T4);
        for (int i = 0; i < 3; i++) IT(LHU, i ? i == 1 ? 3 : 6 : V0, T5, ((u32)md.rom & 0xffff) + i * 2);
        addiu(T1, T1, 3); IT(SW, T1, A0, 0); RT(8, 0, RA_, 0); IT(SW, T1, BASE, OFF(pmc)); patch(b, cp);
    }
    port_other(port_r3);
}
static void svp_regs(int op) {      // to or from S
    for (int k = 0; k < 8; k++) if (rmap[k]) { if (op == LW) { IT(LBU, T0, BASE, OFF(r) + k); sll(rmap[k], T0, 2); } else { srl(T0, rmap[k], 2); IT(SB, T0, BASE, OFF(r) + k); } }
    IT(op, A, BASE, OFF(a)); IT(op == LW ? LH : SH_, X, BASE, OFF(x)); IT(op == LW ? LH : SH_, Y, BASE, OFF(y)); IT(op, LEFT, BASE, OFF(left));
}
int svpjit_init(void) {
    if (!base) { base = memalign(64, CODE_BYTES); blk = malloc(MAXB * sizeof *blk); seen = malloc(1024 * 8); }
    if (!base || !blk || !seen) return 0;
    cp = base; end = base + CODE_BYTES / 4; k.base_ok = 0;
    enter = (void *)cp; addiu(SP_, SP_, -128); for (int k = 0; k < 8; k++) IT(0x3f, 16 + k, SP_, 32 + k * 8); IT(0x3f, FL, SP_, 96); IT(0x3f, RA_, SP_, 104);
    need_base(); svp_regs(LW);
    IT(LHU, T0, BASE, OFF(st)); andi(T1, T0, 0x2000); andi(T0, T0, 0x8000); sltu(FL, ZR, T1); xori(FL, FL, 1); sll(T0, T0, 16); w(BEQ(T0, ZR) | 2); nop(); move(FL, T0);
    RT(8, 0, A0, 0); nop();
    leave_step = cp; w(BEQ(ZR, ZR) | 2); addiu(V0, ZR, 1);
    leave = cp; move(V0, ZR); need_base(); IT(SH_, A0, BASE, OFF(pc)); svp_regs(SW);
    IT(LHU, T0, BASE, OFF(st)); andi(T0, T0, 0x5fff); w(BNE(FL, ZR) | 2); nop(); ori(T0, T0, 0x2000); srl(T1, FL, 16); andi(T1, T1, 0x8000); or_(T0, T0, T1); IT(SH_, T0, BASE, OFF(st));
    for (int k = 0; k < 8; k++) IT(0x37, 16 + k, SP_, 32 + k * 8); IT(0x37, FL, SP_, 96); IT(0x37, RA_, SP_, 104); RT(8, 0, RA_, 0); addiu(SP_, SP_, 128);
    // to the place in A0
    go = cp; w(BLEZ(LEFT) | 12); andi(T0, A0, 1023); sll(T0, T0, 3); lui(T1, (u32)seen >> 16); ori(T1, T1, (u32)seen); addu(T0, T0, T1); IT(LW, T2, BASE, OFF(key)); IT(LW, T3, T0, 0); or_(T2, T2, A0); w(BNE(T2, T3) | 3); IT(LW, T1, T0, 4); RT(8, 0, T1, 0); nop(); jmp(leave); nop();
    // ST = A1, on at A0: flags, the mode in the key
    set_st = cp; IT(SH_, A1, BASE, OFF(st)); andi(T0, A1, 0x2000); sltiu(FL, T0, 1); andi(T1, A1, 0x8000); w(BEQ(T1, ZR) | 2); IT(LW, T2, BASE, OFF(key)); sll(FL, T1, 16);
    addiu(T3, T2, 1); w(BEQ(T3, ZR) | 9); andi(T0, A1, 7); srl(T2, T2, 27); sll(T2, T2, 27); sll(T0, T0, 16); or_(T2, T2, T0); andi(T0, A1, 0x60); sll(T0, T0, 14); or_(T2, T2, T0); IT(SW, T2, BASE, OFF(key)); jmp(go); nop();
    make_ports();
    link_stub = cp; move(A1, RA_); IT(SH_, X, BASE, OFF(x)); IT(SH_, Y, BASE, OFF(y)); jal(svp_linked); IT(SW, A0, SP_, 112); k.base_ok = 0; need_base(); IT(LH, X, BASE, OFF(x)); IT(LH, Y, BASE, OFF(y)); u32 *b = cp; w(BEQ(V0, ZR)); IT(LW, A0, SP_, 112); RT(8, 0, V0, 0); nop(); patch(b, cp); jmp(leave); nop();
    while ((u32)cp & 31) nop(); body = cp; svp_written(base); svp_empty(); return 1;
}

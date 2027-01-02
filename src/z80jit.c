// Translates Z80 code into VR4300 code, a stretch at a time, and does exactly what z80.c does,
// to the clock. Code in the Z80's RAM only, also where it shows up again at 0x2000 (such a stretch has its own addresses, for calls
// push them); the rest, and rare instructions, go to z80.c.
//
// Drivers change their own code. Every byte of RAM has a mark that says whether translated code
// came from it; writing a marked byte throws those stretches away. Bytes that keep changing
// are then read when the code runs (operands), or compared (whole instructions): where one isn't what it was, the next
// version of the stretch takes over.
#include <string.h>
#include <malloc.h>
#include <rdk.h>
#include "md.h"
#include "z80.h"

enum { T0 = 8, T1, T2, T3, T4, T5, CH, A1 = 5, A2 = 6, A3, RA_ = 31, A = 16, F = 17, BC, DE, HL, IX, IY, SP, R = 24, BASE = 25, CYC = 30 };
static u32 *cp, *base, *end;
#include "mips.h"

// The Z80's RAM, its marks and the flag tables, all within reach of one register. A byte and its mark must not lie a multiple of
// 8 KB apart: they would push each other out of the data cache.
struct { u8 ram[0x2000], sz[256], szp[256], none[0xe00], mark[0x2000]; } z_mem __attribute__((aligned(16), section(".bss.place.z")));
extern u8 z80_ram[0x2000] __attribute__((alias("z_mem")));
#define MARK 0x3000
#define SZT  0x2000
#define SZPT 0x2100
void *z_table[0x4000]; const u8 *z_bankp;
extern void z_leave(void), z_link(void), z_jump(void), z_new(void), z_short(void), z_smc(void), z_rd(void), z_rd16(void), z_wr(void), z_wr16(void), z_step(void), z_stepend(void), z_stop(void), z_idle(void), z_back(void);
extern int z_enter(void *code); extern void z80_interp(void); extern s32 z80_stop;
extern u32 *z_resume, z_resume_pc;       // see z_translate()
#define MAXB 1500
// What a stretch does goes in front, its ways out for later behind: those run once each, as a rule. (All of it in reach of one branch.)
#define CODE_BYTES (128 * 1024)
#define FAR_BYTES (44 * 1024)
static u32 *far_cp, *far_end;
#define LONGEST 20
static zblock_t blk[MAXB]; static int nblk; static u8 changed[0x2000], cold[0x2000]; u8 *z_changed = changed;
int z_cold = 128;       // how often a place is met before it is worth a stretch
u32 z_blocks, z_flushes, z_changes; int z_exact;    // z_exact: all flags after every instruction (tests; else they can be wrong where a program changes the very code it runs)

enum { fC = 1, fN = 2, fP = 4, fX = 8, fH = 16, fY = 32, fZ = 64, fS = 128, fXY = 40, fALL = 255 };
enum { K_OP, K_COND, K_END, K_STEP, K_STEPEND };
typedef struct { u16 pc; u8 pre, op, op2, len, cyc, kind, uses, sets, r, x, check; } zi_t;     // check: its bytes to compare; pre: 0, dd, fd; op: 0xcb.., x: HL's stand-in

static u32 rb(u32 a) { return a < 0x4000 ? z80_ram[a & 0x1fff] : 0; }
static u32 rw(u32 a) { return rb(a) | rb(a + 1) << 8; }
static const u8 cyc[256] = {
 4,10,7,6,4,4,7,4,4,11,7,6,4,4,7,4, 8,10,7,6,4,4,7,4,12,11,7,6,4,4,7,4, 7,10,16,6,4,4,7,4,7,11,16,6,4,4,7,4, 7,10,13,6,11,11,10,4,7,11,13,6,4,4,7,4,
 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 7,7,7,7,7,7,4,7,4,4,4,4,4,4,7,4,
 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4,
 5,10,10,10,10,11,7,11,5,10,10,0,10,17,7,11, 5,10,10,11,10,11,7,11,5,4,10,11,10,0,7,11, 5,10,10,19,10,11,7,11,5,4,10,4,10,0,7,11, 5,10,10,4,10,11,7,11,5,6,10,4,10,0,7,11 };
static const u8 ccf[4] = { fZ, fC, fP, fS };

static void look(u32 pc, zi_t *i) {
    pc &= 0xffff; u32 op = rb(pc); i->pc = pc; i->pre = 0; i->op2 = 0; i->x = HL; i->len = 1; i->uses = i->sets = 0; i->kind = K_OP; i->r = 1;
    if (op == 0xdd || op == 0xfd) {
        u32 o = rb(pc + 1); int mem = 0, uses = 1;
        if (o >= 0x40 && o < 0xc0) { mem = o != 0x76 && ((o & 7) == 6 || (o & 0xf8) == 0x70); int s = o & 7, d = o >> 3 & 7; uses = o != 0x76 && (mem || s == 4 || s == 5 || (o < 0x80 && (d == 4 || d == 5)) || 1); }
        else switch (o) {
            case 0x34: case 0x35: case 0x36: case 0xcb: mem = 1; break;
            case 0x09: case 0x19: case 0x29: case 0x39: case 0x21: case 0x22: case 0x2a: case 0x23: case 0x2b: case 0x24: case 0x25: case 0x26: case 0x2c: case 0x2d: case 0x2e: case 0xe1: case 0xe5: case 0xe3: case 0xe9: case 0xf9: break;
            default: uses = 0;
        }
        if (!uses) { i->op = 0; i->cyc = 4; return; }           // has no effect
        i->pre = op; i->x = op == 0xdd ? IX : IY; i->r = 2; pc++; op = o; i->len = 2; i->cyc = cyc[o] + 4;
        if (o == 0xcb) {
            i->op = 0xcb; i->op2 = rb(pc + 2); i->len = 4; int g = i->op2 >> 6; i->cyc = g == 1 ? 20 : 23;
            if (g == 0) { i->sets = fALL; int y = i->op2 >> 3 & 7; if (y == 2 || y == 3) i->uses = fC; } else if (g == 1) i->sets = fALL & ~fC;
            return;
        }
        if (mem) { i->len = 3; i->cyc = o == 0x34 || o == 0x35 ? 23 : 19; if (o == 0x36) { i->op = o; i->len = 4; return; } }
    } else i->cyc = cyc[op];
    i->op = op;
    if (op >= 0x40 && op < 0x80) { if (op == 0x76) { i->kind = K_STEPEND; i->uses = fALL; } return; }
    if (op >= 0x80 && op < 0xc0) { int k = op >> 3 & 7; i->sets = fALL; if (k == 1 || k == 3) i->uses = fC; return; }
    if (op >= 0xc0) {
        int y = op >> 3 & 7;
        switch (op & 7) {
        case 0: i->kind = K_COND; i->uses = ccf[y >> 1]; return;
        case 2: i->kind = K_COND; i->uses = ccf[y >> 1]; i->len += 2; return;
        case 4: i->kind = K_COND; i->uses = ccf[y >> 1]; i->len += 2; return;
        case 6: i->len++; i->sets = fALL; if (y == 1 || y == 3) i->uses = fC; return;
        case 7: i->kind = K_END; return;
        case 1:
            if (op == 0xf1) i->sets = fALL;
            if (op == 0xc9 || op == 0xe9) i->kind = K_END;
            return;
        case 5:
            if (op == 0xf5) i->uses = fALL;
            if (op == 0xcd) { i->kind = K_END; i->len += 2; }
            if (op == 0xed) {
                u32 o = rb(pc + 1); i->op = 0xed; i->op2 = o; i->len = 2; i->r = 2; i->cyc = 8;
                if (o >= 0x40 && o < 0x80) switch (o & 7) {
                    case 2: i->cyc = 15; i->uses = fC; i->sets = fALL; return;
                    case 3: i->cyc = 20; i->len = 4; return;
                    case 4: i->sets = fALL; return;
                    case 6: i->kind = K_STEP; return;
                    case 7: { static const u8 t[8] = { 9, 9, 9, 9, 18, 18, 8, 8 }; i->cyc = t[o >> 3 & 7]; if (o == 0x5f || o == 0x67 || o == 0x6f) { i->sets = fALL & ~fC; return; } i->uses = fALL; i->kind = (o >> 3 & 7) < 6 ? K_STEPEND : K_STEP; return; }
                    default: i->uses = fALL; i->kind = K_STEPEND; return;
                }
                if ((o & 0xf7) == 0xa0) { i->cyc = 16; i->sets = fP | fH | fN | fXY; return; }     // LDI, LDD
                if (o >= 0xa0 && o < 0xc0 && (o & 7) < 4) { i->uses = fALL; i->kind = K_STEPEND; return; }
                i->kind = K_STEP;
            }
            return;
        case 3:
            if (op == 0xc3) { i->kind = K_END; i->len += 2; }
            if (op == 0xcb) {
                u32 o = rb(pc + 1); i->op2 = o; i->len = 2; i->r = 2; int g = o >> 6; i->cyc = (o & 7) != 6 ? 8 : g == 1 ? 12 : 15;
                if (g == 0) { i->sets = fALL; int k = o >> 3 & 7; if (k == 2 || k == 3) i->uses = fC; } else if (g == 1) i->sets = fALL & ~fC;
            }
            if (op == 0xd3 || op == 0xdb) i->len = 2;
            return;
        }
    }
    int y = op >> 3 & 7;
    switch (op & 7) {
    case 0: if (op == 0x08) i->uses = i->sets = fALL; if (op >= 0x10) { i->len = 2; i->kind = op == 0x18 ? K_END : K_COND; if (op >= 0x20) i->uses = y < 6 ? fZ : fC; } return;
    case 1: if (op & 8) i->sets = fC | fN | fH | fXY; else i->len += 2; return;
    case 2: if (op >= 0x20) i->len += 2; return;
    case 4: case 5: i->sets = fALL & ~fC; return;
    case 6: i->len++; return;
    case 7: i->sets = fC | fN | fH | fXY; if (y == 2 || y == 3 || y == 7) i->uses = fC; if (op == 0x27) { i->kind = K_STEP; i->uses = i->sets = fALL; } if (op == 0x2f) i->sets = fN | fH | fXY; return;
    }
}
static u32 target(const zi_t *i) {
    u32 o = i->op; if (o < 0x40) return (i->pc + 2 + (s8)rb(i->pc + 1)) & 0xffff;
    if ((o & 7) == 7) return o & 0x38;
    return rw(i->pc + 1);
}
static int bytes_change(const zi_t *i, int from, int to) { for (int k = from; k < to; k++) if (changed[(i->pc + k) & 0x1fff] >= 3) return 1; return 0; }
static int live_at(u32 pc, int depth) {
    int live = 0, dead = 0; if (z_exact) return fALL;
    for (int k = 0; k < 6; k++) {
        if (pc >= 0x4000) break;
        zi_t i; look(pc, &i); if (bytes_change(&i, 0, i.len)) break;
        live |= i.uses & ~dead; if (i.kind != K_COND) dead |= i.sets;
        if ((live | dead) == fALL || i.kind == K_STEPEND) break;
        if (i.kind == K_END) { if (i.op == 0xc9 || i.op == 0xe9) break; pc = target(&i); continue; }
        if (i.kind == K_COND) {
            if (!depth || (i.op & 0xc7) == 0xc0) break;
            return live | (live_at(target(&i), depth - 1) & ~dead) | (live_at(pc + i.len, depth - 1) & ~dead);
        }
        pc += i.len;
    }
    return live | (fALL & ~dead);
}

// ---- emitting ----
static struct { u32 *at; u8 kind; u16 pc; u8 back; s16 cyc, cost, r; } later[LONGEST * 5]; static int nlater; static u8 toomany[0x2000];
enum { L_NEXT, L_STEP, L_EXIT, L_STOP };
static int total, before, after, count, next_pc;        // clocks of the stretch, and up to this instruction
// The clocks are taken off where a stretch is left, most in the slot of the branch: how many are off here already.
static int paid;
// The Z80's own RAM is all that memory accesses in the code can do: a trap looks whether the address is one of it, and another whether
// the byte that was written has a mark. Where one of those is sprung is looked up here, by address. A place that has met something
// else goes by way of a piece of code of its own from then on (zc_trap()).
#define MAXSITES 6000
typedef struct { u32 *at; s16 cyc; u16 pc, d; u8 r, kind, a, s; } site_t; static site_t sites[MAXSITES]; static int nsites;
enum { S_RD, S_RD16, S_POP, S_WR, S_WR16, S_SMC };
#define FAR_WORDS 14
int z_keep_r;           // the refresh counter is kept up: only for programs that read it
static int waits_for;   // for the cartridge's bus, at the most
static void defer(int kind, int pc, int cy, int r) { later[nlater].at = cp; later[nlater].kind = kind; later[nlater].pc = pc; later[nlater].cyc = cy; later[nlater].r = r; later[nlater].back = 0; nlater++; }
static void site(int kind, int a, int r) {
    site_t *q = &sites[nsites++]; q->at = cp; q->kind = kind; q->a = a; q->s = r; q->cyc = kind == S_SMC ? paid - after : paid - before; q->pc = next_pc; q->d = 0; q->r = count; if (kind != S_SMC) waits_for += kind == S_RD || kind == S_WR ? 3 : 6;
}
#define TGEIU(s, i) w(1u << 26 | (s) << 21 | 9 << 16 | (i))
#define TNEZ(s) w((s) << 21 | 0x36)
static int hl;      // HL, IX or IY: what 4 and 5 are halves of

static int get8(int n, int tmp) {       // register n's value, in tmp or where it lives
    switch (n) {
    case 0: srl(tmp, BC, 8); return tmp;    case 1: andi(tmp, BC, 0xff); return tmp;
    case 2: srl(tmp, DE, 8); return tmp;    case 3: andi(tmp, DE, 0xff); return tmp;
    case 4: srl(tmp, hl, 8); return tmp;    case 5: andi(tmp, hl, 0xff); return tmp;
    default: return A;
    }
}
static void put8(int n, int s) {        // s: 0 to 255
    if (n == 7) { move(A, s); return; }
    int p = n < 2 ? BC : n < 4 ? DE : hl;
    if (n & 1) { andi(p, p, 0xff00); or_(p, p, s); } else { andi(p, p, 0xff); sll(AT, s, 8); or_(p, p, AT); }
}
// Memory. a: the register with the address, 16 clean bits or a little beside them (IX + d)
static void marked(int a, int d) { site(S_SMC, a, 0); sites[nsites - 1].d = d; TNEZ(V0); }
static void two(int d, int at, int b) { IT(LBU, V1, b, at + 1); IT(LBU, d, b, at); sll(V1, V1, 8); or_(d, d, V1); }
static void rd(int d, int a) { site(S_RD, a, d); TGEIU(a, 0x2000); addu(AT, BASE, a); IT(LBU, d, AT, 0); }
static void rd16(int d, int a, int kind) { site(kind, a, d); TGEIU(a, 0x1fff); addu(AT, BASE, a); two(d, 0, AT); }
// CH: set where a stretch writes to the RAM (see z_back in z80_entry.S; what is pushed doesn't count there). Whether the byte was the same
// before doesn't matter: loops that wait hardly ever write, and looking at it made the code a lot longer.
static int writes; static void notes(void) { if (!writes) li(CH, 1); writes = 1; }
static void wr(int s, int a) { notes(); site(S_WR, a, s); TGEIU(a, 0x2000); addu(AT, BASE, a); IT(SB, s, AT, 0); IT(LBU, V0, AT, MARK); marked(a, 0); }
static void wr16(int s, int a, int check) {
    if (check) notes();
    site(S_WR16, a, s); sites[nsites - 1].d = check; TGEIU(a, 0x1fff); addu(AT, BASE, a); srl(V0, s, 8); IT(SB, s, AT, 0); IT(SB, V0, AT, 1);
    if (check) { IT(LBU, V0, AT, MARK); IT(LBU, V1, AT, MARK + 1); or_(V0, V0, V1); marked(a, 0); }
}
static void push(int s) { addiu(SP, SP, -2); wr16(s, SP, 0); }
static void pop(int d) { rd16(d, SP, S_POP); addiu(SP, SP, 2); }
// an address that stands in the program: k & 1: two bytes, k & 2: written
static void at_known(int k, int r, u32 a) {
    int in = a < 0x4000 && (!(k & 1) || (a & 0x1fff) != 0x1fff); u32 o = a & 0x1fff;
    if (!in) {
        waits_for += k & 1 ? 6 : 3; li(A0, a); if (k & 2) move(A1, r); jal(k & 2 ? k & 1 ? z_wr16 : z_wr : k & 1 ? z_rd16 : z_rd); li(A2, paid - before); if (!(k & 2)) move(r, V0);
    } else if (!(k & 2)) { if (k & 1) two(r, o, BASE); else IT(LBU, r, BASE, o); }
    else {
        notes(); if (k & 1) { srl(V0, r, 8); IT(SB, r, BASE, o); IT(SB, V0, BASE, o + 1); IT(LBU, V0, BASE, o + MARK); IT(LBU, V1, BASE, o + MARK + 1); or_(V0, V0, V1); }
        else { IT(SB, r, BASE, o); IT(LBU, V0, BASE, o + MARK); }
        marked(ZR, o);
    }
}
// operands: constants, or read as the code runs where they keep changing
static zi_t *cur;
static void imm8(int d, int at) { if (bytes_change(cur, at, at + 1)) IT(LBU, d, BASE, (cur->pc + at) & 0x1fff); else li(d, rb(cur->pc + at)); }
static void imm16(int d, int at) {
    if (bytes_change(cur, at, at + 2)) { IT(LBU, AT, BASE, (cur->pc + at + 1) & 0x1fff); IT(LBU, d, BASE, (cur->pc + at) & 0x1fff); sll(AT, AT, 8); or_(d, d, AT); } else li(d, rw(cur->pc + at));
}
// what LD A,(nn) and the like get at; k as in at_known()
static void at_word(int k, int r, int at) {
    if (!bytes_change(cur, at, at + 2)) { at_known(k, r, rw(cur->pc + at)); return; }
    imm16(A0, at); if (k & 2) { if (k & 1) wr16(r, A0, 1); else wr(r, A0); } else if (k & 1) rd16(r, A0, S_RD16); else rd(r, A0);
}
static int disp(void) {                 // IX + d, in the register that comes back
    if (bytes_change(cur, 2, 3)) { IT(LB, AT, BASE, (cur->pc + 2) & 0x1fff); addu(A0, cur->x, AT); return A0; }
    int d = (s8)rb(cur->pc + 2); if (!d) return cur->x; addiu(A0, cur->x, d); return A0;
}

// ---- flags: pieces go to T4, then into F with what stays ----
static int fl_first;
static void fl_begin(void) { fl_first = 1; }
static void fl_or(int t) { if (fl_first) move(T4, t); else or_(T4, T4, t); fl_first = 0; }
static void fl_const(int c) { if (fl_first) li(T4, c); else ori(T4, T4, c); fl_first = 0; }
static void fl_end(int need_after, int sets) {  // need_after: flags alive behind the instruction
    int keep = need_after & ~sets;
    if (fl_first && !(need_after & sets)) return;
    if (fl_first) li(T4, 0);
    if (keep) { andi(F, F, fALL & ~sets); or_(F, F, T4); } else move(F, T4);
}
static void fl_table(int r, int need, int tab) {
    if (!(need & (fS | fZ | fXY | (tab == SZPT ? fP : 0)))) return;
    if (!(need & (fS | fXY | (tab == SZPT ? fP : 0)))) { sltiu(AT, r, 1); sll(AT, AT, 6); fl_or(AT); return; }
    addu(AT, BASE, r); IT(LBU, AT, AT, tab); fl_or(AT);
}
static void alu(int k, int x, int need) {       // A op= x (a clean byte in a register other than T0 to T4)
    fl_begin();
    if (k >= 4 && k < 7) {
        if (k == 4) and_(A, A, x); else if (k == 5) xor_(A, A, x); else or_(A, A, x);
        fl_table(A, need, SZPT); if (k == 4 && need & fH) fl_const(fH);
        fl_end(need, fALL); return;
    }
    int sub = k >= 2; if (k == 1 || k == 3) andi(T3, F, 1);
    if (sub) subu(T1, A, x); else addu(T1, A, x);
    if (k == 1) addu(T1, T1, T3); if (k == 3) subu(T1, T1, T3);
    andi(T0, T1, 0xff);
    fl_table(T0, k == 7 ? need & ~fXY : need, SZT);
    if (k == 7 && need & fXY) { andi(AT, T4, fS | fZ); if (fl_first) li(AT, 0); andi(T2, x, fXY); or_(T4, AT, T2); fl_first = 0; }
    if (need & fC) { if (sub) srl(AT, T1, 31); else srl(AT, T1, 8); fl_or(AT); }
    if (need & fH) { xor_(AT, A, x); xor_(AT, AT, T1); andi(AT, AT, fH); fl_or(AT); }
    if (need & fP) { xor_(AT, A, T1); xor_(T2, sub ? A : T1, x); and_(AT, AT, T2); srl(AT, AT, 5); andi(AT, AT, fP); fl_or(AT); }
    if (sub && need & fN) fl_const(fN);
    if (k != 7) move(A, T0);
    fl_end(need, fALL);
}
static void incdec(int r, int dec, int need) {  // r: a clean byte, changed in place
    addiu(r, r, dec ? -1 : 1); andi(r, r, 0xff); fl_begin(); fl_table(r, need, SZT);
    if (need & fP) { xori(AT, r, dec ? 0x7f : 0x80); sltiu(AT, AT, 1); sll(AT, AT, 2); fl_or(AT); }
    if (need & fH) { if (dec) { addiu(AT, r, 1); andi(AT, AT, 15); } else andi(AT, r, 15); sltiu(AT, AT, 1); sll(AT, AT, 4); fl_or(AT); }
    if (dec && need & fN) fl_const(fN);
    fl_end(need, fALL & ~fC);
}
static void add16(int d, int b, int need) {
    int sets = fC | fN | fH | fXY; addu(T0, d, b); fl_begin();
    if (need & fC) { srl(AT, T0, 16); fl_or(AT); }
    if (need & fH) { xor_(AT, d, b); xor_(AT, AT, T0); srl(AT, AT, 8); andi(AT, AT, fH); fl_or(AT); }
    if (need & fXY) { srl(AT, T0, 8); andi(AT, AT, fXY); fl_or(AT); }
    andi(d, T0, 0xffff); fl_end(need, sets);
}
static void adcsbc16(int b, int add, int need) {
    andi(T3, F, 1); if (add) { addu(T1, HL, b); addu(T1, T1, T3); } else { subu(T1, HL, b); subu(T1, T1, T3); }
    fl_begin();
    if (need & fC) { srl(AT, T1, 16); andi(AT, AT, 1); fl_or(AT); }
    if (need & fH) { xor_(AT, HL, b); xor_(AT, AT, T1); srl(AT, AT, 8); andi(AT, AT, fH); fl_or(AT); }
    if (need & fP) { xor_(AT, HL, T1); xor_(T2, add ? T1 : HL, b); and_(AT, AT, T2); srl(AT, AT, 13); andi(AT, AT, fP); fl_or(AT); }
    if (!add && need & fN) fl_const(fN);
    andi(HL, T1, 0xffff);
    if (need & (fS | fXY)) { srl(AT, HL, 8); andi(AT, AT, fS | fXY); fl_or(AT); }
    if (need & fZ) { sltiu(AT, HL, 1); sll(AT, AT, 6); fl_or(AT); }
    fl_end(need, fALL);
}
static void rot(int k, int r, int need) {       // r: a clean byte, changed in place; T3 = the bit that fell out
    int c = need & fC;
    switch (k) {
    case 0: srl(T3, r, 7); sll(r, r, 1); or_(r, r, T3); break;
    case 1: andi(T3, r, 1); srl(r, r, 1); sll(AT, T3, 7); or_(r, r, AT); break;
    case 2: andi(T2, F, 1); if (c) srl(T3, r, 7); sll(r, r, 1); or_(r, r, T2); break;
    case 3: andi(T2, F, 1); if (c) andi(T3, r, 1); srl(r, r, 1); sll(T2, T2, 7); or_(r, r, T2); break;
    case 4: if (c) srl(T3, r, 7); sll(r, r, 1); break;
    case 5: if (c) andi(T3, r, 1); srl(AT, r, 1); andi(r, r, 0x80); or_(r, r, AT); break;
    case 6: if (c) srl(T3, r, 7); sll(r, r, 1); ori(r, r, 1); break;
    default: if (c) andi(T3, r, 1); srl(r, r, 1); break;
    }
    andi(r, r, 0xff); fl_begin(); fl_table(r, need, SZPT); if (c) fl_or(T3); fl_end(need, fALL);
}
static void cb(int o, int r, int need, int xyfrom) {      // on r in place; bit takes 3 and 5 from another register, or nowhere (0)
    int y = o >> 3 & 7;
    switch (o >> 6) {
    case 0: rot(y, r, need); return;
    case 1: {
        fl_begin();
        if (need & (fZ | fP | fS)) { andi(T0, r, 1 << y); if (y == 7 && need & fS) fl_or(T0); if (need & (fZ | fP)) { sltiu(AT, T0, 1); sll(T1, AT, 6); if (need & fZ) fl_or(T1); if (need & fP) { sll(T1, AT, 2); fl_or(T1); } } }
        if (need & fXY && xyfrom) { andi(AT, xyfrom, fXY); fl_or(AT); }
        if (need & fH) fl_const(fH);
        fl_end(need, fALL & ~fC); return;
    }
    case 2: andi(r, r, 0xff & ~(1 << y)); return;
    default: ori(r, r, 1 << y); return;
    }
}
static u32 cc_branch(int c) { andi(AT, F, ccf[c >> 1]); return c & 1 ? BNE(AT, ZR) : BEQ(AT, ZR); }

static void one(zi_t *i, int need) {            // everything without a jump
    int op = i->op, y = op >> 3 & 7, z = op & 7; static const u8 rp[4] = { BC, DE, HL, SP };
    cur = i; hl = i->x; int ia = i->pre ? 2 : 1;            // where immediates start
    if (op == 0xcb) {
        int o = i->op2, zz = o & 7;
        if (i->pre) { int a = disp(); rd(T5, a); if (o >> 6 == 1) { srl(V1, a, 8); cb(o, T5, need, V1); return; } hl = HL; cb(o, T5, need, 0); if (zz != 6) put8(zz, T5); wr(T5, a); return; }
        if (zz == 6) { rd(T5, HL); cb(o, T5, need, 0); if (o >> 6 != 1) wr(T5, HL); return; }
        if (zz == 7) { cb(o, A, need, A); return; }
        int r = get8(zz, T5); cb(o, r, need, r); if (o >> 6 != 1) put8(zz, r); return;
    }
    if (op == 0xed) {
        int o = i->op2, p = rp[o >> 4 & 3];
        if (o >= 0xa0) {
            int d = o & 8 ? -1 : 1; rd(T5, HL); move(A0, DE);
            addiu(HL, HL, d); andi(HL, HL, 0xffff); addiu(DE, DE, d); andi(DE, DE, 0xffff); addiu(BC, BC, -1); andi(BC, BC, 0xffff);
            fl_begin();
            if (need & fP) { sltu(AT, ZR, BC); sll(AT, AT, 2); fl_or(AT); }
            if (need & fXY) { addu(T0, T5, A); andi(AT, T0, 8); fl_or(AT); sll(AT, T0, 4); andi(AT, AT, 32); fl_or(AT); }
            fl_end(need, fP | fH | fN | fXY); wr(T5, A0); return;
        }
        switch (o & 7) {
        case 2: adcsbc16(p, o & 8, need); return;
        case 3: at_word(o & 8 ? 1 : 3, p, 2); if (o == 0x7b) li(CH, 1);
            return;
        case 4: move(A1, A); li(A, 0); alu(2, A1, need); return;
        case 7:
            if (o != 0x5f) {        // RRD, RLD
                rd(T5, HL); if (o & 8) { sll(T0, T5, 4); andi(AT, A, 15); srl(T5, T5, 4); } else { srl(T0, T5, 4); sll(AT, A, 4); andi(T5, T5, 15); }
                or_(T0, T0, AT); andi(A, A, 0xf0); or_(A, A, T5); andi(T5, T0, 0xff); fl_begin(); fl_table(A, need, SZPT); fl_end(need, fALL & ~fC); wr(T5, HL); return;
            }
            // LD A,R: some sound programs make a random number of it in every round of their main loop
            lui(V1, ((u32)&z80 + 0x8000) >> 16); IT(LBU, T5, V1, (u32)&z80.r7); li(CH, 1); addiu(A, R, count); andi(A, A, 0x7f); or_(A, A, T5);
            fl_begin(); fl_table(A, need, SZT); if (need & fP) { IT(LBU, AT, V1, (u32)&z80.iff2); sltu(AT, ZR, AT); sll(AT, AT, 2); fl_or(AT); } fl_end(need, fALL & ~fC); return;
        }
        return;
    }
    if (op >= 0x40 && op < 0x80) {
        if (z == 6 || y == 6) { int a = i->pre ? disp() : hl; hl = HL; if (z == 6) { if (y == 7) rd(A, a); else { rd(V0, a); put8(y, V0); } } else wr(get8(z, A1), a); return; }
        if (z != y) put8(y, get8(z, T5)); return;
    }
    if (op >= 0x80 && op < 0xc0) {
        if (z == 6) { rd(V0, i->pre ? disp() : hl); alu(y, V0, need); return; }
        if (z == 7) { move(A1, A); alu(y, A1, need); return; }
        alu(y, get8(z, T5), need); return;
    }
    if (op >= 0xc0) {
        int p = op >> 4 & 3; static const u8 pp[4] = { BC, DE, 0, 0 };
        switch (op) {
        case 0xc6: case 0xce: case 0xd6: case 0xde: case 0xe6: case 0xee: case 0xf6: case 0xfe: imm8(T5, 1); alu(y, T5, need); return;
        case 0xc1: case 0xd1: pop(pp[p]); return;     case 0xe1: pop(hl); return;
        case 0xf1: pop(V0); srl(A, V0, 8); andi(F, V0, 0xff); return;
        case 0xc5: case 0xd5: push(pp[p]); return;    case 0xe5: push(hl); return;
        case 0xf5: sll(A1, A, 8); or_(A1, A1, F); push(A1); return;
        case 0xe3: move(A1, hl); rd16(hl, SP, S_RD16); wr16(A1, SP, 0); return;
        case 0xeb: move(AT, DE); move(DE, HL); move(HL, AT); return;
        case 0xf9: move(SP, hl); li(CH, 1); return;
        case 0xf3: case 0xfb: lui(V1, ((u32)&z80 + 0x8000) >> 16);
            if (op & 8) { IT(LBU, AT, V1, (u32)&z80.irq); defer(L_STEP, i->pc, paid - before, count - i->r); w(BNE(AT, ZR)); nop(); }     // an interrupt that has waited for this comes one instruction later
            if (op & 8) li(V0, 1); IT(SB, op & 8 ? V0 : ZR, V1, (u32)&z80.iff1); IT(SB, op & 8 ? V0 : ZR, V1, (u32)&z80.iff2); return;
        case 0xd9: {
            lui(V1, ((u32)&z80 + 0x8000) >> 16);
            IT(LHU, T0, V1, (u32)&z80.bc2); IT(LHU, T1, V1, (u32)&z80.de2); IT(LHU, T2, V1, (u32)&z80.hl2);
            IT(SH_, BC, V1, (u32)&z80.bc2); IT(SH_, DE, V1, (u32)&z80.de2); IT(SH_, HL, V1, (u32)&z80.hl2);
            move(BC, T0); move(DE, T1); move(HL, T2); return; }
        case 0xdb: li(A, 0xff); return;
        }
        return;     // d3: nothing listens
    }
    int p = op >> 4 & 3, rr = p == 2 ? hl : rp[p], keep = fC | fN | fH | fXY;
    switch (z) {
    case 0: if (op == 8) { lui(V1, ((u32)&z80 + 0x8000) >> 16); IT(LBU, T0, V1, (u32)&z80.af2.b.h); IT(LBU, T1, V1, (u32)&z80.af2.b.l); IT(SB, A, V1, (u32)&z80.af2.b.h); IT(SB, F, V1, (u32)&z80.af2.b.l); move(A, T0); move(F, T1); } return;
    case 1: if (op & 8) add16(hl, rr, need); else { imm16(rr, ia); if (rr == SP) li(CH, 1); }
            return;
    case 2:
        if (op < 0x20) { if (op & 8) rd(A, rr); else wr(A, rr); return; }
        at_word(op == 0x22 ? 3 : op == 0x2a ? 1 : op == 0x32 ? 2 : 0, op < 0x30 ? hl : A, ia); return;
    case 3: addiu(rr, rr, op & 8 ? -1 : 1); andi(rr, rr, 0xffff); return;
    case 4: case 5:
        if (y == 6) { int a = i->pre ? disp() : hl; rd(T5, a); incdec(T5, z & 1, need); wr(T5, a); return; }
        if (y == 7) { incdec(A, z & 1, need); return; }
        get8(y, T5); incdec(T5, z & 1, need); put8(y, T5); return;
    case 6:
        if (y == 6) { int a = i->pre ? disp() : hl; imm8(A1, i->pre ? 3 : 1); wr(A1, a); return; }
        if (y == 7) { imm8(A, ia); return; }
        imm8(T5, ia); put8(y, T5); return;
    case 7:
        fl_begin();
        switch (y) {
        case 0: srl(T3, A, 7); sll(A, A, 1); or_(A, A, T3); andi(A, A, 0xff); break;
        case 1: andi(T3, A, 1); srl(A, A, 1); sll(AT, T3, 7); or_(A, A, AT); break;
        case 2: andi(T2, F, 1); srl(T3, A, 7); sll(A, A, 1); or_(A, A, T2); andi(A, A, 0xff); break;
        case 3: andi(T2, F, 1); andi(T3, A, 1); srl(A, A, 1); sll(T2, T2, 7); or_(A, A, T2); break;
        case 5: xori(A, A, 0xff); if (need & (fH | fN)) fl_const(fH | fN); if (need & fXY) { andi(AT, A, fXY); fl_or(AT); } fl_end(need, fH | fN | fXY); return;
        case 6: li(T3, 1); break;
        case 7: andi(AT, F, 1); if (need & fH) { sll(T2, AT, 4); fl_or(T2); } xori(T3, AT, 1); break;
        }
        if (need & fC) fl_or(T3);
        if (need & fXY) { andi(AT, A, fXY); fl_or(AT); }
        fl_end(need, keep); return;
    }
}

// ---- loops that only wait ----
// 1: nothing a turn does can change what the next one does; 2: except the FM chip's status
static int waits(const zi_t *t, int n) {
    int rd_ = 0, wr_ = 0, kind = 1;     // bits: B C D E H L - A F
    for (int k = 0; k < n; k++) {
        const zi_t *i = &t[k]; int op = i->op, r = 0, wm = 0, z = op & 7, y = op >> 3 & 7; if (i->pre || bytes_change(i, 0, i->len)) return 0;
        #define RB(n) (1 << (n))
        if (op == 0 || op == 0xfb) ;        // (EI: an interrupt that waits for it doesn't come this far, see one())
        else if (op == 0x3a) { u32 a = rw(i->pc + 1); if (a >= 0x4000 && a < 0x6000) kind = 2; else if (a >= 0x2000) return 0; wm = RB(7); }
        else if (op >= 0x40 && op < 0x80 && z != 6 && y != 6) { r = RB(z); wm = RB(y); }
        else if (op >= 0x80 && op < 0xc0 && z != 6) { r = RB(z) | RB(7) | (i->uses ? 256 : 0); wm = 256 | (y == 7 ? 0 : RB(7)); }
        else if (op >= 0xc0 && z == 6) { r = RB(7) | (i->uses ? 256 : 0); wm = 256 | (y == 7 ? 0 : RB(7)); }
        else if (op < 0x40 && z == 6 && y != 6) wm = RB(y);
        else if (op == 0xcb && (i->op2 & 7) != 6 && i->op2 >> 6 == 1) { r = RB(i->op2 & 7); wm = 256; }
        else if (op == 0x07 || op == 0x0f) { r = RB(7); wm = RB(7) | 256; }
        else if (op == 0x17 || op == 0x1f) { r = RB(7) | 256; wm = RB(7) | 256; }
        else if ((op & 0xe7) == 0x20 || (op & 0xc7) == 0xc2) r = 256;
        else if (op == 0x18 || op == 0xc3) ;
        else return 0;
        rd_ |= r & ~wr_; wr_ |= wm;
    }
    return rd_ & wr_ & ~256 ? 0 : kind;
}

// ---- making a stretch ----
static void flush_icache(void *a, u32 len) { data_cache_hit_writeback(a, len); inst_cache_hit_invalidate(a, len); }
int z80_has(u32 a) { return a - (u32)base < CODE_BYTES; }
static u8 met[0x2000];      // (see z_later)
static void start_again(void) {
    memset(met, 0, sizeof met);
    for (int i = 0; i < nblk; i++) z_table[blk[i].lo] = z_new;       // (nothing else is ever in there)
    typedef u64 __attribute__((may_alias)) two; for (two *m = (two *)z_mem.mark, *e = m + 0x400; m < e; m += 2) { CLAIM(m); m[0] = m[1] = 0; }
    cp = base; far_cp = end; nblk = 0; z_flushes++; z_resume = 0; nsites = 0;
}
void z80_flush(void) {
    for (int i = 0; i < 0x1fff; i++) if (z80_ram[i] == 0xed && (z80_ram[i + 1] & 0xef) == 0x4f) z_keep_r = 1;
    // (not where the functions of src/hot.txt lie in the instruction cache: 10% of the time in simple games)
    if (!base) { for (int i = 0; i < 0x4000; i++) z_table[i] = z_new; extern void jit_hot_end(void) __attribute__((weak)); void *room = memalign(0x4000, CODE_BYTES + 0x4000); assertf(room, "z80: no memory"); base = cp = room + ((u32)jit_hot_end & 0x3fff); end = base + (CODE_BYTES - FAR_BYTES) / 4; far_end = base + CODE_BYTES / 4; for (int i = 0; i < 256; i++) { z_mem.sz[i] = (i & (fS | fXY)) | (i ? 0 : fZ); z_mem.szp[i] = z_mem.sz[i] | (__builtin_parity(i) ? 0 : fP); } }
    start_again();
}
// Once a picture, if there's time left in it. What the sound program needed only to get started lies in front of what it plays
// with, which then lies anywhere in the instruction cache. When nothing new has come up for a second, all is made again: only
// what's in use comes back, side by side in the places that are kept for it. (z80_met: looks at the processor found pieces of it that
// push each other out of the cache, see in_the_way() in jit.c. Then at once, but each time only after twice as long.)
int z80_met;
void z80_tidy(void) {
    static u32 seen, calm, in_use = 1, last, pause = 60; u32 used = (cp - base) * 4; last++;
    if (z80_met && used > 0x4000 - ((u32)base & 0x3fff) && last >= pause) { start_again(); z80_met = in_use = calm = last = 0; if (pause < 4000) pause *= 2; return; }
    if (seen != z_blocks) { seen = z_blocks; calm = 0; return; }
    if (++calm < 60) return;
    if (!in_use) in_use = used;                         // (as much as came back)
    if (used > 0x4000 - ((u32)base & 0x3fff) && used >= in_use + in_use / 2) { start_again(); in_use = calm = 0; }
}
static void forget(u32 pc) {           // all stretches from here: their old code sends everybody to the table from now on
    for (int i = 0; i < nblk; i++) if (blk[i].lo == pc) {
        u32 *save = cp; cp = blk[i].code; jmp(z_jump); li(V0, pc); cp = save; flush_icache(blk[i].code, 8); blk[i] = blk[--nblk]; i--;
    }
    z_table[pc] = z_new; z_resume = 0;
}
static void compare(u32 pc, int b, int kind, int to, int cy, int r) { IT(LBU, AT, BASE, (pc + b) & 0x1fff); xori(AT, AT, rb(pc + b)); defer(kind, to, cy, r); w(BNE(AT, ZR)); nop(); }
static void go(u32 pc) { li(V0, pc); jmp(z_jump); nop(); }
static int exact;
// An exit: the clocks that aren't taken off yet go in the slot. The address behind it is for z_do_link(); above it how far back the
// branch is that leads here, if it can go straight to the other stretch once that is known.
static void refresh(int r) { if (r && z_keep_r) addiu(R, R, r); }
static int back; int z_looks = 2;     // back: a jump back, where z_back sees whether the program only waits
static void exit_to(u32 pc, int cy, int r, u32 *from) {
    u32 *at = cp; refresh(r);
    if (back && pc < 0x2000 && z_looks > 1) { if (cy) addiu(CYC, CYC, cy); cy = 0; jal(z_back); li(V0, pc + 1); } back = 0;
    if (pc < 0x4000) { int near = from && !cy && cp == at && cp - from < 0x10000 ? cp - from : 0; jal(z_link); if (cy) addiu(CYC, CYC, cy); else nop(); w(near << 16 | pc); }
    else { if (cy) addiu(CYC, CYC, cy); jmp(z_leave); ori(V0, ZR, pc); }
}
// A loop of nothing but sums with registers never stays the same: it counts. (Many programs so give the sound chip its time after each write.)
static int counts;
static int adds_up(const zi_t *i) {
    int op = i->op, y = op >> 3 & 7, z = op & 7; if (i->kind != K_OP || i->pre) return 0;
    if (op < 0x40) return z == 1 ? 1 : z == 2 ? 0 : z == 0 || z == 3 || z == 7 || y != 6;
    if (op < 0xc0) return z != 6 && (op >= 0x80 || y != 6); return z == 6 || op == 0xeb || (op == 0xcb && (i->op2 & 7) != 6);
}
// a branch out of the stretch, after which that many clocks are gone
static void exit_if(u32 b, u32 to, int cost) {
    defer(L_EXIT, to, exact ? paid - cost : 0, count); later[nlater - 1].cost = cost; later[nlater - 1].back = !counts && to <= cur->pc && (cur->op & 0xc7) != 0xc4 && cur->op != 0x10; w(b); if (exact || cost == paid) nop(); else { addiu(CYC, CYC, paid - cost); paid = cost; }
}
#ifdef SPIKE
u32 z_t; void *z_translate2(u32 pc);
void *z_translate(u32 pc) { u32 t = TICKS_READ(); void *b = z_translate2(pc); z_t += TICKS_READ() - t; return b; }
#define z_translate z_translate2
#endif
// A turn of the Z80 ends anywhere. Where that often is inside the same stretch, the stretch gets an exact second version (twin),
// which looks at the clocks before each instruction: the first one goes on there when they don't suffice for all of it, and the
// next turn goes on in it where this one stopped (z_resume). A row of short turns so stays out of the interpreter.
static u8 shorts[0x2000]; int z_few = 8; u32 z_twins;
// Pushes don't look for marks: code in the 16 bytes right below the stack stays with the interpreter. (A program that has run away gets there.)
static inline int by_stack(u32 p, int len) { return (int)((p + len - 1 - z80.sp.w + 16) & 0x1fff) < len + 15; }
// Empty memory is a row of NOPs. Until a game has loaded its sound program (or if it never does) the Z80 runs through that, and
// made into stretches it took 300 of them in one frame. So z_run_on goes over it. Only a row that comes up again and again (some sound programs
// wait that way) gets code of its own. How many at pc, up to most; 0: below 16
static int nops(u32 pc, int most) {
    u32 a = pc & 0x1fff, e = a + most < 0x2000 ? a + most : 0x2000, k = a; if (a > 0x2000 - 16 || z80_ram[a + 15]) return 0;
    for (; k & 3; k++) if (z80_ram[k]) return 0;
    while (k < e && !*(u32 *)(z80_ram + k)) k += 4;
    for (; k < a + 16 || k < e; k++) if (z80_ram[k]) { if (k < a + 16) return 0; break; }
    return k - a < most ? k - a : most;
}
static u8 rows[0x2000]; void *z_translate(u32 pc);
extern void z_to_c(void);
// A game that loads another sound program has up to 300 stretches of it made at once, which took two frames. So behind the first z_full in a
// frame (main.c sets z_made back) a new place stays with the interpreter until the frame is done: then, in the time that is left, z80_ahead
// makes them all. If there is none, it gets its stretch when it has come up Z_MANY times or a later frame begins.
#define Z_MANY 12
int z_made, z_full = 8; static u16 wanted[256]; static int nwanted;
static inline int z_later(u32 pc) {
    u8 *m = &met[pc & 0x1fff]; if (z_made < z_full || exact || *m >= Z_MANY) return 0;
    if (!*m && nwanted < 256) wanted[nwanted++] = pc; ++*m; return 1;
}
int z80_ahead(void) {       // one of them; 0: there are no more
    while (nwanted) {
        u32 pc = wanted[--nwanted]; met[pc & 0x1fff] = 0; if (z_table[pc] != z_new || z80.pc.w >= 0x4000) continue;
        u16 was = z80.pc.w; z_made = 0; z_translate(pc); z80.pc.w = was; return 1;
    }
    return 0;
}
void *z_translate(u32 pc) {
    static zi_t t[LONGEST]; static u8 need[LONGEST];
    int row = !exact && !rb(pc) && nops(pc, 16); if (row && rows[pc & 0x1fff] < 200) { rows[pc & 0x1fff]++; z80.pc.w = pc; return z_to_c; }
    if (z_later(pc)) { z80.pc.w = pc; return z_to_c; }
    if (nblk >= MAXB || end - cp < 4000 || far_end - far_cp < 2000 || nsites > MAXSITES - LONGEST * 4) start_again();
    int n = 0; u32 p = pc, top = (pc | 0x1fff) + 1; total = 0;
    while (n < LONGEST) {
        zi_t *i = &t[n]; look(p, i); if (p + i->len > top || by_stack(p, i->len) || (!row && !i->op && !i->pre && nops(p, 16))) break;
        if (!z_keep_r && i->op == 0xed && (i->op2 & 0xef) == 0x4f) z_keep_r = 1, start_again();       // (LD R,A and LD A,R)
        // code that keeps changing goes to the interpreter, unless it's only an operand
        int same = i->pre || i->op == 0xcb || i->op == 0xed ? 1 : 0;
        i->check = 0; int lone = i->op == 0 && i->len == 1 && rb(p) != 0;      // a prefix that does nothing: because of what comes behind it
        for (int b = 0; b < i->len + lone; b++) if (changed[(i->pc + b) & 0x1fff] >= 3 && (b <= same + lone || (i->pre && i->op == 0xcb && b == 3) || i->kind == K_COND || (i->kind == K_END && i->op != 0xc3 && i->op != 0xcd))) i->check |= 1 << b;
        if (i->check && toomany[i->pc & 0x1fff] >= 32) { i->check = 0; i->kind = K_STEPEND; i->uses = fALL; }
        n++; if (i->kind == K_STEPEND) { p += i->len; break; }
        total += i->cyc; p += i->len;
        if (i->kind == K_END || total > 170) break;
        if (i->kind == K_COND && (i->op & 0xc7) != 0xc0 && target(i) == pc) break;
    }
    if (!n) {       // (nobody keeps this one: the stack may be elsewhere the next time)
        static u32 none[4]; if (exact) return 0;
        u32 *save = cp; cp = none; li(V0, pc); jmp(z_short); nop(); cp = save; flush_icache(none, 16); return none;
    }
    zi_t *l = &t[n - 1]; int live = fALL;
    if (l->kind == K_OP || l->kind == K_STEP || l->kind == K_COND) live = live_at(p, 2); else if (l->kind == K_END && l->op != 0xc9 && l->op != 0xe9 && !bytes_change(l, 0, l->len)) live = live_at(target(l), 2);
    for (int k = n - 1; k >= 0; k--) {
        if (t[k].kind == K_COND) live |= (t[k].op & 0xc7) == 0xc0 ? fALL : live_at(target(&t[k]), 2);
        need[k] = z_exact ? fALL : live; live = (t[k].kind == K_COND ? live : live & ~t[k].sets) | t[k].uses;
        if (t[k].check) live = fALL;
    }
    // z80_entry.S runs in every round of a loop that asks the sound chip: no code goes where it lies in the instruction cache
    const u32 taken = 1624; u32 into = ((u32)cp - (u32)z_enter) & 0x3fff;
    if (into < taken) cp += (taken - into + 3) / 4; else if (into > 0x4000 - 384) cp += (0x4000 - into + taken + 3) / 4;
    if (!exact) w(0); u32 *start = cp, *sh = 0; if (exact) for (int k = 0; k < n; k++) if (t[k].check) return 0;
    int idle = !exact && (l->kind == K_COND || l->kind == K_END) ? waits(t, n) : 0; nlater = 0;
    int first = total - (l->kind == K_STEPEND ? 0 : l->cyc);     // the last one has to start with clocks left
    u32 *last = 0, *miss = 0;
    if (t[0].check) {
        int have = 0; for (int k = 0; k < nblk; k++) if (blk[k].lo == pc && blk[k].other) { have++; if (blk[k].other > last) last = blk[k].other; }
        if (have >= 6) { toomany[pc & 0x1fff]++; forget(pc); last = 0; }
        for (int b = 0; b < 4; b++) if (t[0].check >> b & 1) compare(pc, b, L_NEXT, pc, 0, 0);
    }
    // Too few clocks for it: a trap, and the word in front of the stretch says where it goes then (jit_entry.S). With compares before it, a branch.
    if (!exact) { if (t[0].check) { slti(AT, CYC, first + 1); sh = cp; w(BNE(AT, ZR)); nop(); } else { sh = cp; w(1u << 26 | CYC << 21 | 10 << 16 | (first + 1)); } }
    before = after = count = paid = waits_for = writes = 0; int open = 1; counts = l->kind == K_COND && target(l) == pc; for (int k = 0; k < n - 1; k++) counts &= adds_up(&t[k]);
    for (int k = 0; k < n; k++) {
        zi_t *i = &t[k]; before = after; after += i->cyc; count += i->r; next_pc = i->pc + i->len; cur = i; hl = i->x; int op = i->op;
        if (exact) { int c = i->kind == K_STEPEND ? 0 : i->cyc; paid = before + c; defer(L_STOP, i->pc, c, count - i->r); later[nlater - 1].cost = k && !i[-1].pre && i[-1].op == 0xfb; w(BLEZ(CYC)); addiu(CYC, CYC, -c); }
        if (k) for (int b = 0; b < 4; b++) if (i->check >> b & 1) compare(i->pc, b, L_EXIT, i->pc, paid - before, count - i->r), later[nlater - 1].cost = before;
        switch (i->kind) {
        case K_OP: one(i, need[k]); break;
        case K_STEP: li(A2, paid - before); jal(z_step); li(V0, i->pc); break;
        case K_STEPEND: refresh(count - i->r); if (paid != before) addiu(CYC, CYC, paid - before); jmp(z_stepend); li(V0, i->pc); open = 0; break;
        case K_COND:
            if (op == 0x10) { addiu(BC, BC, -0x100); andi(BC, BC, 0xffff); srl(AT, BC, 8); exit_if(BNE(AT, ZR), target(i), after + 5); }
            else if (op < 0x40) exit_if(cc_branch((op >> 3 & 7) - 4), target(i), after + 5);
            else if ((op & 7) == 2) exit_if(cc_branch(op >> 3 & 7), target(i), after);
            else {      // calls and returns: over it when the condition fails
                u32 b = inv(cc_branch(op >> 3 & 7)); u32 *skip = cp; w(b); nop();
                int extra = (op & 7) == 4 ? 7 : 6;
                if ((op & 7) == 4) { li(A1, next_pc); push(A1); } else { pop(V0); }
                if ((op & 7) == 4) exit_to(target(i), paid - after - extra, count, 0); else { refresh(count); jmp(z_jump); addiu(CYC, CYC, paid - after - extra); }
                patch(skip, cp);
            }
            break;
        case K_END:
            open = 0;
            if (op == 0xc9) { pop(V0); refresh(count); jmp(z_jump); addiu(CYC, CYC, paid - after); break; }
            if (op == 0xe9) { move(V0, hl); refresh(count); jmp(z_jump); addiu(CYC, CYC, paid - after); break; }
            if (op == 0xc3 || op == 0xcd) if (bytes_change(i, 1, 3)) { if (op == 0xcd) { li(A1, next_pc); push(A1); } imm16(V0, 1); refresh(count); jmp(z_jump); addiu(CYC, CYC, paid - after); break; }
            if (op == 0xcd || (op & 0xc7) == 0xc7) { li(A1, next_pc); push(A1); }
            if (idle && target(i) == pc) { refresh(count); if (paid != after) addiu(CYC, CYC, paid - after); li(A0, after); li(A1, count); li(A2, idle - 1); jmp(z_idle); li(V0, pc); }
            else { back = op != 0xcd && (op & 0xc7) != 0xc7 && target(i) <= i->pc; exit_to(target(i), paid - after, count, 0); }
            break;
        }
    }
    if (open) exit_to(p, paid - after, count, 0);
    // what was put off. Waits for the cartridge's bus must not make the last one start too late
    for (int k = 0; k < n; k++) if (t[k].kind == K_STEP) waits_for += 6;
    u32 *over = cp, *aside = far_cp; cp = far_cp;
    u32 *out = 0; if (!exact) { if (t[0].check) sh[-1] += waits_for, patch(sh, cp); else *sh += waits_for, start[-1] = (u32)cp; out = cp; jmp(z_short); li(V0, pc); }
    for (int k = 0; k < nlater; k++) {
        typeof(later[0]) *x = &later[k]; patch(x->at, cp);
        switch (x->kind) {
        case L_NEXT: if (!miss) { miss = cp; jmp(z_new); li(V0, pc); } else { jmp(miss); nop(); } break;
        case L_STOP: addiu(CYC, CYC, x->cyc); refresh(x->r); if (x->cost) { lui(V1, ((u32)&z80 + 0x8000) >> 16); li(V0, 1); IT(SB, V0, V1, (u32)&z80.ei_wait); }       // (no interrupt right behind EI)
            jal(z_stop); li(V0, x->pc); jmp(x->at); if (z_keep_r) addiu(R, R, -x->r); else nop(); break;       // (the next turn starts behind the jal)
        case L_STEP: if (x->cyc) addiu(CYC, CYC, x->cyc); refresh(x->r); jmp(z_stepend); li(V0, x->pc); break;
        case L_EXIT:
            if (idle && x->pc == pc) { refresh(x->r); if (x->cyc) addiu(CYC, CYC, x->cyc); li(A0, x->cost); li(A1, x->r); li(A2, idle - 1); jmp(z_idle); li(V0, pc); }
            else { back = x->back; exit_to(x->pc, x->cyc, x->r, x->at); }
            break;
        }
    }
    flush_icache(aside, (u8 *)cp - (u8 *)aside); far_cp = cp; cp = over; flush_icache(start, (u8 *)cp - (u8 *)start);
    for (int k = 0; k < n; k++) for (int b = 0; b < t[k].len; b++) if (changed[(t[k].pc + b) & 0x1fff] < 3) z_mem.mark[(t[k].pc + b) & 0x1fff] = 1;
    if (t[n - 1].op == 0 && t[n - 1].len == 1 && rb(p - 1)) { if (p < top && changed[p & 0x1fff] < 3) z_mem.mark[p & 0x1fff] = 1; p++; }
    z_blocks++; z_made++; if (exact) return start;
    blk[nblk++] = (zblock_t){ pc, p, start, miss, out }; shorts[pc & 0x1fff] = 0;
    if (last) { *last = 2u << 26 | ((u32)start >> 2 & 0x3ffffff); flush_icache(last, 4); } else z_table[pc] = start;
    return start;
}
#undef z_translate
static __attribute__((noinline)) void make_twin(u32 pc) {
    if (z_table[pc] == z_new) return; u32 f = z_flushes; exact = 1; z_twins++; u32 *c = z_translate(pc); exact = 0; if (!c || f != z_flushes) return;
    for (int i = 0; i < nblk; i++) if (blk[i].lo == pc && blk[i].out) { if (blk[i].code[-1] == (u32)blk[i].out) blk[i].code[-1] = (u32)c; *blk[i].out = 2u << 26 | ((u32)c >> 2 & 0x3ffffff); flush_icache(blk[i].out, 4); }
}
// from z_link: the exit whose jal is at site
void *z_do_link(u32 *site) {
    u32 f = z_flushes, pc = site[2] & 0xffff; void *c = z_table[pc] == z_new ? z_translate(pc) : z_table[pc]; if (f != z_flushes || z_table[pc] == z_new) return c;
    *site = 2u << 26 | ((u32)c >> 2 & 0x3ffffff); flush_icache(site, 4);
    u32 *b = site - (site[2] >> 16); s32 far_ = (u32 *)c - b - 1; if (b != site && far_ == (s16)far_) *b = (*b & 0xffff0000) | (far_ & 0xffff), flush_icache(b, 4);
    return c;
}
// From z_trap: the trap at `at` was sprung. 0: it goes on there, else a marked byte was written and it stops behind that instruction.
u32 z_trap_regs[32];
site_t *zc_trap(u32 *at) {
    int lo = 0, hi = nsites; while (hi - lo > 1) { int k = (lo + hi) / 2; if (sites[k].at <= at) lo = k; else hi = k; }
    site_t *q = &sites[lo]; assertf(nsites && q->at == at, "z80: trap at %p %08lx, %d places", at, *at, nsites);
    if (q->kind == S_SMC) { z_trap_regs[A0] = q->a ? z_trap_regs[q->a] : q->d; return q; }
    // this place gets at other things too: by way of here from now on. (The word behind the trap is in the jump's slot and does no harm.)
    int wide = q->kind != S_RD && q->kind != S_WR; u32 *save = cp, *to = far_cp; int full = far_end - to < 2 * FAR_WORDS; if (full) to = far_end - FAR_WORDS; cp = to; u32 *over = at + (q->kind == S_RD ? 3 : q->kind == S_WR ? 5 : q->kind == S_WR16 ? q->d ? 9 : 5 : 6);
    if (q->a == SP) andi(SP, SP, 0xffff); andi(A0, q->a, 0xffff);
    if (q->kind >= S_WR) {
        move(A1, q->s); jal(wide ? z_wr16 : z_wr); li(A2, q->cyc); jmp(over); nop(); jmp(at + 2); addu(AT, BASE, A0);     // (the RAM, or its mirror: z_wr comes back two further on)
    } else {
        sltiu(AT, A0, wide ? 0x1fff : 0x2000); u32 *b = cp; w(BEQ(AT, ZR)); addu(AT, BASE, A0); jmp(at + 2); nop(); patch(b, cp);
        jal(wide ? z_rd16 : z_rd); li(A2, q->cyc); if (q->kind == S_POP) { move(q->s, V0); addiu(SP, SP, 2); jmp(over + 1); andi(SP, SP, 0xffff); } else { jmp(over); move(q->s, V0); if (q->s == V0) nop(); }
    }
    assertf(cp - to <= FAR_WORDS, "z80: far"); flush_icache(to, (u8 *)cp - (u8 *)to); if (full) { cp = save; z_trap_regs[31] = (u32)to; return 0; }      // (only this time: no room to keep it)
    far_cp = cp; cp = save; *at = 3u << 26 | ((u32)to >> 2 & 0x3ffffff); flush_icache(at, 4); return 0;
}
_Static_assert(__builtin_offsetof(site_t, cyc) == 4 && __builtin_offsetof(site_t, pc) == 6 && __builtin_offsetof(site_t, r) == 10, "z_trap in z80_entry.S has these");
// marked bytes from a on were written, one or two
static void drop(u32 a) {
    z_changes++; if (changed[a] < 255) changed[a]++;
    int left = z_mem.mark[a] == 2; z_mem.mark[a] = 0; if (left) return;
    u32 lo = a, hi = a + 1;
    #define LO(i) (blk[i].lo & 0x1fffu)
    #define HI(i) (LO(i) + blk[i].hi - blk[i].lo)
    for (int i = 0; i < nblk; i++) if (a >= LO(i) && a < HI(i)) { if (LO(i) < lo) lo = LO(i); if (HI(i) > hi) hi = HI(i); forget(blk[i].lo); i = -1; }
    // a sound program is written over byte by byte: what no other stretch holds needs no look any more (2; it still counts
    // as changed when it's written)
    if (hi > 0x2000) hi = 0x2000;
    u8 held[256]; if (hi - lo > sizeof held) lo = a, hi = a + 1;
    memset(held, 0, hi - lo);
    for (int i = 0; i < nblk; i++) if (LO(i) < hi && HI(i) > lo) for (u32 k = LO(i) > lo ? LO(i) : lo; k < hi && k < HI(i); k++) held[k - lo] = 1;
    for (u32 k = lo; k < hi; k++) if (z_mem.mark[k] && !held[k - lo]) z_mem.mark[k] = 2;
    z_mem.mark[a] = 0;
}
void z_code_written(u32 a) { if (z_mem.mark[a & 0x1fff]) drop(a & 0x1fff); if (z_mem.mark[(a + 1) & 0x1fff]) drop((a + 1) & 0x1fff); }
// the 68000 wrote here
void z80_poked(u32 a) { if (z_mem.mark[a]) drop(a); }

// ---- for z80_entry.S ----
u32 zc_rd(u32 a) { return (a & 0xffff) < 0x4000 ? z80_ram[a & 0x1fff] : z80_read_ext(a & 0xffff); }
void zc_wr(u32 a, u32 v) { a &= 0xffff; if (a < 0x4000) { a &= 0x1fff; if (z80_ram[a] != (u8)v) { z80_ram[a] = v; z80_poked(a); } } else z80_write_ext(a, v & 0xff); }
u32 zc_rd16(u32 a) { u32 l = zc_rd(a); return l | zc_rd(a + 1) << 8; }
void zc_wr16(u32 a, u32 v) { zc_wr(a, v & 0xff); zc_wr(a + 1, v >> 8 & 0xff); }
void zc_step(s32 left) { z80.cycles += left; z80_stop = z80.cycles - 1; z80_interp(); z80_stop = 0; }
void *zc_stepend(void) {     // block copies go on until they are done
    u32 pc = z80.pc.w;
    // LDIR into work memory: all but the last byte here (the last one sets the flags)
    if (pc < 0x1fff && z80_ram[pc] == 0xed && z80_ram[pc + 1] == 0xb0)
        while (z80.bc.w > 1 && z80.cycles > 24 && (z80.hl.w < 0x8000 || z80.cycles <= z80_lim) && z80.de.w < 0x4000) {
            u32 from = z80.hl.w, to = z80.de.w & 0x1fff; if (to == pc || to == pc + 1) break;
            u32 v = from < 0x4000 ? z80_ram[from & 0x1fff] : z80_read_ext(from); if (z80_ram[to] != v) { z80_ram[to] = v; if (z_mem.mark[to]) drop(to); }
            z80.hl.w++; z80.de.w++; z80.bc.w--; z80.r += 2; z80.cycles -= 21;
        }
    do { z80_stop = z80.cycles - 1; z80_interp(); } while (z80.pc.w == pc && z80.cycles > 0 && !z80.halted);
    z80_stop = 0; pc = z80.pc.w;
    return z80.cycles > 0 && !z80.halted && !(z80.irq && z80.iff1) && !z80.ei_wait && pc < 0x4000 && z_table[pc] != z_new ? z_table[pc] : 0;     // straight on where it goes on
}
u32 fm_wait(u32 t);
void zc_idle(s32 c, u32 r, int fm) {
    s32 n = z80.cycles; if (n <= 0) return;
    if (fm) { u32 now = md.z80_t - z80.cycles * 15, w_ = fm_wait(now) / 15; if (w_ < (u32)n) n = w_; if (n <= c * 2) return; n -= c * 2; }
    n /= c; z80.cycles -= n * c; z80.r += n * r;
}
// The usual way into translated code and out of it is z80_run in z80_entry.S. It comes here for the rest: at once,
// after a stretch (fresh is 0 then), or when too few clocks are left for the next one (z_run_few).
// 1: when there were too few clocks for the next stretch: to the end of the turn. 0: when it's by the stack: past that.
static int few(void) {
    u32 pc = z80.pc.w;
    if (pc < 0x4000 && by_stack(pc, 4)) { if (z80.cycles <= 0) return 1; do { z80_stop = z80.cycles - 1; z80_interp(); } while (z80.cycles > 0 && !z80.halted && !(z80.irq && z80.iff1) && by_stack(z80.pc.w, 4)); z80_stop = 0; return z80.cycles <= 0; }
    if (pc < 0x4000 && shorts[pc & 0x1fff] < z_few && ++shorts[pc & 0x1fff] == z_few) make_twin(pc);
    z80_interp(); return 1;
}
void z_run_on(s32 fresh) {
    if (fresh && z80.cycles < 12 && !(z_resume && z_resume_pc == z80.pc.w)) { z80_interp(); return; }       // (not worth the way into translated code and out of it)
    while (z80.cycles > 0) {
        u32 pc = z80.pc.w;
        if ((z80.irq && z80.iff1) || z80.halted || pc >= 0x4000) {
            // (no sound program is there, but one that has crashed can get there: some of it at a time)
            if (pc >= 0x4000 && !z80.irq && !z80.halted) { z80_stop = z80.cycles > 200 ? z80.cycles - 200 : 0; z80_interp(); z80_stop = 0; }
            else { z80_stop = z80.irq ? z80.cycles - 1 : 0; if (z80_stop < 0) z80_stop = 0; z80_interp(); z80_stop = 0; }
            continue;
        }
        z80.ei_wait = 0; if (z_resume && z_resume_pc == pc) { u32 *c = z_resume; z_resume = 0; if (z_enter(c) && few()) return; continue; }
        if (!z80_ram[pc & 0x1fff] && z_table[pc] == z_new) { int n = nops(pc, (z80.cycles + 3) / 4); if (n) { z80.pc.w = pc + n; z80.r += n; z80.cycles -= n * 4; continue; } }
        // Turns end anywhere. A stretch from every such place would soon fill the memory, so up to the next jump or known
        // stretch the interpreter goes on, unless it is a place that comes up again and again.
        if (z_table[pc] == z_new && ((cold[pc & 0x1fff] < z_cold && ++cold[pc & 0x1fff]) || z_later(pc))) {
            u32 q;
            do { q = z80.pc.w; z80_stop = z80.cycles - 1; z80_interp(); } while (z80.cycles > 0 && !z80.halted && !z80.ei_wait && !(z80.irq && z80.iff1) && z80.pc.w < 0x4000 && z_table[z80.pc.w] == z_new && ((u16)(z80.pc.w - q - 1) < 4 || z_later(z80.pc.w)) && (z80_ram[z80.pc.w & 0x1fff] || !nops(z80.pc.w, 16)));
            z80_stop = 0; if (z80.cycles <= 0) return;
            pc = z80.pc.w; if (z80.halted || z80.ei_wait || (z80.irq && z80.iff1) || pc >= 0x4000) continue;
        }
        if (z_table[pc] == z_new && by_stack(pc, 4)) { if (few()) return; continue; }
        if (z_enter(z_table[pc] == z_new ? z_translate(pc) : z_table[pc]) && few()) return;
    }
}
void z_run_few(void) { if (!few()) z_run_on(0); }

// For the screen after a crash (crash.c). (Not a function in here: that alone changed what the compiler makes of others.)
asm(".globl z_blk, z_nblk, z_base, z_end\n z_blk = blk\n z_nblk = nblk\n z_base = base\n z_end = far_end");

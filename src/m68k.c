// A small 68000 interpreter. It runs every instruction, and the translator
// falls back on it for the rare ones. Timing is the 68000's, without waits.
#include "m68k.h"

#ifndef N64
m68k_t cpu68k;      // on the N64 it lies in the translated code's frame (jit_entry.S)
#endif
#define C (&cpu68k)
#define D(n) C->r[n]
#define A(n) C->r[8+(n)]
#define SP C->r[15]

void m68k_set_ccr(u32 s) {
    C->fx = s >> 4 & 1; C->fn = (s & 8) << 28; C->fz = !(s & 4); C->fv = (s & 2) << 30; C->fc = s & 1;
}
u32 m68k_get_sr(void) { return m68k_sr(); }
void m68k_set_sr(u32 s) {
    int sup = s >> 13 & 1;
    if (sup != C->super) { u32 t = SP; SP = C->othersp; C->othersp = t; C->super = sup; }
    C->trace = s >> 15 & 1; C->imask = s >> 8 & 7;
    m68k_set_ccr(s);
}

static u32 r32(u32 a) { u32 h = bus_r16(a) << 16; return h | bus_r16(a + 2); }
static void w32(u32 a, u32 v) { bus_w16(a, v >> 16); bus_w16(a + 2, v & 0xffff); }
static u32 rd(u32 a, int sz) { return sz == 0 ? bus_r8(a) : sz == 1 ? bus_r16(a) : r32(a); }
static void wr(u32 a, u32 v, int sz) { if (sz == 0) bus_w8(a, v & 0xff); else if (sz == 1) bus_w16(a, v & 0xffff); else w32(a, v); }
#ifdef N64
u32 jit_fetch(u32 pc);
static u32 f16(void) { u32 a = C->pc; C->pc = a + 2; return jit_fetch(a); }
#else
static u32 f16(void) { u32 v = bus_r16(C->pc); C->pc += 2; return v; }
#endif
static u32 f32(void) { u32 h = f16() << 16; return h | f16(); }
#ifdef N64
// interrupts go straight to the memory
extern u8 *jit_ram, spy; extern const u8 *jit_rom;
#define IN_RAM(a) ((a) << 8 >= 0xe0000000u && !((a) & 1))
#define FAST_R16(a) (IN_RAM(a) && !spy ? *(u16 *)(jit_ram + ((a) & 0xffff)) : bus_r16(a))
static void push32(u32 v) { SP -= 4; u32 a = SP; if (IN_RAM(a) && (a & 0xffff) < 0xfffe && !spy) { u16 *p = (u16 *)(jit_ram + (a & 0xffff)); p[0] = v >> 16; p[1] = v; } else w32(a, v); }
static void push16(u32 v) { SP -= 2; if (IN_RAM(SP) && !spy) *(u16 *)(jit_ram + (SP & 0xffff)) = v; else bus_w16(SP, v); }
#define VECTOR(n) (*(u32 *)(jit_rom + (n) * 4))
#else
#define FAST_R16 bus_r16
static void push32(u32 v) { SP -= 4; w32(SP, v); }
static void push16(u32 v) { SP -= 2; bus_w16(SP, v); }
#define VECTOR(n) r32((n) * 4)
#endif

static const u32 MASK[3] = { 0xff, 0xffff, 0xffffffff };
static const u8  SHL[3]  = { 24, 16, 0 };
#define SX(v, sz) ((u32)((s32)((v) << SHL[sz]) >> SHL[sz]))   // sign-extend

void m68k_exception(int vec, u32 pc) {
    u32 sr = m68k_sr();
    if (C->super) C->trace = 0; else m68k_set_sr((sr | 0x2000) & 0x7fff);
    push32(pc); push16(sr);
    C->pc = VECTOR(vec);
}
__attribute__((weak)) struct md_wide md_wide; __attribute__((weak)) void md_settle(void) {}       // see lines.c
int m68k_take_irq(void) {
    int l = C->irq;
    if (l <= C->imask && l != 7) return 0;
    if (md_wide.on) { md_settle(); l = C->irq; if (l <= C->imask && l != 7) return 0; }
    if (!l) return 0;
    if (C->stopped) C->cycles -= 8;         // it takes longer to come out of STOP
    C->stopped = 0;
    m68k_exception(24 + l, C->pc);
    C->imask = l;
    bus_irq_ack(l);
    return 1;
}
void m68k_reset(void) {
    for (int i = 0; i < 16; i++) C->r[i] = 0;
    C->super = 1; C->trace = 0; C->imask = 7; C->stopped = 0; C->irq = 0; C->othersp = 0;
    m68k_set_ccr(0);
    SP = r32(0); if ((s32)(SP ^ SP << 1) < 0) SP &= 0xffffff;       // (the upper byte stays, FIFA Soccer compares it; the translator can't have 40 to BF there)
    C->pc = r32(4);
}

int m68k_ea_cycles(int ea, int sz) {
    static const u8 t[12] = { 0, 0, 4, 4, 6, 8, 10, 8, 12, 8, 10, 4 };
    int m = ea >> 3 & 7, i = m < 7 ? m : 7 + (ea & 7);
    if (i > 11) return -1;
    return t[i] + (sz == 2 && i >= 2 ? 4 : 0);
}
#define EAC(ea, sz) m68k_ea_cycles(ea, sz)

static u32 index_ea(u32 base) {
    u32 x = f16(); u32 r = C->r[x >> 12];
    if (!(x & 0x800)) r = SX(r, 1);
    return base + r + SX(x & 0xff, 0);
}
// address of a memory operand; steps (An)+ and -(An)
// A MOVE of a word at a fixed odd address ends with exception 3, and the bus never sees that address: the place in the ROM that is
// used instead changes nothing. From a register the word below is taken, as translated code does it (at_odd in jit.c): a program
// must not depend on who runs it.
static struct { u8 met, how; u32 at, pc; } odd;
static __attribute__((noinline)) u32 odd_fixed(u32 a) {
    u32 op = bus_r16(odd.pc); if ((op >> 12 & ~1) != 2) return a;
    int from = (op & 0x3e) == 0x38 && C->pc == odd.pc + (op & 1 ? 6 : 4); if (!from && (op & 0xdc0) != 0x1c0) return a;       // the first address or the second
    if (!odd.met) odd.met = 1, odd.at = a, odd.how = from ? 0x10 : 0; return 0;
}
static u32 ea_addr(int ea, int sz) {
    int n = ea & 7; u32 a; int st = sz == 0 ? (n == 7 ? 2 : 1) : 2 << (sz - 1);
    switch (ea >> 3 & 7) {
    case 2: return A(n);
    case 3: a = A(n); A(n) += st; return a;
    case 4: return A(n) -= st;
    case 5: a = A(n); return a + SX(f16(), 1);
    case 6: return index_ea(A(n));
    default:
        switch (n) {
        case 0: a = f16(); a = SX(a, 1); return __builtin_expect(a & 1, 0) ? odd_fixed(a) : a;
        case 1: a = f32(); return __builtin_expect(a & 1, 0) ? odd_fixed(a) : a;
        case 2: a = C->pc; return a + SX(f16(), 1);
        case 3: return index_ea(C->pc);
        }
    }
    return 0;
}
static u32 ea_read(int ea, int sz) {
    int m = ea >> 3 & 7;
    if (m < 2) return C->r[ea & 15] & MASK[sz];
    if (ea == 0x3c) return sz == 2 ? f32() : f16() & MASK[sz];
    return rd(ea_addr(ea, sz), sz);
}
static void dreg(int n, u32 v, int sz) { D(n) = (D(n) & ~MASK[sz]) | (v & MASK[sz]); }
static void ea_write(int ea, u32 v, int sz) {
    if ((ea >> 3 & 7) == 0) dreg(ea & 7, v, sz); else wr(ea_addr(ea, sz), v, sz);
}
// read-modify-write: fetch keeps the address for the write back
static u32 rmw_a;
static u32 rmw_r(int ea, int sz) {
    if ((ea >> 3 & 7) == 0) return D(ea & 7) & MASK[sz];
    rmw_a = ea_addr(ea, sz); return rd(rmw_a, sz);
}
static void rmw_w(int ea, u32 v, int sz) {
    if ((ea >> 3 & 7) == 0) dreg(ea & 7, v, sz); else wr(rmw_a, v, sz);
}

static void logic(u32 v, int sz) { C->fn = C->fz = SX(v, sz); C->fc = C->fv = 0; }
static u32 add(u32 a, u32 b, int sz) {      // a + b
    a <<= SHL[sz]; b <<= SHL[sz]; u32 r = a + b;
    C->fc = C->fx = r < a; C->fv = (a ^ r) & (b ^ r) & 0x80000000; C->fn = C->fz = r;
    return r >> SHL[sz];
}
static u32 cmp(u32 a, u32 b, int sz) {      // a - b
    a <<= SHL[sz]; b <<= SHL[sz]; u32 r = a - b;
    C->fc = a < b; C->fv = (a ^ b) & (a ^ r) & 0x80000000; C->fn = C->fz = r;
    return r >> SHL[sz];
}
static u32 sub(u32 a, u32 b, int sz) { u32 r = cmp(a, b, sz); C->fx = C->fc; return r; }
static u32 addx(u32 a, u32 b, int sz) {
    a &= MASK[sz]; b &= MASK[sz]; u64 t = (u64)a + b + C->fx; u32 r = (u32)t & MASK[sz];
    C->fc = C->fx = t >> (sz == 0 ? 8 : sz == 1 ? 16 : 32) & 1;
    C->fv = ((a ^ r) & (b ^ r)) << SHL[sz] & 0x80000000; C->fn = r << SHL[sz]; C->fz |= r;
    return r;
}
static u32 subx(u32 a, u32 b, int sz) {
    a &= MASK[sz]; b &= MASK[sz]; u64 t = (u64)a - b - C->fx; u32 r = (u32)t & MASK[sz];
    C->fc = C->fx = t >> 63;
    C->fv = ((a ^ b) & (a ^ r)) << SHL[sz] & 0x80000000; C->fn = r << SHL[sz]; C->fz |= r;
    return r;
}
static u32 abcd(u32 a, u32 b) {
    u32 ss = a + b + C->fx, bc = ((a & b) | (~ss & (a | b))) & 0x88, dc = (((ss + 0x66) ^ ss) & 0x110) >> 1;
    u32 corf = (bc | dc) - ((bc | dc) >> 2), r = ss + corf;
    C->fc = C->fx = (bc | (ss & ~r)) >> 7 & 1; C->fv = (~ss & r) << 24 & 0x80000000;
    r &= 0xff; C->fz |= r; C->fn = r << 24; return r;
}
static u32 sbcd(u32 a, u32 b) {             // a - b
    u32 dd = a - b - C->fx, bc = ((~a & b) | (dd & ~a) | (dd & b)) & 0x88, corf = bc - (bc >> 2), r = dd - corf;
    C->fc = C->fx = (bc | (~dd & r)) >> 7 & 1; C->fv = (dd & ~r) << 24 & 0x80000000;
    r &= 0xff; C->fz |= r; C->fn = r << 24; return r;
}
static int cond(int c) {
    u32 n = C->fn >> 31, z = C->fz == 0, v = C->fv >> 31, k = C->fc; int r;
    switch (c >> 1) {
    case 0: r = 1; break;            case 1: r = !k && !z; break;
    case 2: r = !k; break;           case 3: r = !z; break;
    case 4: r = !v; break;           case 5: r = !n; break;
    case 6: r = n == v; break;       default: r = n == v && !z; break;
    }
    return r ^ (c & 1);
}
static u32 shift(int type, int left, u32 v, int cnt, int sz) {
    int bits = 8 << sz; u32 m = MASK[sz], top = 1u << (bits - 1); v &= m;
    C->fv = 0;
    if (!cnt) { C->fc = type == 2 ? C->fx : 0; C->fn = C->fz = SX(v, sz); return v; }
    u32 c = 0, x = C->fx;
    for (int i = 0; i < cnt; i++) {
        if (left) {
            c = (v & top) != 0; u32 o = v; v = v << 1 & m;
            if (type == 0) { if ((o ^ v) & top) C->fv = 0x80000000; }
            else if (type == 2) { v |= x; x = c; }
            else if (type == 3) v |= c;
        } else {
            c = v & 1; u32 o = v; v >>= 1;
            if (type == 0) v |= o & top;
            else if (type == 2) { if (x) v |= top; x = c; }
            else if (type == 3 && c) v |= top;
        }
    }
    C->fc = c; if (type != 3) C->fx = c;
    C->fn = C->fz = SX(v, sz);
    return v;
}
static int popc(u32 v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
static int divu_cycles(u32 a, u32 b) {
    if (a >> 16 >= b) return 10;
    int c = 38; u32 h = b << 16;
    for (int i = 0; i < 15; i++) {
        u32 t = a; a <<= 1;
        if (t & 0x80000000) a -= h; else { c += 2; if (a >= h) { a -= h; c--; } }
    }
    return c * 2;
}
static int divs_cycles(s32 a, s16 b) {
    int c = 6; u32 ua = a < 0 ? -(u32)a : a, ub = b < 0 ? -b : b;
    if (a < 0) c++;
    if (ua >> 16 >= ub) return (c + 2) * 2;
    u32 q = ua / ub; c += 55;
    if (b >= 0) c += a >= 0 ? -1 : 1;
    for (int i = 0; i < 15; i++) { if (!(q & 0x8000)) c++; q <<= 1; }
    return c * 2;
}
static int illegal(int vec) { m68k_exception(vec, C->pc - 2); return 34; }
static int privileged(void) { return illegal(8); }

static int movem(u32 op) {
    int ea = op & 63, sz = 1 + (op >> 6 & 1), n = 0, st = 2 * sz, m = ea >> 3 & 7; u32 list = f16(), a;
    if (op & 0x400) {   // memory to registers
        int c = 8 + EAC(ea, 1);
        a = m == 3 ? A(ea & 7) : ea_addr(ea, sz);
        for (int i = 0; i < 16; i++) if (list >> i & 1) { u32 v = rd(a, sz); C->r[i] = SX(v, sz); a += st; n++; }
        if (m == 3) A(ea & 7) = a;
        return c + n * 4 * sz;
    }
    if (m == 4) {
        a = A(ea & 7);
        for (int i = 0; i < 16; i++) if (list >> i & 1) { a -= st; wr(a, C->r[15 - i], sz); n++; }
        A(ea & 7) = a;
        return 8 + n * 4 * sz;
    }
    a = ea_addr(ea, sz);
    for (int i = 0; i < 16; i++) if (list >> i & 1) { wr(a, C->r[i], sz); a += st; n++; }
    return 4 + EAC(ea, 1) + n * 4 * sz;
}
static int bitop(int t, int ea, u32 bit, int c_ea) {
    // t: 0 btst 1 bchg 2 bclr 3 bset
    if (ea >> 3 == 0) {
        u32 b = 1u << (bit & 31); C->fz = D(ea) & b;
        if (t == 1) D(ea) ^= b; else if (t == 2) D(ea) &= ~b; else if (t == 3) D(ea) |= b;
        int hi = (bit & 31) > 15;
        return t == 0 ? 6 : t == 2 ? 8 + 2 * hi : 6 + 2 * hi;
    }
    u32 b = 1u << (bit & 7), v = t ? rmw_r(ea, 0) : ea_read(ea, 0); C->fz = v & b;
    if (t) rmw_w(ea, t == 1 ? v ^ b : t == 2 ? v & ~b : v | b, 0);
    return (t ? 8 : 4) + c_ea;
}

// the few that interrupts need, away from the big function below: 0 if it isn't one of them
int m68k_quick(u32 op) {
    if (!C->super) return 0;
    if (op == 0x4e73) { u32 v = FAST_R16(SP), h = FAST_R16(SP + 2), a = h << 16 | FAST_R16(SP + 4); SP += 6; m68k_set_sr(v & 0xa71f); C->pc = a; return 20; }
    if (op == 0x46fc) { u32 v = bus_r16(C->pc + 2); C->pc += 4; m68k_set_sr(v & 0xa71f); return 16; }
    return 0;
}
// a program at an odd address: exception 3 with its longer frame; if that leads to one as well the 68000 stands still for good
static __attribute__((noinline, cold)) int odd_pc(void) {
    u32 at = C->pc, sr = C->super; m68k_exception(3, at); push16(0); push32(at); push16(sr ? 0x16 : 0x12);
    if (C->pc & 1) C->pc &= ~1, C->stopped = 1, C->imask = 7;
    return 50;
}
static __attribute__((noinline)) int odd_done(u32 pc) {
    u32 sr = C->super, op = bus_r16(pc); odd.met = 0; m68k_exception(3, C->pc); push16(op); push32(odd.at); push16(odd.how | 8 | (sr ? 5 : 1));
    if (C->pc & 1 || SP & 1) C->pc &= ~1, C->stopped = 1, C->imask = 7;
    return 50;
}
static int step(void);
int m68k_step(void) {
    if (__builtin_expect(C->pc & 1, 0)) return odd_pc();
    u32 at = odd.pc = C->pc; int c = step(); return __builtin_expect(odd.met, 0) ? odd_done(at) : c;
}
static __attribute__((always_inline)) inline int step(void) {
    u32 op = f16(), v, a; int ea = op & 63, m = ea >> 3, n = ea & 7, rx = op >> 9 & 7, sz = op >> 6 & 3, c;
    switch (op >> 12) {
    case 0:
        if (op & 0x100) {
            if (m == 1) {       // MOVEP
                a = A(n) + SX(f16(), 1); int l = op >> 6 & 1, cnt = l ? 4 : 2;
                if (op & 0x80) { for (int i = 0; i < cnt; i++) bus_w8(a + 2 * i, D(rx) >> (8 * (cnt - 1 - i)) & 0xff); }
                else { v = 0; for (int i = 0; i < cnt; i++) v = v << 8 | bus_r8(a + 2 * i); dreg(rx, v, l + 1); }
                return l ? 24 : 16;
            }
            c = bitop(sz, ea, D(rx), EAC(ea, 0));
            return ea == 0x3c ? 10 : c;
        }
        if (rx == 4) { v = f16(); return bitop(sz, ea, v & 0xff, EAC(ea, 0)) + 4; }
        if (rx == 7) return illegal(4);
        if (ea == 0x3c) {
            v = f16();
            if (sz == 0) { u32 s = m68k_get_sr(); v &= 0xff; m68k_set_ccr(rx == 0 ? s | v : rx == 1 ? s & v : s ^ v); return 20; }
            if (!C->super) { C->pc -= 2; return privileged(); }
            u32 s = m68k_get_sr(); m68k_set_sr((rx == 0 ? s | v : rx == 1 ? s & v : s ^ v) & 0xa71f); return 20;
        }
        if (sz == 3) return illegal(4);
        v = sz == 2 ? f32() : f16() & MASK[sz];
        c = m == 0 ? (sz == 2 ? 16 : 8) : (sz == 2 ? 20 : 12) + EAC(ea, sz);
        if (rx == 6) {
            u32 w = ea_read(ea, sz); cmp(w, v, sz);
            return m == 0 ? (sz == 2 ? 14 : 8) : (sz == 2 ? 12 : 8) + EAC(ea, sz);
        }
        a = rmw_r(ea, sz);
        switch (rx) {
        case 0: v |= a; logic(v, sz); break;  case 1: v &= a; logic(v, sz); break;
        case 2: v = sub(a, v, sz); break;     case 3: v = add(a, v, sz); break;
        case 5: v ^= a; logic(v, sz); break;
        }
        rmw_w(ea, v, sz); return c;
    case 1: case 2: case 3: {
        sz = op >> 12 == 1 ? 0 : op >> 12 == 3 ? 1 : 2;
        int dm = op >> 6 & 7, de = dm << 3 | rx;
        c = 4 + EAC(ea, sz);
        v = ea_read(ea, sz);
        if (dm == 1) { A(rx) = SX(v, sz); return c; }
        logic(v, sz);
        ea_write(de, v, sz);
        return c + EAC(de, sz) - (dm == 4 ? 2 : 0);
    }
    case 4:
        if (op & 0x100) {
            if (sz == 3) { A(rx) = ea_addr(ea, 2); static const u8 t[12] = { 0,0,4,0,0,8,12,8,12,8,12,0 }; return t[m < 7 ? m : 7 + n]; }
            if (sz == 2) {      // CHK
                c = 10 + EAC(ea, 1); s16 lim = ea_read(ea, 1), x = D(rx); C->fz = x; C->fv = C->fc = 0;
                if (x < 0 || x > lim) { C->fn = x < 0 ? 0x80000000 : 0; int k = x > lim ? 38 : 40; m68k_exception(6, C->pc); return k + EAC(ea, 1); }
                C->fn = 0; return c;
            }
            return illegal(4);
        }
        switch (op >> 9 & 7) {
        case 0:
            if (sz == 3) { v = m68k_get_sr(); if (m) { a = ea_addr(ea, 1); bus_w16(a, v); return 8 + EAC(ea, 1); } dreg(n, v, 1); return 6; }
            a = rmw_r(ea, sz); v = subx(0, a, sz); rmw_w(ea, v, sz); goto unary;
        case 1:
            if (sz == 3) return illegal(4);
            rmw_r(ea, sz); logic(0, sz); rmw_w(ea, 0, sz); goto unary;
        case 2:
            if (sz == 3) { c = 12 + EAC(ea, 1); m68k_set_ccr(ea_read(ea, 1)); return c; }
            a = rmw_r(ea, sz); v = sub(0, a, sz); rmw_w(ea, v, sz); goto unary;
        case 3:
            if (sz == 3) { if (!C->super) return privileged(); c = 12 + EAC(ea, 1); m68k_set_sr(ea_read(ea, 1) & 0xa71f); return c; }
            a = rmw_r(ea, sz); v = ~a & MASK[sz]; logic(v, sz); rmw_w(ea, v, sz);
        unary:
            return m == 0 ? (sz == 2 ? 6 : 4) : (sz == 2 ? 12 : 8) + EAC(ea, sz);
        case 4:
            if (sz == 0) { a = rmw_r(ea, 0); v = sbcd(0, a); rmw_w(ea, v, 0); return m ? 8 + EAC(ea, 0) : 6; }
            if (sz == 1) {
                if (m == 0) { D(n) = D(n) << 16 | D(n) >> 16; logic(D(n), 2); return 4; }
                a = ea_addr(ea, 2); push32(a);
                static const u8 t[12] = { 0,0,12,0,0,16,20,16,20,16,20,0 }; return t[m < 7 ? m : 7 + n];
            }
            if (m == 0) { v = sz == 2 ? SX(D(n) & 0xff, 0) : SX(D(n), 1); dreg(n, v, sz - 1); logic(v, 2); return 4; }
            return movem(op);
        case 5:
            if (sz == 3) {
                if (ea == 0x3c) return illegal(4);
                v = rmw_r(ea, 0); logic(v, 0); if (!m) rmw_w(ea, v | 0x80, 0); return m ? 10 + EAC(ea, 0) : 4;      // (the Genesis' bus loses TAS' write)
            }
            c = 4 + EAC(ea, sz); logic(ea_read(ea, sz), sz); return c;
        case 6: return movem(op);
        case 7:
            if (sz == 2) { static const u8 t[12] = { 0,0,16,0,0,18,22,18,20,18,22,0 }; a = ea_addr(ea, 2); push32(C->pc); C->pc = a; return t[m < 7 ? m : 7 + n]; }
            if (sz == 3) { static const u8 t[12] = { 0,0,8,0,0,10,14,10,12,10,14,0 }; C->pc = ea_addr(ea, 2); return t[m < 7 ? m : 7 + n]; }
            switch (m) {
            case 0: case 1: m68k_exception(32 + (op & 15), C->pc); return 34;
            case 2: v = A(n); push32(n == 7 ? v - 4 : v); A(n) = SP; SP += SX(f16(), 1); return 16;
            case 3: SP = A(n); v = r32(SP); SP += 4; A(n) = v; return 12;
            case 4: if (!C->super) return privileged(); C->othersp = A(n); return 4;
            case 5: if (!C->super) return privileged(); A(n) = C->othersp; return 4;
            case 6:
                switch (n) {
                case 0: if (!C->super) return privileged(); return 132;
                case 1: return 4;
                case 2: if (!C->super) return privileged(); m68k_set_sr(f16() & 0xa71f); C->stopped = 1; return 4;
                case 3: if (!C->super) return privileged(); v = bus_r16(SP); a = r32(SP + 2); SP += 6; m68k_set_sr(v & 0xa71f); C->pc = a; return 20;
                case 5: C->pc = r32(SP); SP += 4; return 16;
                case 6: if (C->fv >> 31) { m68k_exception(7, C->pc); return 34; } return 4;
                case 7: m68k_set_ccr(bus_r16(SP)); C->pc = r32(SP + 2); SP += 6; return 20;
                }
            }
        }
        return illegal(4);
    case 5:
        if (sz == 3) {
            if (m == 1) {
                a = C->pc; v = SX(f16(), 1);
                if (cond(op >> 8 & 15)) return 12;
                u32 k = (D(n) - 1) & 0xffff; dreg(n, k, 1);
                if (k == 0xffff) return 14;
                C->pc = a + v; return 10;
            }
            v = cond(op >> 8 & 15) ? 0xff : 0;
            if (m == 0) { dreg(n, v, 0); return v ? 6 : 4; }
            rmw_r(ea, 0); rmw_w(ea, v, 0); return 8 + EAC(ea, 0);
        }
        v = rx ? rx : 8;
        if (m == 1) { A(n) += op & 0x100 ? -v : v; return sz == 1 && !(op & 0x100) ? 4 + 4 : 8; }
        a = rmw_r(ea, sz); v = op & 0x100 ? sub(a, v, sz) : add(a, v, sz); rmw_w(ea, v, sz);
        return m == 0 ? (sz == 2 ? 8 : 4) : (sz == 2 ? 12 : 8) + EAC(ea, sz);
    case 6: {
        a = C->pc; int cc = op >> 8 & 15, w = !(op & 0xff);
        v = w ? SX(f16(), 1) : SX(op & 0xff, 0);
        if (cc == 1) { push32(C->pc); C->pc = a + v; return 18; }
        if (cond(cc)) { C->pc = a + v; return 10; }
        return w ? 12 : 8;
    }
    case 7: if (op & 0x100) return illegal(4); v = SX(op & 0xff, 0); D(rx) = v; logic(v, 2); return 4;
    case 8:
        if (sz == 3) {
            c = EAC(ea, 1); v = ea_read(ea, 1);
            if (!v) { C->fc = 0; C->fv = C->fn = 0; C->fz = 1; m68k_exception(5, C->pc); return 38 + c; }
            C->fc = 0;
            if (op & 0x100) {
                s32 x = D(rx); s32 y = (s16)v; c += divs_cycles(x, y);
                s64 q = (s64)x / y; if (q != (s16)q) { C->fv = 0x80000000; return c; }
                D(rx) = (u32)(x % y) << 16 | (q & 0xffff); C->fv = 0; C->fn = C->fz = (u32)(s32)q; return c;
            }
            u32 x = D(rx); c += divu_cycles(x, v); u32 q = x / v;
            if (q > 0xffff) { C->fv = 0x80000000; return c; }
            D(rx) = (x % v) << 16 | q; C->fv = 0; C->fn = C->fz = SX(q, 1); return c;
        }
        if ((op & 0x1f0) == 0x100) {
            if (m) { u32 s = A(n) -= n == 7 ? 2 : 1; s = bus_r8(s); u32 d = A(rx) -= rx == 7 ? 2 : 1; bus_w8(d, sbcd(bus_r8(d), s)); return 18; }
            dreg(rx, sbcd(D(rx) & 0xff, D(n) & 0xff), 0); return 6;
        }
        goto alu;
    case 9: case 13:
        if (sz == 3) {
            int l = 1 + (op >> 8 & 1); c = EAC(ea, l) + (l == 1 ? 8 : m < 2 || ea == 0x3c ? 8 : 6); v = SX(ea_read(ea, l), l);
            if (op >> 12 == 9) A(rx) -= v; else A(rx) += v;
            return c;
        }
        if ((op & 0x130) == 0x100) {
            int isadd = op >> 12 == 13, st = sz == 2 ? 4 : sz == 1 ? 2 : 1;
            if (m) {
                A(n) -= sz == 0 && n == 7 ? 2 : st; u32 s = rd(A(n), sz); A(rx) -= sz == 0 && rx == 7 ? 2 : st; a = A(rx);
                v = rd(a, sz); wr(a, isadd ? addx(v, s, sz) : subx(v, s, sz), sz); return sz == 2 ? 30 : 18;
            }
            dreg(rx, isadd ? addx(D(rx), D(n), sz) : subx(D(rx), D(n), sz), sz); return sz == 2 ? 8 : 4;
        }
        goto alu;
    case 11:
        if (sz == 3) { int l = 1 + (op >> 8 & 1); c = 6 + EAC(ea, l); v = SX(ea_read(ea, l), l); cmp(A(rx), v, 2); return c; }
        if (op & 0x100) {
            if (m == 1) { int st = sz == 2 ? 4 : sz == 1 ? 2 : 1; v = rd(A(n), sz); A(n) += sz == 0 && n == 7 ? 2 : st; a = rd(A(rx), sz); A(rx) += sz == 0 && rx == 7 ? 2 : st; cmp(a, v, sz); return sz == 2 ? 20 : 12; }
            v = rmw_r(ea, sz) ^ (D(rx) & MASK[sz]); logic(v, sz); rmw_w(ea, v, sz);
            return m == 0 ? (sz == 2 ? 8 : 4) : (sz == 2 ? 12 : 8) + EAC(ea, sz);
        }
        c = (sz == 2 ? 6 : 4) + EAC(ea, sz); v = ea_read(ea, sz); cmp(D(rx), v, sz); return c;
    case 12:
        if (sz == 3) {
            c = 38 + EAC(ea, 1); v = ea_read(ea, 1);
            if (op & 0x100) { c += 2 * popc((v ^ v << 1) & 0xffff); D(rx) = (s32)(s16)v * (s16)D(rx); }
            else { c += 2 * popc(v); D(rx) = v * (D(rx) & 0xffff); }
            logic(D(rx), 2); return c;
        }
        if ((op & 0x1f0) == 0x100) {
            if (m) { u32 s = A(n) -= n == 7 ? 2 : 1; s = bus_r8(s); u32 d = A(rx) -= rx == 7 ? 2 : 1; bus_w8(d, abcd(bus_r8(d), s)); return 18; }
            dreg(rx, abcd(D(rx) & 0xff, D(n) & 0xff), 0); return 6;
        }
        if ((op & 0x130) == 0x100 && m < 2) {
            int x, y; int t = op >> 3 & 31;
            if (t == 8) x = rx, y = n; else if (t == 9) x = 8 + rx, y = 8 + n; else if (t == 17) x = rx, y = 8 + n; else return illegal(4);
            v = C->r[x]; C->r[x] = C->r[y]; C->r[y] = v; return 6;
        }
    alu: {
        int k = op >> 12;
        if (op & 0x100) {
            a = rmw_r(ea, sz); v = D(rx) & MASK[sz];
            if (k == 8) { v |= a; logic(v, sz); } else if (k == 12) { v &= a; logic(v, sz); }
            else v = k == 9 ? sub(a, v, sz) : add(a, v, sz);
            rmw_w(ea, v, sz); return (sz == 2 ? 12 : 8) + EAC(ea, sz);
        }
        c = EAC(ea, sz) + (sz < 2 ? 4 : m < 2 || ea == 0x3c ? 8 : 6);
        v = ea_read(ea, sz); a = D(rx) & MASK[sz];
        if (k == 8) { v |= a; logic(v, sz); } else if (k == 12) { v &= a; logic(v, sz); }
        else v = k == 9 ? sub(a, v, sz) : add(a, v, sz);
        dreg(rx, v, sz); return c;
    }
    case 14:
        if (sz == 3) { v = rmw_r(ea, 1); v = shift(op >> 9 & 3, op >> 8 & 1, v, 1, 1); rmw_w(ea, v, 1); return 8 + EAC(ea, 1); }
        c = op & 0x20 ? D(rx) & 63 : rx ? rx : 8;
        dreg(n, shift(op >> 3 & 3, op >> 8 & 1, D(n), c, sz), sz);
        return (sz == 2 ? 8 : 6) + 2 * c;
    case 10: return illegal(10);
    default: return illegal(11);
    }
}

// Z80 interpreter. Flag bits 3 and 5 follow the result; MEMPTR isn't modelled.
#include "z80.h"
z80_t z80 __attribute__((aligned(8)));          // (z_back in z80_entry.S looks at the second set as one doubleword)
#ifdef Z80_FLAT
extern u8 flat[0x10000]; extern u8 z80_in_port(u32 p); extern void z80_out_port(u32 p, u32 v);
#define RD(a) flat[(u16)(a)]
#define WR(a, v) (flat[(u16)(a)] = (v))
#define FETCH() flat[PC++]
#define IN(p) z80_in_port(p)
#define OUT(p, v) z80_out_port(p, v)
#else
#ifndef N64
u8 z80_ram[0x2000] __attribute__((aligned(8)));
#endif
s32 z80_lim = Z80_NOLIM, z80_pen; u32 z80_rom_reads;
static inline u32 RD(u32 a) { a &= 0xffff; return a < 0x4000 ? z80_ram[a & 0x1fff] : z80_read_ext(a); }
#ifdef N64
void z80_poked(u32 a);      // translated code may have come from here
#define PUT(a, v) do { u32 a_ = (a) & 0x1fff; if (z80_ram[a_] != (u8)(v)) { z80_ram[a_] = (v); z80_poked(a_); } } while (0)
#else
#define PUT(a, v) (z80_ram[(a) & 0x1fff] = (v))
#endif
static inline void WR(u32 a, u32 v) { a &= 0xffff; if (a < 0x4000) PUT(a, v); else z80_write_ext(a, v & 0xff); }
#define FETCH() (__builtin_expect(PC < 0x4000, 1) ? z80_ram[PC++ & 0x1fff] : z80_read_ext(PC++))
#define IN(p) 0xff
#define OUT(p, v) (void)(v)
#endif
#define Z (&z80)
#define A Z->af.b.h
#define F Z->af.b.l
#define B Z->bc.b.h
#define C_ Z->bc.b.l
#define D Z->de.b.h
#define E Z->de.b.l
#define H Z->hl.b.h
#define L Z->hl.b.l
#define AF Z->af.w
#define BC Z->bc.w
#define DE Z->de.w
#define HL Z->hl.w
#define SP Z->sp.w
#define PC Z->pc.w
enum { CF = 1, NF = 2, PF = 4, VF = 4, HF = 16, ZF = 64, SF = 128, XY = 40 };

static u8 sz[256], szp[256]; static int tables;
static void make_tables(void) {
    for (int i = 0; i < 256; i++) { sz[i] = (i & (SF | XY)) | (i ? 0 : ZF); szp[i] = sz[i] | (__builtin_parity(i) ? 0 : PF); }
    tables = 1;
}
void z80_reset(void) {
    if (!tables) make_tables();
    PC = 0; Z->i = Z->r = Z->r7 = Z->iff1 = Z->iff2 = Z->im = Z->halted = Z->ei_wait = 0; SP = 0xffff; AF = 0xffff;
}
static const u8 cyc[256] = {
 4,10,7,6,4,4,7,4,4,11,7,6,4,4,7,4, 8,10,7,6,4,4,7,4,12,11,7,6,4,4,7,4, 7,10,16,6,4,4,7,4,7,11,16,6,4,4,7,4, 7,10,13,6,11,11,10,4,7,11,13,6,4,4,7,4,
 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 7,7,7,7,7,7,4,7,4,4,4,4,4,4,7,4,
 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4,
 5,10,10,10,10,11,7,11,5,10,10,0,10,17,7,11, 5,10,10,11,10,11,7,11,5,4,10,11,10,0,7,11, 5,10,10,19,10,11,7,11,5,4,10,4,10,0,7,11, 5,10,10,4,10,11,7,11,5,6,10,4,10,0,7,11 };

static inline u32 fetch16(void) { u32 l = FETCH(); return l | FETCH() << 8; }
static inline u32 rd16(u32 a) { u32 l = RD(a); return l | RD(a + 1) << 8; }
static inline void wr16(u32 a, u32 v) { WR(a, v & 0xff); WR(a + 1, v >> 8 & 0xff); }
static inline void push(u32 v) { SP -= 2; wr16(SP, v); }
static inline u32 pop(void) { u32 v = rd16(SP); SP += 2; return v; }

static inline void add8(u32 v, u32 c) { u32 a = A, r = a + v + c; F = sz[r & 0xff] | (r >> 8 & 1) | ((a ^ v ^ r) & HF) | (((a ^ r) & (v ^ r)) >> 5 & VF); A = r; }
static inline u32 cp8(u32 v, u32 c) { u32 a = A, r = a - v - c; F = sz[r & 0xff] | (r >> 8 & 1) | NF | ((a ^ v ^ r) & HF) | (((a ^ v) & (a ^ r)) >> 5 & VF); return r; }
static inline void alu(int op, u32 v) {
    switch (op & 7) {
    case 0: add8(v, 0); break;      case 1: add8(v, F & CF); break;
    case 2: A = cp8(v, 0); break;   case 3: A = cp8(v, F & CF); break;
    case 4: A &= v; F = szp[A] | HF; break;
    case 5: A ^= v; F = szp[A]; break;
    case 6: A |= v; F = szp[A]; break;
    case 7: cp8(v, 0); F = (F & ~XY) | (v & XY); break;
    }
}
static inline u32 inc8(u32 v) { v = (v + 1) & 0xff; F = (F & CF) | sz[v] | (v == 0x80 ? VF : 0) | (v & 15 ? 0 : HF); return v; }
static inline u32 dec8(u32 v) { v = (v - 1) & 0xff; F = (F & CF) | NF | sz[v] | (v == 0x7f ? VF : 0) | ((v & 15) == 15 ? HF : 0); return v; }
static inline u32 add16(u32 a, u32 b) { u32 r = a + b; F = (F & (SF | ZF | VF)) | (r >> 16 & 1) | ((a ^ b ^ r) >> 8 & HF) | (r >> 8 & XY); return r; }
static u32 rot(int op, u32 v) {
    u32 r, c;
    switch (op & 7) {
    case 0: c = v >> 7; r = v << 1 | c; break;              case 1: c = v & 1; r = v >> 1 | c << 7; break;
    case 2: c = v >> 7; r = v << 1 | (F & CF); break;       case 3: c = v & 1; r = v >> 1 | (F & CF) << 7; break;
    case 4: c = v >> 7; r = v << 1; break;                  case 5: c = v & 1; r = v >> 1 | (v & 0x80); break;
    case 6: c = v >> 7; r = v << 1 | 1; break;              default: c = v & 1; r = v >> 1; break;
    }
    r &= 0xff; F = szp[r] | c; return r;
}
static inline int cc(int c) {
    static const u8 m[4] = { ZF, CF, PF, SF };
    int s = (F & m[c >> 1 & 3]) != 0; return c & 1 ? s : !s;
}
static inline u8 *r8(int n) {
    switch (n & 7) { case 0: return &B; case 1: return &C_; case 2: return &D; case 3: return &E; case 4: return &H; case 5: return &L; default: return &A; }
}
static int op_cb(void) {
    u32 op = FETCH(); int y = op >> 3 & 7; Z->r++;
    if ((op & 7) == 6) {
        u32 v = RD(HL);
        switch (op >> 6) {
        case 0: WR(HL, rot(y, v)); return 15;
        case 1: v &= 1 << y; F = (F & CF) | HF | (v ? v & SF : ZF | PF) ; return 12;
        case 2: WR(HL, v & ~(1 << y)); return 15;
        default: WR(HL, v | 1 << y); return 15;
        }
    }
    u8 *p = r8(op); u32 v;
    switch (op >> 6) {
    case 0: *p = rot(y, *p); break;
    case 1: v = *p & 1 << y; F = (F & CF) | HF | (v ? v & SF : ZF | PF) | (*p & XY); break;
    case 2: *p &= ~(1 << y); break;
    default: *p |= 1 << y; break;
    }
    return 8;
}
static int op_xycb(u32 base) {
    u32 a = (base + (s8)FETCH()) & 0xffff, op = FETCH(), v = RD(a); int y = op >> 3 & 7;
    switch (op >> 6) {
    case 0: v = rot(y, v); break;
    case 1: v &= 1 << y; F = (F & CF) | HF | (v ? v & SF : ZF | PF) | (a >> 8 & XY); return 16;
    case 2: v &= ~(1 << y); break;
    default: v |= 1 << y; break;
    }
    WR(a, v); if ((op & 7) != 6) *r8(op) = v;
    return 19;
}
static int op_ed(void) {
    u32 op = FETCH(), v, r; Z->r++;
    static u16 *const rp[4] = { &z80.bc.w, &z80.de.w, &z80.hl.w, &z80.sp.w };
    if (op >= 0x40 && op < 0x80) {
        int y = op >> 3 & 7; u16 *p = rp[y >> 1];
        switch (op & 7) {
        case 0: v = IN(BC); if (y != 6) *r8(y) = v; F = (F & CF) | szp[v]; return 12;
        case 1: OUT(BC, y == 6 ? 0 : *r8(y)); return 12;
        case 2: v = *p + (F & CF); r = y & 1 ? HL + v : HL - v;
            { u32 a = HL, b = *p; if (y & 1) F = (r >> 16 & 1) | ((a ^ b ^ r) >> 8 & HF) | (((a ^ r) & (b ^ r)) >> 13 & VF);
              else F = (r >> 16 & 1) | NF | ((a ^ b ^ r) >> 8 & HF) | (((a ^ b) & (a ^ r)) >> 13 & VF); }
            HL = r; F |= (r >> 8 & (SF | XY)) | (HL ? 0 : ZF); return 15;
        case 3: v = fetch16(); if (y & 1) *p = rd16(v); else wr16(v, *p); return 20;
        case 4: v = A; A = 0; A = cp8(v, 0); return 8;
        case 5: PC = pop(); Z->iff1 = Z->iff2; return 14;
        case 6: { static const u8 m[4] = { 0, 0, 1, 2 }; Z->im = m[y & 3]; return 8; }
        default:
            switch (y) {
            case 0: Z->i = A; return 9;     case 1: Z->r = A; Z->r7 = A & 0x80; return 9;
            case 2: A = Z->i; F = (F & CF) | sz[A] | (Z->iff2 ? PF : 0); return 9;
            case 3: A = (Z->r & 0x7f) | Z->r7; F = (F & CF) | sz[A] | (Z->iff2 ? PF : 0); return 9;
            case 4: v = RD(HL); WR(HL, (v >> 4 | A << 4) & 0xff); A = (A & 0xf0) | (v & 15); F = (F & CF) | szp[A]; return 18;
            case 5: v = RD(HL); WR(HL, (v << 4 | (A & 15)) & 0xff); A = (A & 0xf0) | v >> 4; F = (F & CF) | szp[A]; return 18;
            }
            return 8;
        }
    }
    if (op >= 0xa0 && op < 0xc0 && (op & 7) < 4) {
        int d = op & 8 ? -1 : 1, rep = op & 0x10;
        switch (op & 7) {
        case 0: v = RD(HL); WR(DE, v); HL += d; DE += d; BC--; v += A; F = (F & (SF | ZF | CF)) | (BC ? PF : 0) | (v & 8) | (v << 4 & 32); if (rep && BC) { PC -= 2; return 21; } return 16;
        case 1: { u32 c = F & CF; v = RD(HL); r = A - v; HL += d; BC--; u32 h = (A ^ v ^ r) & HF; F = c | NF | (sz[r & 0xff] & (SF | ZF)) | h | (BC ? PF : 0); r -= h >> 4; F |= (r & 8) | (r << 4 & 32);
            if (rep && BC && !(F & ZF)) { PC -= 2; return 21; } return 16; }
        case 2: v = IN(BC); WR(HL, v); B--; HL += d; { u32 k = v + ((C_ + d) & 0xff); F = sz[B] | (v >> 6 & NF) | (k > 255 ? HF | CF : 0) | (szp[(k & 7) ^ B] & PF); } if (rep && B) { PC -= 2; return 21; } return 16;
        default: v = RD(HL); B--; OUT(BC, v); HL += d; { u32 k = v + L; F = sz[B] | (v >> 6 & NF) | (k > 255 ? HF | CF : 0) | (szp[(k & 7) ^ B] & PF); } if (rep && B) { PC -= 2; return 21; } return 16;
        }
    }
    return 8;
}
static void daa(void) {
    u32 a = A, c = F & CF, h = F & HF, n = F & NF, t = 0;
    if (h || (a & 15) > 9) t = 6;
    if (c || a > 0x99) { t |= 0x60; c = CF; }
    u32 r = n ? a - t : a + t;
    F = szp[r & 0xff] | c | n | ((a ^ r) & HF); A = r;
}
// DD and FD: HL becomes IX or IY
static int op_xy(pair_t *x) {
    u32 op = FETCH(), a, v; Z->r++;
    #define XD() ((x->w + (s8)FETCH()) & 0xffff)
    #define XR(n) ((n) == 4 ? &x->b.h : (n) == 5 ? &x->b.l : r8(n))
    switch (op) {
    case 0x09: x->w = add16(x->w, BC); return 15;   case 0x19: x->w = add16(x->w, DE); return 15;
    case 0x29: x->w = add16(x->w, x->w); return 15; case 0x39: x->w = add16(x->w, SP); return 15;
    case 0x21: x->w = fetch16(); return 14;         case 0x22: wr16(fetch16(), x->w); return 20;
    case 0x2a: x->w = rd16(fetch16()); return 20;   case 0x23: x->w++; return 10;   case 0x2b: x->w--; return 10;
    case 0x24: x->b.h = inc8(x->b.h); return 8;     case 0x25: x->b.h = dec8(x->b.h); return 8;
    case 0x26: x->b.h = FETCH(); return 11;         case 0x2c: x->b.l = inc8(x->b.l); return 8;
    case 0x2d: x->b.l = dec8(x->b.l); return 8;     case 0x2e: x->b.l = FETCH(); return 11;
    case 0x34: a = XD(); WR(a, inc8(RD(a))); return 23; case 0x35: a = XD(); WR(a, dec8(RD(a))); return 23;
    case 0x36: a = XD(); v = FETCH(); WR(a, v); return 19;
    case 0xcb: return 4 + op_xycb(x->w);
    case 0xe1: x->w = pop(); return 14;             case 0xe5: push(x->w); return 15;
    case 0xe3: v = rd16(SP); wr16(SP, x->w); x->w = v; return 23;
    case 0xe9: PC = x->w; return 8;                 case 0xf9: SP = x->w; return 10;
    }
    if (op >= 0x40 && op < 0xc0 && op != 0x76) {
        int s = op & 7, d = op >> 3 & 7;
        if (op >= 0x80) { if (s == 6) { alu(d, RD(XD())); return 19; } alu(d, *XR(s)); return 8; }
        if (s == 6) { *r8(d) = RD(XD()); return 19; }
        if (d == 6) { a = XD(); WR(a, *r8(s)); return 19; }
        *XR(d) = *XR(s); return 8;
    }
    PC--; Z->r--; return 4;     // no effect on this one: it runs as usual
}

#ifdef N64
s32 z80_stop;               // normally 0
void z80_interp(void) {     // z80_run is in z80jit.c
#else
void z80_run(s32 n) { Z->cycles = n;
#endif
    u32 v; int t;
#ifdef N64
    while (Z->cycles > z80_stop) {
#else
    while (Z->cycles > 0) {
#endif
        if (Z->irq && Z->iff1 && !Z->ei_wait) {
            Z->halted = 0; Z->iff1 = Z->iff2 = 0; push(PC); Z->r++;           // (the line stays: a short program for it runs again and again)
            if (Z->im == 2) { PC = rd16(Z->i << 8 | 0xff); Z->cycles -= 19; } else { PC = 0x38; Z->cycles -= 13; }
        }
        Z->ei_wait = 0;
        if (Z->halted) { Z->cycles = 0; return; }
        u32 op = FETCH(); t = cyc[op]; Z->r++;
        switch (op) {
        case 0x00: break;
        case 0x01: BC = fetch16(); break;  case 0x11: DE = fetch16(); break;  case 0x21: HL = fetch16(); break;  case 0x31: SP = fetch16(); break;
        case 0x02: WR(BC, A); break;       case 0x12: WR(DE, A); break;       case 0x0a: A = RD(BC); break;      case 0x1a: A = RD(DE); break;
        case 0x03: BC++; break;  case 0x13: DE++; break;  case 0x23: HL++; break;  case 0x33: SP++; break;
        case 0x0b: BC--; break;  case 0x1b: DE--; break;  case 0x2b: HL--; break;  case 0x3b: SP--; break;
        case 0x04: B = inc8(B); break;  case 0x0c: C_ = inc8(C_); break;  case 0x14: D = inc8(D); break;  case 0x1c: E = inc8(E); break;
        case 0x24: H = inc8(H); break;  case 0x2c: L = inc8(L); break;    case 0x34: WR(HL, inc8(RD(HL))); break;  case 0x3c: A = inc8(A); break;
        case 0x05: B = dec8(B); break;  case 0x0d: C_ = dec8(C_); break;  case 0x15: D = dec8(D); break;  case 0x1d: E = dec8(E); break;
        case 0x25: H = dec8(H); break;  case 0x2d: L = dec8(L); break;    case 0x35: WR(HL, dec8(RD(HL))); break;  case 0x3d: A = dec8(A); break;
        case 0x06: B = FETCH(); break;  case 0x0e: C_ = FETCH(); break;   case 0x16: D = FETCH(); break;  case 0x1e: E = FETCH(); break;
        case 0x26: H = FETCH(); break;  case 0x2e: L = FETCH(); break;    case 0x36: WR(HL, FETCH()); break;  case 0x3e: A = FETCH(); break;
        case 0x07: A = A << 1 | A >> 7; F = (F & (SF | ZF | PF)) | (A & (CF | XY)); break;
        case 0x0f: F = (F & (SF | ZF | PF)) | (A & CF); A = A >> 1 | A << 7; F |= A & XY; break;
        case 0x17: v = A << 1 | (F & CF); A = v; F = (F & (SF | ZF | PF)) | (v >> 8 & 1) | (A & XY); break;
        case 0x1f: v = A & 1; A = A >> 1 | (F & CF) << 7; F = (F & (SF | ZF | PF)) | v | (A & XY); break;
        case 0x08: v = AF; AF = Z->af2.w; Z->af2.w = v; break;
        case 0x09: HL = add16(HL, BC); break;  case 0x19: HL = add16(HL, DE); break;  case 0x29: HL = add16(HL, HL); break;  case 0x39: HL = add16(HL, SP); break;
        case 0x10: v = FETCH(); if (--B) { PC += (s8)v; t = 13; } break;
        case 0x18: v = FETCH(); PC += (s8)v; break;
        case 0x20: v = FETCH(); if (!(F & ZF)) { PC += (s8)v; t = 12; } break;
        case 0x28: v = FETCH(); if (F & ZF) { PC += (s8)v; t = 12; } break;
        case 0x30: v = FETCH(); if (!(F & CF)) { PC += (s8)v; t = 12; } break;
        case 0x38: v = FETCH(); if (F & CF) { PC += (s8)v; t = 12; } break;
        case 0x22: wr16(fetch16(), HL); break;  case 0x2a: HL = rd16(fetch16()); break;
        case 0x32: WR(fetch16(), A); break;     case 0x3a: A = RD(fetch16()); break;
        case 0x27: daa(); break;
        case 0x2f: A = ~A; F = (F & (SF | ZF | PF | CF)) | HF | NF | (A & XY); break;
        case 0x37: F = (F & (SF | ZF | PF)) | CF | (A & XY); break;
        case 0x3f: F = ((F & (SF | ZF | PF | CF)) | (F & CF) << 4 | (A & XY)) ^ CF; break;
        case 0x76: Z->halted = 1; PC--; Z->r--; PC++; break;
        #define LDR(o, r) case o: r = B; break; case o + 1: r = C_; break; case o + 2: r = D; break; case o + 3: r = E; break; \
                          case o + 4: r = H; break; case o + 5: r = L; break; case o + 6: r = RD(HL); break; case o + 7: r = A; break;
        LDR(0x40, B) LDR(0x48, C_) LDR(0x50, D) LDR(0x58, E) LDR(0x60, H) LDR(0x68, L) LDR(0x78, A)
        case 0x70: WR(HL, B); break;  case 0x71: WR(HL, C_); break;  case 0x72: WR(HL, D); break;  case 0x73: WR(HL, E); break;
        case 0x74: WR(HL, H); break;  case 0x75: WR(HL, L); break;   case 0x77: WR(HL, A); break;
        #define ALU(o, k) case o: alu(k, B); break; case o + 1: alu(k, C_); break; case o + 2: alu(k, D); break; case o + 3: alu(k, E); break; \
                          case o + 4: alu(k, H); break; case o + 5: alu(k, L); break; case o + 6: alu(k, RD(HL)); break; case o + 7: alu(k, A); break;
        ALU(0x80, 0) ALU(0x88, 1) ALU(0x90, 2) ALU(0x98, 3) ALU(0xa0, 4) ALU(0xa8, 5) ALU(0xb0, 6) ALU(0xb8, 7)
        case 0xc6: case 0xce: case 0xd6: case 0xde: case 0xe6: case 0xee: case 0xf6: case 0xfe: alu(op >> 3, FETCH()); break;
        case 0xc0: case 0xc8: case 0xd0: case 0xd8: case 0xe0: case 0xe8: case 0xf0: case 0xf8: if (cc(op >> 3 & 7)) { PC = pop(); t = 11; } break;
        case 0xc2: case 0xca: case 0xd2: case 0xda: case 0xe2: case 0xea: case 0xf2: case 0xfa: v = fetch16(); if (cc(op >> 3 & 7)) PC = v; break;
        case 0xc4: case 0xcc: case 0xd4: case 0xdc: case 0xe4: case 0xec: case 0xf4: case 0xfc: v = fetch16(); if (cc(op >> 3 & 7)) { push(PC); PC = v; t = 17; } break;
        case 0xc7: case 0xcf: case 0xd7: case 0xdf: case 0xe7: case 0xef: case 0xf7: case 0xff: push(PC); PC = op & 0x38; break;
        case 0xc1: BC = pop(); break;  case 0xd1: DE = pop(); break;  case 0xe1: HL = pop(); break;  case 0xf1: AF = pop(); break;
        case 0xc5: push(BC); break;    case 0xd5: push(DE); break;    case 0xe5: push(HL); break;    case 0xf5: push(AF); break;
        case 0xc3: PC = fetch16(); break;
        case 0xc9: PC = pop(); break;
        case 0xcb: t = op_cb(); break;
        case 0xcd: v = fetch16(); push(PC); PC = v; break;
        case 0xd3: v = FETCH(); OUT(A << 8 | v, A); break;
        case 0xdb: v = FETCH(); A = IN(A << 8 | v); break;
        case 0xd9: v = BC; BC = Z->bc2.w; Z->bc2.w = v; v = DE; DE = Z->de2.w; Z->de2.w = v; v = HL; HL = Z->hl2.w; Z->hl2.w = v; break;
        case 0xe3: v = rd16(SP); wr16(SP, HL); HL = v; break;
        case 0xe9: PC = HL; break;
        case 0xeb: v = DE; DE = HL; HL = v; break;
        case 0xf3: Z->iff1 = Z->iff2 = 0; break;
        case 0xfb: Z->iff1 = Z->iff2 = 1; Z->ei_wait = 1; break;
        case 0xf9: SP = HL; break;
        case 0xdd: t = op_xy(&Z->ix); break;
        case 0xfd: t = op_xy(&Z->iy); break;
        case 0xed: t = op_ed(); break;
        }
        Z->cycles -= t;
    }
}

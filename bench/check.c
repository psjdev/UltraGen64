// The self-check: each one makes the chips do something and gives a number. The wanted numbers are in wanted.h, most of them from Nuked-MD,
// which is made from photos of the chips (README.md). `timed` ones depend on 60 pictures a second.
static u16 mark;
static u16 since(void) { u16 v = HV >> 8; return v >= 0xe0 ? v - 0xe0 + 6 : v + 38; }        // lines since the picture's end, from the 12th on
static void at_line(u16 n) { sync(); while ((HV >> 8) != n) ; mark = n; }
static u16 took(void) { return (HV >> 8) - mark; }
static u16 fold(u32 c) { return modu((u16)(c >> 16) ^ (u16)c, 10000); }
static u32 mix(u32 c, u32 v) { return (c << 1 | c >> 31) + v; }

// sprites: one more picture, and what the chip says about it
static u16 seen(void) { next(); (void)CTRL; sync(); u16 v; __asm__ volatile("move.w 0xc00004, %0\n andi.w #0x60, %0" : "=d"(v) : : "cc"); return v; }
static u16 k_hit(void) { seen(); spr_(280, 200, 5, P2 | (T_SPR + S_COIN)); spr_(286, 203, 5, P2 | (T_SPR + S_COIN)); u16 a = seen() >> 5 & 1; spr_(260, 200, 5, P2 | (T_SPR + S_COIN)); spr_(286, 203, 5, P2 | (T_SPR + S_COIN)); return a * 10 + (seen() >> 5 & 1); }
static u16 k_kept(void) { static volatile u16 kept; spr_(280, 200, 5, P2 | (T_SPR + S_COIN)); spr_(286, 203, 5, P2 | (T_SPR + S_COIN)); next(); kept = CTRL; sync(); kept = CTRL; return kept >> 5 & 1; }       // the same, but looked at later
static u16 k_over(void) { for (int i = 0; i < 21; i++) spr_(140 + i * 8, 208, 0, P2 | (T_SPR + S_STAR)); u16 a = seen() >> 6 & 1; for (int i = 0; i < 20; i++) spr_(140 + i * 8, 208, 0, P2 | (T_SPR + S_STAR)); return a * 10 + (seen() >> 6 & 1); }
static u16 k_wide(void) { for (int i = 0; i < 11; i++) spr_(i * 28, 188, 12, P2 | (T_SPR + S_STAR)); u16 a = seen() >> 6 & 1; for (int i = 0; i < 10; i++) spr_(i * 28, 188, 12, P2 | (T_SPR + S_STAR)); return a * 10 + (seen() >> 6 & 1); }
// the counters and flags over one picture
static u16 k_lines(void) { u16 n = 0, v, w; sync(); v = HV & 0xff00; while (!vints) { w = HV & 0xff00; if (w != v) { v = w; n++; } } return n; }
static u16 k_blank(void) { u16 n = 0, v = 0, w; sync(); while (!vints) { w = HV >> 8; if (w != v) { v = w; if (CTRL & 8) n++; } } return n; }
static u16 k_side(void) { u16 n = 0, was = 0, s; sync(); while (!vints) { s = CTRL & 4; if (s && !was) n++; was = s; } return n; }
static u16 k_vflag(void) { SR(0x2700); (void)CTRL; while ((HV >> 8) != 0x40) ; while ((HV >> 8) != 0xe2) ; u16 a = CTRL >> 7 & 1; SR(0x2300); __asm__ volatile("nop\n nop"); return a * 10 + (CTRL >> 7 & 1); }
static u16 k_queue(void) {      // the write queue: empty, then full
    at_line(60); u16 a = CTRL >> 9 & 1, b = 0; CTRL = 0x8f02; CTRLL = VW(FREE); DATAL = 0; DATAL = 0; DATAL = 0; b = CTRL >> 8 & 1; return a * 10 + b;
}
// how fast the 68000 is: rounds in a picture
static u16 k_add(void) { u32 n; sync(); __asm__ volatile("moveq #0, %0\n 1: addq.l #1, %0\n tst.w vints\n beq.s 1b" : "=&d"(n)); return n; }
static u16 k_mul(void) { u32 n; sync(); __asm__ volatile("moveq #0, %0\n move.w #0x5a3c, %%d1\n 1: addq.l #1, %0\n move.w %0, %%d2\n mulu.w %%d1, %%d2\n divu.w #0x7ffd, %%d2\n muls.w %%d1, %%d2\n tst.w vints\n beq.s 1b" : "=&d"(n) : : "d1", "d2"); return n; }
static u16 k_mem(void) { u32 n; sync(); __asm__ volatile("moveq #0, %0\n 1: addq.l #1, %0\n lea %1, %%a0\n lea font, %%a1\n move.l (%%a1)+, (%%a0)+\n movem.l (%%a1)+, %%d1-%%d4\n movem.l %%d1-%%d4, (%%a0)\n move.w (%%a1)+, (%%a0)+\n tst.w vints\n beq.s 1b" : "=&d"(n) : "m"(buf.l[0]) : "d1", "d2", "d3", "d4", "a0", "a1", "memory"); return n; }
// copying: lines it takes
static u16 k_copyb(void) { sync(); dma(large, VW(FREE), 2000); return since(); }
static u16 k_copyp(void) { at_line(20); dma(large, VW(FREE), 512); return took(); }
static u16 k_fill(void) { at_line(20); fill(FREE, 0x400, 0x5a); busy(); return took(); }
static u16 k_inner(void) { at_line(20); copy(FREE, FREE + 0x800, 0x300); busy(); return took(); }
static u16 k_send(void) { at_line(20); CTRL = 0x8f02; CTRLL = VW(FREE); for (int i = 0; i < 100; i++) { DATAL = 0; DATAL = 0; } return took(); }
// line interrupts: how many in a picture, and where
static u16 ints(void (*h)(void), u16 every) { SR(0x2700); reg(10, every); handler(h); reg(0, 0x14); __asm__ volatile("" : : : "memory"); SR(0x2300); sync(); hits = 0; sync(); u16 n = hits; reg(0, 4); handler(hint); reg(10, 255); return n; }     // the first blank takes away one that was left waiting
static u16 k_each(void) { return ints(hcount, 0); }
static u16 k_eighth(void) { return ints(hcount, 7); }
static u16 k_place(void) { return ints(hplace, 50); }
// the video chip's memories, read back
static u16 k_vram(void) {
    u32 c = 0; busy(); CTRL = 0x8f02; CTRLL = VW(FREE); for (u16 i = 0; i < 256; i++) DATA = i * 0x1357 + 0x2468; c = mix(c, sum(FREE, 256));
    CTRLL = VW(FREE + 1); for (u16 i = 0; i < 64; i++) DATA = i * 0x1111 + 0x1234; c = mix(c, sum(FREE, 256));       // an odd address turns the bytes round
    CTRL = 0x8f05; CTRLL = VW(FREE + 0x20); for (u16 i = 0; i < 64; i++) DATA = i * 0x0703 + 0x8001; CTRL = 0x8f02; c = mix(c, sum(FREE, 256)); return fold(c);
}
static u16 k_moves(void) {      // fill and copy with odd steps and lengths
    u32 c = 0; busy(); CTRL = 0x8f02; CTRLL = VW(FREE); for (u16 i = 0; i < 512; i++) DATA = i * 0x35c7; fill(FREE + 0x101, 0x55, 0xa7); busy(); c = mix(c, sum(FREE, 512)); copy(FREE + 3, FREE + 0x205, 0x77); busy(); c = mix(c, sum(FREE, 512));
    CTRL = 0x8f05; CTRL = 0x9321; CTRL = 0x9400; CTRL = 0x9780; CTRLL = VW(FREE + 0x300) | 0x80; DATA = 0x3c3c; busy(); CTRL = 0x8f02; return fold(mix(c, sum(FREE, 512)));
}
static u16 k_wrap(void) {       // a transfer over a multiple of 128 KB goes on at its start
    busy(); dma((void *)0x1ffe0, VW(FREE), 32); CTRL = 0x8f02; CTRLL = VR(FREE); u16 ok = 1; for (int i = 0; i < 32; i++) { u16 v = DATA; if (v != *(volatile u16 *)(i < 16 ? 0x1ffe0ul + i * 2 : i * 2ul - 32)) ok = 0; } return ok;
}
static u16 k_color(void) {
    u16 was[64]; u32 c = 0; CTRL = 0x8f02; CTRLL = 0x00000020; for (int i = 0; i < 64; i++) was[i] = DATA & 0xeee;
    sync(); CTRLL = 0xc0000000; for (u16 i = 0; i < 64; i++) DATA = i * 0x2b5d + 0xffff; CTRLL = 0x00000020; for (int i = 0; i < 64; i++) c = mix(c, DATA & 0xeee); CTRLL = 0xc0000000; for (int i = 0; i < 64; i++) DATA = was[i];
    CTRLL = 0x40000010; for (u16 i = 0; i < 40; i++) DATA = i * 0x2b5d + 0xffff; CTRLL = 0x00000010; for (int i = 0; i < 40; i++) c = mix(c, DATA & 0x7ff); CTRLL = 0x40000010; for (int i = 0; i < 40; i++) DATA = 0; return fold(c);
}
// the 68000's sums with all flags, for every pair of some awkward numbers, with and without the extend flag
static u32 crc_;
static const u32 odd[12] = { 0, 1, 0x7f, 0x80, 0xff, 0x7fff, 0x8000, 0xffff, 0x12345678, 0x7fffffff, 0x80000000, 0xffffffff };
#define OPS(name, ins, mask) static void name(void) { u32 c = crc_; for (int i = 0; i < 12; i++) for (int k = 0; k < 12; k++) for (u16 x = 0; x < 32; x += 16) { u32 r = odd[i]; u16 f; __asm__ volatile("move.w %3, %%ccr\n " ins "\n move.w %%sr, %1" : "+d"(r), "=&d"(f) : "d"(odd[k]), "d"(x) : "cc"); c = mix(c, r) ^ (f & mask); } crc_ = c; }
OPS(o1, "addx.b %2, %0", 31) OPS(o2, "subx.l %2, %0", 31) OPS(o3, "add.w %2, %0", 31) OPS(o4, "sub.b %2, %0", 31) OPS(o5, "cmp.l %2, %0", 31) OPS(o6, "neg.w %0", 31) OPS(o7, "negx.l %0", 31) OPS(o8, "muls.w %2, %0", 31) OPS(o9, "mulu.w %2, %0", 31)
OPS(h1, "asl.b %2, %0", 31) OPS(h2, "asr.w %2, %0", 31) OPS(h3, "lsl.l %2, %0", 31) OPS(h4, "lsr.b %2, %0", 31) OPS(h5, "roxl.w %2, %0", 31) OPS(h6, "roxr.l %2, %0", 31) OPS(h7, "rol.b %2, %0", 31) OPS(h8, "ror.w %2, %0", 31) OPS(h9, "asl.w #3, %0", 31)
OPS(d1, "abcd %2, %0", 21) OPS(d2, "sbcd %2, %0", 21) OPS(d3, "nbcd %0", 21)
OPS(m1, "ext.w %0", 31) OPS(m2, "ext.l %0", 31) OPS(m3, "swap %0", 31) OPS(m4, "bset %2, %0", 31) OPS(m5, "bchg #7, %0", 31) OPS(m6, "tst.b %0", 31) OPS(m7, "eor.w %2, %0", 31) OPS(m8, "scs %0", 31) OPS(m9, "tas %0", 31)
static u16 all(void (*const *f)(void), int n) { crc_ = 0; while (n--) (*f++)(); return fold(crc_); }
static u16 k_sums(void) { static void (*const f[])(void) = { o1, o2, o3, o4, o5, o6, o7, o8, o9 }; return all(f, 9); }
static u16 k_shift(void) { static void (*const f[])(void) = { h1, h2, h3, h4, h5, h6, h7, h8, h9 }; return all(f, 9); }
static u16 k_bits(void) { static void (*const f[])(void) = { m1, m2, m3, m4, m5, m6, m7, m8, m9 }; return all(f, 9); }
static u16 k_bcd(void) { static void (*const f[])(void) = { d1, d2, d3 }; return all(f, 3); }
static u16 k_div(void) {
    u32 c = 0; for (int i = 0; i < 12; i++) for (int k = 1; k < 12; k++) { if (!(u16)odd[k]) continue; u32 r = odd[i], q = r; u16 f, g; __asm__ volatile("move.w #0, %%ccr\n divu.w %2, %0\n move.w %%sr, %1" : "+d"(r), "=&d"(f) : "d"(odd[k]) : "cc"); __asm__ volatile("move.w #0, %%ccr\n divs.w %2, %0\n move.w %%sr, %1" : "+d"(q), "=&d"(g) : "d"(odd[k]) : "cc");
        c = mix(c, r) ^ (f & (f & 2 ? 2 : 15)); c = mix(c, q) ^ (g & (g & 2 ? 2 : 15)); }      // no other flag means anything after an overflow
    return fold(c);
}
// exceptions: nine kinds, each has to arrive with its own number; one bit for each
#define TRY(no, ins) { trap_got = 0; __asm__ volatile("movem.l %%d2-%%d7/%%a2-%%a6, -(%%sp)\n move.l %%sp, trap_sp\n move.l #1f, trap_to\n " ins "\n 1: movem.l (%%sp)+, %%d2-%%d7/%%a2-%%a6" : : : "d0", "d1", "a0", "a1", "cc", "memory"); trap_to = 0; n = n * 2 + (trap_got == (no)); }
static u16 k_traps(void) {
    u16 n = 0; TRY(3, "move.w 1, %%d0") TRY(4, "illegal") TRY(5, "divu.w #0, %%d0") TRY(6, "moveq #-1, %%d0\n chk.w #5, %%d0") TRY(7, "move.w #2, %%ccr\n trapv") TRY(8, "andi.w #0xdfff, %%sr\n move.w #0x2700, %%sr") TRY(10, ".word 0xa123") TRY(11, ".word 0xf123") TRY(37, "trap #5") SR(0x2300); return n;
}
// code in RAM that is written anew after it has run
static u16 k_self(void) { volatile u16 *p = buf.w; u16 n = 0; p[1] = 0x4e75; for (int i = 0; i < 100; i++) { p[0] = 0x7000 | i; register u16 r __asm__("d0"); __asm__ volatile("jsr (%1)" : "=d"(r) : "a"(p) : "d1", "a0", "a1", "cc"); n += (u8)r == i; } return n; }
// TAS on RAM: the bus never writes its result
static u16 k_tas(void) { static volatile u8 b; b = 1; __asm__ volatile("tas %0" : "+m"(b) : : "cc"); return b; }
// the sound side
static void small(const u8 *p, const u8 *e) { RESET = 0x100; bus(); for (int i = 0x1000; i < 0x1004; i++) z80[i] = 0; const u8 *q = p; volatile u8 *z = z80; while (q < e) *z++ = *q++; RESET = 0; for (int i = 0; i < 50; i++) __asm__ volatile("nop"); RESET = 0x100; tuned = 0; }
static u16 z80_word(void) { bus(); return z80[0x1000] | z80[0x1001] << 8; }
static u16 k_z80(void) { small(z80_count, z80_count_end); sync(); BUS = 0; sync(); return z80_word(); }
static u16 k_z80r(void) { small(z80_rom, z80_rom_end); u16 bank = (u32)song >> 15; z80[0x1ff0] = bank; z80[0x1ff1] = bank >> 8; BUS = 0; sync(); sync(); u16 n = 0; const u8 *p = (const u8 *)(bank * 32768ul); for (int i = 0; i < 256; i++) n += p[i]; return z80_word() == n; }
static u16 k_z80i(void) { small(z80_irq, z80_irq_end); at_line(100); BUS = 0; for (int i = 0; i < 20; i++) sync(); at_line(100); return z80_word(); }
static void ym(u8 r, u8 v) { while (z80[0x4000] & 0x80) ; z80[0x4000] = r; __asm__ volatile("nop\n nop"); z80[0x4001] = v; }
static u16 timer(u8 on, u8 bit) { bus(); ym(0x27, 0x30); at_line(20); ym(0x27, on); while (!(z80[0x4000] & bit)) ; u16 t = took(); ym(0x27, 0x30); return t; }
static u16 k_ta(void) { bus(); ym(0x24, 500 >> 2); ym(0x25, 500 & 3); return timer(5, 1); }
static u16 k_tb(void) { bus(); ym(0x26, 226); return timer(10, 2); }
// the cartridge's battery memory
static u16 k_batt(void) { volatile u8 *s = (volatile u8 *)0x200101; u16 n = 0; *(volatile u8 *)0xa130f1 = 1; for (int i = 0; i < 64; i++) s[i * 2] = i * 37 + 5; for (int i = 0; i < 64; i++) n += s[i * 2] == (u8)(i * 37 + 5); *(volatile u8 *)0xa130f1 = 0; return n; }

static const struct { const char *name; u16 (*f)(void); u16 want, slack; u8 timed; } check[] = {
#define C(name, f, want, slack, timed) { name, f, want, slack, timed },
#include "wanted.h"
#undef C
};
#define CHECKS ((int)(sizeof check / sizeof *check))

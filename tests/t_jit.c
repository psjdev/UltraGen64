// Translated code against the interpreter: random instructions, one at a time and in stretches.
#include <rdk.h>
#include <malloc.h>
#include <string.h>
#include "../src/jit.h"
#include "../src/md.h"
void waited(void) {} int fast_w(u32 v) { return 0; } int fast_l(u32 v) { return 0; } int fast_ctl(u32 v) { return 0; } int fast_cmd(u32 v) { return 0; } int fast_zlb(u32 *x) { return 0; } int fast_zlbu(u32 *x) { return 0; } int fast_zsb(u32 *x) { return 0; }    // (src/fast.c: "not handled")
#include "../src/wait.h"
asm(".set push\n.set noreorder\n.globl vdp_stat\nvdp_stat: jr $31\n li $2, -1\n.set pop");

u32 *z_base, *z_end; u8 spy; int wait_steps; int wait_skip(wait_t *w) { return 0; } int wait_regs(const wait_t *w) { return 1; } int wait_input(wait_t *w) { return 1; } u32 cart_quiet, cart_loud = ~0u; int fast_csb(u32 *x) { return 0; } int fast_bus(u32 *x, int bit) { return 0; } int fast_plb(u32 *x) { return 0; } int fast_plbu(u32 *x) { return 0; } int fast_psb(u32 *x) { return 0; }
md_t md = { .clk = 7280 };
static u8 *rom, *ram, io[4096], shadow[65536], ioshadow[4096];
#define ROMSZ 0x100000
static struct { u32 a; u8 old, new; } jrn[512]; static int nj, logging;
static void put(u32 a, u8 v) {
    a &= 0xffffff; u8 *p;
    if (a >= 0xe00000) p = ram + (a & 0xffff); else if (a >= 0x400000) p = io + (a & 0xfff); else return;
    if (logging && nj < 512) { jrn[nj].a = a; jrn[nj].old = *p; nj++; }
    *p = v;
}
static u8 peek(u32 a) { a &= 0xffffff; return a >= 0xe00000 ? ram[a & 0xffff] : a >= 0x400000 ? io[a & 0xfff] : rom[a & (ROMSZ - 1)]; }
u32 bus_r8(u32 a) { return peek(a); } u32 bus_r16(u32 a) { a &= ~1; return peek(a) << 8 | peek(a + 1); }
void bus_w8(u32 a, u32 v) { put(a, v); } void bus_w16(u32 a, u32 v) { a &= ~1; put(a, v >> 8); put(a + 1, v); }
void bus_irq_ack(int l) {}
u32 vdp_wait(u32 mask, u32 ago) { return 0; }
u32 vdp_asks(u32 pc) { return 0; }
void vdp_write(u32 a, u32 v) { bus_w16(0xc00000 | a, v); }
void z80_area_w(u32 a, u32 v) { put(a, v); }
void vdp_write32(u32 a, u32 v) { bus_w16(a, v >> 16); bus_w16(a + 2, v & 0xffff); }
#ifndef SEED
#define SEED 12345
#endif
static u32 seed = SEED; static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
vdp_t vdp; s32 (*wait_int_at)(int); int wait_ints, wait_changed;
extern u8 jit_wary; void jit_old(u32); extern void jit_enter(void *); extern void *jit_lookup(u32); void jit_next(void), jit_forget(int);

static int ealen(int ea, int sz) { int m = ea >> 3 & 7; return m < 5 ? 0 : m < 7 ? 1 : (ea & 7) == 1 ? 2 : (ea & 7) == 4 ? (sz == 2 ? 2 : 1) : 1; }
static void ea_ext(u16 **p, int ea, int sz) {
    int m = ea >> 3 & 7, n = ea & 7;
    if (m < 5) return;
    u16 x = rnd() & 0xfffe;
    if (m == 5) x = (s16)x >> 6 & ~1;
    if (m == 6 || (m == 7 && n == 3)) x = 0x4000 | (rnd() & 0x3800) | (rnd() & 0x7e);
    if (m == 7 && n == 0) x = rnd() & 1 ? 0x8000 | (x & 0x7ffe) : 0xfffe & (0xc000 | x);
    if (m == 7 && n == 1) { static const u16 h[4] = { 0x00ff, 0xffff, 0x00c0, 0x0001 }; *(*p)++ = h[rnd() & 3]; }
    if (m == 7 && n == 2) x = (rnd() & 0x7ffe);
    if (m == 7 && n == 4 && sz == 2) *(*p)++ = rnd() & 3 ? rnd() : 0;
    *(*p)++ = x;
}
// writes one random instruction, or returns 0 if this opcode isn't wanted
static int gen(u16 **pp, int seq, u16 *end) {
    u16 op = rnd(), *p = *pp; int ea = op & 63, m = ea >> 3, n = ea & 7, sz = op >> 6 & 3, r = op >> 12, rx = op >> 9 & 7;
    if (r == 10 || r == 15) return 0;
    if (r != 6 && r != 7 && r != 14 && ea > 0x3c) return 0;
    #define EXT(z) do { *p++ = op; ea_ext(&p, ea, z); goto ok; } while (0)
    #define AMOD(k) (seq && (k))
    int bytep = 0;
    switch (r) {
    case 0:
        if ((op & 0x138) == 0x108) { if (seq) return 0; *p++ = op; *p++ = rnd() & 0x3fe; goto ok; }
        if (op & 0x100 || rx == 4) {
            if (m == 1 || (ea >= 0x3a && (sz || ea == 0x3c)) ) return 0;
            if (seq && (m == 3 || m == 4 || (m == 0 && n > 3))) return 0;
            *p++ = op; if (!(op & 0x100)) *p++ = rnd() & 31; ea_ext(&p, ea, 0); goto ok;
        }
        if (ea == 0x3c && sz < 2 && (rx < 2 || rx == 5) && !(op & 0x100)) { *p++ = op; *p++ = rnd() | (rnd() & 1 ? 0x2000 : 0); goto ok; }
        if (rx == 7 || sz == 3 || m == 1 || ea >= 0x3a) return 0;
        if (seq && ((sz == 0 && (m == 3 || m == 4)) || (m == 0 && n > 3))) return 0;
        *p++ = op; if (sz == 2) *p++ = rnd() & 1 ? 0 : rnd(); *p++ = rnd() & 1 ? rnd() & 0xff : rnd(); ea_ext(&p, ea, sz); goto ok;
    case 1: case 2: case 3: {
        sz = r == 1 ? 0 : r == 3 ? 1 : 2; int dm = op >> 6 & 7, de = dm << 3 | rx;
        if (de > 0x39 || (sz == 0 && (m == 1 || dm == 1))) return 0;
        if (seq && (dm == 1 || (dm == 0 && rx > 3) || (sz == 0 && (m == 3 || m == 4 || dm == 3 || dm == 4)))) return 0;
        *p++ = op; ea_ext(&p, ea, sz); ea_ext(&p, de, sz); goto ok; }
    case 4:
        if (op >= 0x4e00 && op < 0x4e40) return 0;        // (no instructions)
        if (op & 0x100) { if (sz != 3 || m < 2 || m == 3 || m == 4 || ea == 0x3c || seq) return 0; EXT(2); }
        if ((rx == 3 || rx == 2) && sz == 3 && (m == 0 || m == 3 || ea == 0x3c)) { if (seq && n > 3 && m == 0) return 0; if (m == 3 && seq) return 0; EXT(1); }
        if (rx <= 3 && sz == 3) { if (rx) return 0; if (m == 1 || ea >= 0x3a || (seq && m == 0 && n > 3)) return 0; EXT(1); }
        if (rx <= 3 || rx == 5) { if (rx == 5 && sz == 3) sz = 0; if (m == 1 || ea >= 0x3a) return 0; if (seq && ((m == 0 && n > 3) || (sz == 0 && (m == 3 || m == 4)))) return 0; EXT(sz); }
        if (rx == 4 && sz == 0) { if (m == 1 || ea >= 0x3a || (seq && (m == 3 || m == 4 || (m == 0 && n > 3)))) return 0; EXT(0); }
        if (rx == 4 && sz == 1) { if (m == 1 || m == 3 || m == 4 || ea == 0x3c || (seq && m == 0 && n > 3)) return 0; EXT(2); }
        if (rx == 4 && m == 0) { if (seq && n > 3) return 0; EXT(1); }
        if (rx == 4 || (rx == 6 && sz >= 2)) {
            if (m < 2 || ea == 0x3c) return 0;
            if (rx == 4 && (m == 3 || ea >= 0x3a)) return 0; if (rx == 6 && m == 4) return 0;
            *p++ = op; *p++ = seq && rx == 6 ? rnd() & 15 : rnd(); ea_ext(&p, ea, 1); goto ok;
        }
        if ((op & 0xfff0) == 0x4e60 && !seq) { *p++ = op; goto ok; }
        if (rx == 7 && op != 0x4e71) { if (seq || !(m == 2 || m == 3)) { if (seq) return 0; if (op == 0x4e75 || sz >= 2) { if (sz >= 2 && (m < 2 || m == 3 || m == 4 || ea == 0x3c)) return 0; EXT(2); } return 0; } *p++ = op; if (m == 2) *p++ = rnd() & 0xfffe; goto ok; }
        if (op == 0x4e71) { *p++ = op; goto ok; }
        return 0;
    case 5:
        if (sz == 3) {
            if (m == 1) { if (seq && n > 3) return 0; *p++ = op; *p = (end - p) * 2; p++; goto ok; }
            if (ea >= 0x3a) return 0; if (seq && (m == 3 || m == 4 || (m == 0 && n > 3))) return 0; EXT(0);
        }
        if (ea >= 0x3a || (m == 1 && sz == 0)) return 0;
        if (seq && ((m == 0 && n > 3) || (m == 1 && rx & 1) || (sz == 0 && (m == 3 || m == 4)))) return 0; EXT(sz);
    case 6: op &= 0xff00; if (seq && (op >> 8 & 15) < 2) return 0; *p++ = op; *p = (end - p) * 2; p++; goto ok;
    case 7: if (op & 0x100 || (seq && rx > 3)) return 0; *p++ = op; goto ok;
    case 14:
        if (sz == 3) { if (op & 0x800 || m < 2 || ea >= 0x3a) return 0; EXT(1); }
        if (seq && n > 3) return 0; *p++ = op; goto ok;
    default: {
        if (sz == 3) {
            int l = r == 8 || r == 12 ? 1 : 1 + (op >> 8 & 1);
            if ((r == 8 || r == 12) && (m == 1 || (seq && rx > 3))) return 0;
            if ((r == 9 || r == 13 || r == 8) && seq) return 0;
            EXT(l);
        }
        if (sz == 0 && m == 1 && !(op & 0x100)) return 0;
        if ((r == 8 || r == 12) && m == 1 && !(op & 0x100)) return 0;
        if (op & 0x100) {
            if (r == 12 && m < 2) { if (sz && seq) return 0; if (sz == 3 || (sz == 2 && m == 0)) return 0; if (sz && (sz == 1 || m == 1)) { *p++ = op; goto ok; } }
            if (r == 8 && m < 2 && sz) return 0;
            if (r == 11 && m == 1) { if (seq && sz == 0) return 0; *p++ = op; goto ok; }
            if (m < 2) { if (seq && (sz == 0 || rx > 3)) return 0; if (seq && r != 11 && m == 1 && sz == 0) return 0; if (seq && r == 11 && n > 3) return 0; *p++ = op; goto ok; }
            if (ea >= 0x3a) return 0; if (seq && sz == 0 && (m == 3 || m == 4)) return 0; EXT(sz);
        }
        if (seq && (rx > 3 && r != 11)) return 0;
        if (seq && sz == 0 && (m == 3 || m == 4)) return 0;
        EXT(sz); }
    }
ok: (void)bytep; *pp = p; return 1;
}

static u32 behind;              // behind the last instruction
u8 md_look;                     // (jit_wait_sample() sets it, for md.c)
static int brief;               // so many clocks, not a random number of them
static int fails, flags, odds;  // flags: address registers start with something in the upper byte (1: code for it, 2: the interpreter as long as they do). odds: A0 is odd
static void one(u32 pc, int n, int endpc) {
    static m68k_t st, a, b; memset(&st, 0, sizeof st);
    for (int i = 0; i < 8; i++) st.r[i] = i < 4 ? (rnd() & 3 ? rnd() : (rnd() & 1 ? 0 : 0x7fff7f80 + (rnd() & 0xff))) : (u32)(s32)((s16)rnd() >> 5 & ~1);
    for (int i = 0; i < 8; i++) st.r[8 + i] = i == 4 ? 0x40000 + (rnd() & 0x3fffe) : i == 5 ? 0xc02000 + (rnd() & 0x1ffe) : (rnd() & 1 ? 0xffff0000 : 0x00ff0000) + 0x4000 + (rnd() & 0x7ffe);
    jit_wary = flags == 1; jit_want_flush = flags == 2 ? 4 : 0; jit_wait_sample(); if (flags) for (int i = 0; i < 7; i++) if (!(rnd() & 3)) st.r[8 + i] = (st.r[8 + i] & 0xffffff) | rnd() << 24;      // flags in the upper byte
    st.r[8] |= odds;
    cpu68k = st; cpu68k.super = 1; cpu68k.imask = 7; m68k_set_ccr(rnd() & 31); cpu68k.pc = pc; cpu68k.cycles = -1; cpu68k.othersp = 0x00ff8000; st = cpu68k;
    nj = 0; logging = 1; int cy = 0, few = brief ? brief : rnd() & 3 ? 1 << 30 : 1 + (rnd() & 63); u32 at = pc;
    for (int i = 0; i < n && cy < few; i++) { u32 s[2] = { cpu68k.r[15], cpu68k.othersp }; if (nj < 460) for (int q = 0; q < 2; q++) for (int z = 1; z <= 14; z++) put(s[q] - z, peek(s[q] - z));    // a trap writes there past the log, 14 bytes after an odd address
        cy += m68k_step(); if ((s32)(cpu68k.r[15] ^ cpu68k.r[15] << 1) < 0) cpu68k.r[15] &= 0xffffff; if (cpu68k.pc == endpc || cpu68k.pc == behind || cpu68k.pc < at || cpu68k.pc > at + 100) break; at = cpu68k.pc; }
    if (!cy) { memcpy(ram, shadow, 65536); for (int i = nj - 1; i >= 0; i--) put(jrn[i].a, jrn[i].old); return; }  // not a real instruction
    logging = 0; a = cpu68k; u32 sra = m68k_get_sr();
    for (int i = 0; i < nj; i++) jrn[i].new = peek(jrn[i].a);
    for (int i = nj - 1; i >= 0; i--) put(jrn[i].a, jrn[i].old);
    cpu68k = st; jit_max_insns = pc >= 0xe00000 ? 64 : n;
    int left; if (cy >= few) { left = few - cy; jit_run(few); } else { left = 0; jit_run(cy); }
    b = cpu68k; u32 srb = m68k_get_sr(); int bad = 0;
    if (memcmp(a.r, b.r, 64) || a.pc != b.pc || ((sra ^ srb) & (cy >= few ? 0xff00 : 0xffff)) || a.othersp != b.othersp) bad = 1;
    if (b.cycles != left && !cpu68k.stopped) bad |= 4;
    for (int i = 0; i < nj; i++) if (peek(jrn[i].a) != jrn[i].new) bad |= 2;
    
    if (bad && fails++ < 12) {
        debugf("BAD %d pc %lx n %d, %d of %d clocks, left %ld want %d:", bad, pc, n, cy, few, b.cycles, left); for (u32 q = pc; q < endpc && q < pc + 40; q += 2) debugf(" %04x", *(u16 *)(q >= 0xe00000 ? ram + (q & 0xffff) : rom + q));
        debugf("\n sr %lx -> %lx got %lx, pc %lx got %lx\n", (u32)0, sra, srb, a.pc, b.pc);
        for (int i = 0; i < 16; i++) if (a.r[i] != b.r[i]) debugf("  %c%d was %lx want %lx got %lx\n", i < 8 ? 'd' : 'a', i & 7, st.r[i], a.r[i], b.r[i]);
        for (int i = 0; i < nj; i++) if (peek(jrn[i].a) != jrn[i].new) debugf("  mem %lx want %x got %x\n", jrn[i].a, jrn[i].new, peek(jrn[i].a));
        for (int i = 0; i < 16; i++) debugf("%lx ", st.r[i]); debugf("\n");
    }
    for (int i = nj - 1; i >= 0; i--) put(jrn[i].a, jrn[i].old);
    // stray writes show up here, now and then, since a full compare is slow
    static int k; if (!(++k & 127) && memcmp(ram, shadow, 65536)) { fails++; debugf("stray write before pc %lx:", pc); for (int i = 0; i < 65536; i++) if (ram[i] != shadow[i]) debugf(" %x: %x, was %x", i, ram[i], shadow[i]); debugf("\n"); memcpy(ram, shadow, 65536); }
}
int main(void) {
    debug_init_isviewer(); extern int jit_warm, jit_odd, jit_want_lane; extern u32 jit_middles; jit_warm = jit_odd = 0;
#ifdef COLD
    jit_warm = 250;     // nothing is translated: cold.S, and m68k_step() for what that leaves
#endif
   
    rom = memalign(0x100000, ROMSZ); ram = memalign(0x10000, 0x10000);
    for (int i = 0; i < 65536; i += 4) *(u32 *)(ram + i) = rnd(); memcpy(shadow, ram, 65536);
    for (int i = 0; i < 4096; i++) io[i] = rnd();
    jit_init(1 << 20); jit_map(rom, ROMSZ, ram);
    for (int w = 2; w < 8; w++) jit_window(w, rom + (w & 1) * 0x80000);     // as peek() has it
    int total = 0, packs = 0;
    for (int round = 0; round < 12 && fails < 12; round++) {
        jit_flush(); jit_want_lane = round >> 1 & 1; flags = round < 8 ? 0 : 1 + (round >> 1 & 1); jit_odd = round & 1 ? 200 : 0;
        for (int i = 0; i < ROMSZ; i += 4) *(u32 *)(rom + i) = 0x4e724e72;
        u16 *p = (u16 *)(rom + 0x400), *lim = (u16 *)(rom + 0x3f000);
        while (p < lim && fails < 12) {
            int seq = round % 3 != 0, want = seq ? 1 + rnd() % 12 : 1, n = 0; u16 *s = p, *end = p + 100;
            u16 *at[13]; while (n < want) { at[n] = p; if (gen(&p, seq, end)) n++; }
            for (int k = 0; k < n - 1; k++) if (*at[k] >> 12 == 6 && rnd() & 1) at[k][1] = (at[k + 1 + rnd() % (n - 1 - k)] - at[k] - 1) * 2;       // some branches stay inside
            behind = (u8 *)p - (u8 *)rom; data_cache_hit_writeback(s, 256);
            one((u8 *)s - rom, n, (u8 *)end - rom); total++;
            // the same again: with other registers and clocks, and from an instruction in the middle on
            for (int again = 0; again < 2 && seq; again++) { one((u8 *)s - rom, n, (u8 *)end - rom); total++; }
            if (seq && n > 4) { int k = 1 + rnd() % (n - 4); one((u8 *)at[k] - rom, n - k, (u8 *)end - rom); total++; }
            // a turn that ends early leaves its way out in the stretch: who comes in anywhere behind it must not notice
            if (seq && n > 4 && !(rnd() & 7)) for (int t = 0; t < 4; t++) for (int k = 1; k < n - 3; k++) {
                brief = 4 + rnd() % (n * 8); one((u8 *)s - rom, n, (u8 *)end - rom); brief = 1 << 30; one((u8 *)at[k] - rom, n - k, (u8 *)end - rom); brief = 0; total += 2;
            }
            p = end + 4;
            // translated code is thrown away a part at a time: what is left has to do without it
            static int turn; if (!(++turn % 150)) jit_next(); if (turn % 170 == 80) jit_forget(1);
            // the last ones, as if they were what a game does most: they move, and then have to do the same as before
            static struct { u32 pc, n, end, behind; } last[12]; static int nl; last[nl].pc = (u8 *)s - rom; last[nl].n = n; last[nl].behind = behind; last[nl++].end = (u8 *)end - rom;
            if (nl == 12) {
                static int k; nl = 0; if (k++ % 12) continue;
                jit_look_around(1000000); jit_look_around(0); jit_old(last[k & 3].pc); for (int i = 0; i < 12; i++) { jit_busy(last[i].pc, 9); jit_busy(last[i].pc | 1, 5); }
                // (and other code is busy too, somewhere in the places they could go to; that changes, so they move again)
                for (int again = 0; again < 1 + (k & 1); again++) {
                    if (again) { jit_look_around(1000000); jit_look_around(0); for (int i = 0; i < 12; i++) { jit_busy(last[i].pc, 9); jit_busy(last[i].pc | 1, 5); } }
                    extern u32 *jit_sample_at; for (int i = 0; i < 60; i++) *jit_sample_at++ = 0x80003000 + ((k * 7 + again * 23 + i % 9) * 32 & 0xfff);
                    packs += jit_pack(1) > 0;
                }
                for (int again = 0; again < 4; again++) for (int i = 0; i < 12; i++) { if (again > 1 && i % (k % 7 + 3) == 2) if (k % 5) jit_next(); else jit_forget(1); behind = last[i].behind; one(last[i].pc, last[i].n, last[i].end); total++; }
            }
        }
    }
    // words at an odd address: this has to go on like the interpreter, which raises the exception for fixed ones. Fixed, by a register, read, written
    static const u16 odd[][3] = { { 0x3038, 1 }, { 0x3010 }, { 0x3028, 0x20 }, { 0x3080 }, { 0x31c0, 0x9001 }, { 0xd050 }, { 0x4a50 }, { 0x3018, 0x3218, 0x3418 }, { 0x3100, 0x3101 }, { 0x3039, 0xff, 0x9001 }, { 0x3039, 0xc0, 1 } };
    jit_flush(); odds = 1;
    for (int k = 0; k < sizeof odd / 6; k++) { u16 *p = (u16 *)(rom + 0x40000 + k * 256), n = k == 7 ? 3 : k == 8 ? 2 : 1; for (int i = 0; i < 3; i++) p[i] = odd[k][i] || (i == 1 && !k) ? odd[k][i] : 0x4e72; data_cache_hit_writeback(p, 256);
        for (int again = 0; again < 20; again++) { one((u8 *)p - rom, n, (u8 *)p - rom + 6); total++; } }
    // what only the supervisor may do, translated for that mode and then met in user mode (ANDI to SR goes there): it has to raise the exception
    static const u16 priv[][3] = { { 0x46fc, 0x2700 }, { 0x46d8 }, { 0x46c1 }, { 0x007c, 0x700 }, { 0x0a7c, 0x2000 }, { 0x4e60 }, { 0x4e69 }, { 0xc041, 0x46c0 }, { 0xc041, 0x4e61 }, { 0xd041, 0x027c, 0x2700 }, { 0xc041, 0x4e61, 0xd041 }, { 0x4e73 } };
    odds = 0;
    // an address register loaded with something in the upper byte, now harmless, now not (0x80 to 0xbf)
    flags = 0;
    for (int k = 0; k < 40; k++) { u16 *p = (u16 *)(rom + 0x44000 + k * 256); p[0] = 0x2c50; p[1] = 0x1a16; p[2] = 0x4e72; data_cache_hit_writeback(p, 16);
        for (int again = 0; again < 20; again++) { one((u8 *)p - rom, 2, (u8 *)p - rom + 4); total++; } }
    // short instructions behind a branch, out or over some of them: when it is taken, a stop that was planned behind it stays, and must not reach into the next one
    for (int k = 0; k < 24; k++) { u16 *p = (u16 *)(rom + 0x4c000 + k * 256); int n = 12; p[0] = k & 1 ? 0x4a40 : 0x7000 | k >> 1 & 1; p[1] = 0x6700 | (k < 8 ? n - 2 : 1 + k % (n - 3)) * 2; for (int i = 2; i < n; i++) p[i] = i % 3 ? 0x5280 | (i & 7) : 0x7000 | (i & 7) << 9 | i; p[n] = 0x4e72; data_cache_hit_writeback(p, 256);
        behind = (u8 *)(p + n) - rom; for (int again = 0; again < 60; again++) { int at = 2 + rnd() % (n - 2); brief = 12 + rnd() % 30; one((u8 *)p - rom, n, behind); brief = 1 << 30; one((u8 *)(p + at) - rom, n - at, behind); brief = 0; total += 2; } }
    // a program in work RAM that changes while it is stopped in the middle: what was made of the old one must not go on
    jit_odd = 200;
    for (int k = 0; k < 40; k++) { int n = 10; u16 *p = (u16 *)(ram + 0x1000 + k * 64), *q = (u16 *)(shadow + 0x1000 + k * 64); u32 pc = 0xff1000 + k * 64; behind = pc + n * 2;
        #define ANY (rnd() & 1 ? 0x5280 | (rnd() & 7) << 9 | (rnd() & 3) : 0x7000 | (rnd() & 3) << 9 | (rnd() & 127))
        for (int i = 0; i < n; i++) p[i] = q[i] = ANY; p[n] = q[n] = 0x40c0; p[n + 1] = q[n + 1] = 0x4e72;      // (MOVE SR,D0: all flags count)
        for (int again = 0; again < 60; again++) {
            brief = 4 + rnd() % 60; one(pc, n, behind); int at = (cpu68k.pc - pc) / 2; if (at < 1 || at >= n) continue;
            int i = rnd() % n; if (again & 1) p[i] = q[i] = ANY; brief = again & 2 ? 1 << 30 : 4 + rnd() % 60; one(pc + at * 2, n - at, behind); total += 2; } brief = 0; }
    for (int k = 0; k < sizeof priv / 6; k++) { u16 *p = (u16 *)(rom + 0x48000 + k * 256), n = k == 10 ? 3 : k >= 7 && k < 10 ? 2 : 1; p[0] = 0x027c; p[1] = 0xdfff; for (int i = 0; i < 3; i++) p[2 + i] = priv[k][i] ? priv[k][i] : 0x4e72; data_cache_hit_writeback(p, 256);
        for (int again = 0; again < 20; again++) { one((u8 *)(p + 2) - rom, n, (u8 *)p - rom + 10); one((u8 *)p - rom, n + 1, (u8 *)p - rom + 10); total += 2; } }
    debugf("JIT TEST: %d stretches, %d wrong, %ld faults patched, %ld blocks, %ld into the middle, %d times moved together\n", total, fails, jit_faults, jit_blocks, jit_middles, packs);
    debugf("DONE\n");
    while (1) {}
}

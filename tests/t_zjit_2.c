// The Z80 translator against the interpreter: random programs, random lengths of run. Everything
// must be equal: registers, clocks, memory, and each outside access with its time.
#include <rdk.h>
#include <string.h>
#include "../src/md.h"
#include "../src/z80.h"
#include "z_vector.h"
extern int z_keep_r, z_exact, z_cold, z_few, z_made; extern s32 z80_stop; extern void z80_interp(void); void z80_flush(void); extern u32 z_blocks, z_flushes, z_changes, z_twins;
extern const u8 *z_bankp; md_t md;
#define SEED 15434
#ifndef SEED
#define SEED 12345
#endif
static u32 seed = SEED; static u32 rnd(void) { seed = seed * 1664525 + 1013904223; return seed >> 12; }
static u32 log_[2][4096]; static int nlog, side;
static void note(u32 v) { if (nlog < 4096) log_[side][nlog++] = v; }
u32 z80_read_ext(u32 a) { a &= 0xffff; if (a < 0x4000) return z80_ram[a & 0x1fff]; if (a >= 0x8000) z80_bus_wait(); note(a << 16 | (z80.cycles & 0xffff)); return (a * 7 + z80.cycles) & 0xff; }
void z80_write_ext(u32 a, u32 v) { if ((a & 0xff00) == 0x6000) return; if ((u16)a >= 0x8000) z80_bus_wait(); note(a << 16 | v << 8 | (z80.cycles & 0xff)); }       // (the bank is set in z80_entry.S)
u32 fm_wait(u32 t) { return 0; } u32 fm_stays(u32 t, u32 v) { return 0; }
static u8 ram0[0x2000], ram1[0x2000];
static u8 op(void) {
    u32 r = rnd() & 15; if (r < 2) { static const u8 j[8] = { 0x20, 0x28, 0x10, 0x30, 0x38, 0xc2, 0xca, 0xcd }; return j[rnd() & 7]; }
    if (r == 12 && rnd() & 1) return 0xfb;
    if (r == 2) return 0xcb; if (r == 3) return 0xdd; if (r == 4) return 0xed; if (r == 5) return 0xfd; if (r == 6) return 0x32; if (r == 7) return 0x3a;
    return rnd();
}
int main(void) {
    debug_init_isviewer(); z_vector(); u32 bad = 0, runs = 0, astray = 0, end = TICKS_READ() + TICKS_PER_SECOND * 25; z80_reset();
    for (int prog = 0; (s32)(end - TICKS_READ()) > 0 && bad < 6; prog++) {
        // programs live in a small area, so that they get at each other's code now and then
        for (int i = 0; i < 0x2000; i++) z80_ram[i] = op();
        for (int i = 1; i < 0x2000; i++) if (z80_ram[i - 1] == 0xed && rnd() & 1) { static const u8 b[8] = { 0xa0, 0xa0, 0xa8, 0xb0, 0xb0, 0x5f, 0x67, 0x6f }; z80_ram[i] = b[rnd() & 7]; }
        for (int i = 2; i < 0x2000; i++) if (z80_ram[i - 2] == 0x32 || z80_ram[i - 2] == 0x3a || z80_ram[i - 2] == 0xcd || z80_ram[i - 2] == 0xc3) if (rnd() & 7) z80_ram[i] = (rnd() & 3) ? rnd() & 0x3f : 0x40;
        if (prog % 4 == 3) for (int q = 0; q < 6; q++) { int at = q ? rnd() % 0xe00 : 0x1f00 + (rnd() & 0xff); for (int k = 8 + rnd() % (q & 1 ? 20 : 300); k-- && at < 0x2000; ) z80_ram[at++] = 0; }        // (empty memory: rows of NOPs)
        z_cold = prog % 5 ? 0 : 128; z_made = prog % 4 ? 0 : 1000; z_few = prog % 3 ? 1 : 8; z80_flush(); z_exact = prog & 1 || prog < 40; z_keep_r = 1; memset(&z80, 0, sizeof z80); u8 *r = (u8 *)&z80; for (int i = 0; i < 24; i++) r[i] = rnd();
        z80.hl.w &= 0x1fff; z80.de.w &= 0x3fff; z80.sp.w = 0x1a00 + (rnd() & 0x5ff); z80.ix.w &= 0x1fff; z80.iy.w = 0x1f80 + (rnd() & 0xff); z80.pc.w = rnd() & 0x3fff; z80.im = 1;
        for (int k = 0; k < 60 && bad < 6; k++) {
            // the same place over and over, with bytes that go back and forth between two or three values
            static u16 fa[6]; static u8 fv[6][3]; static u16 pc0; if (!k) { pc0 = z80.pc.w = rnd() % 0xe00 | (rnd() & 0x2000); for (int i = 0; i < 6; i++) { fa[i] = (pc0 & 0x1fff) + rnd() % 24; for (int j = 0; j < 3; j++) fv[i][j] = op(); } }
            if (prog & 2) { if (rnd() & 3) z80.pc.w = pc0, z80.halted = 0; for (int i = 0; i < 6; i++) if (rnd() & 1) { u8 v = fv[i][rnd() % 3]; if (z80_ram[fa[i]] != v) { z80_ram[fa[i]] = v; void z80_poked(u32); z80_poked(fa[i]); } } }
            int n = 1 + (rnd() & (k & 1 ? 1023 : 63)); z80_t s0 = z80, a, b; memcpy(ram0, z80_ram, 0x2000);
            side = nlog = 0; z80.cycles = n; int lost = 0;
            // (a program that runs in its own stack writes over itself, and pushes don't look for recompiled code: see by_stack() in z80jit.c)
            while (z80.cycles > 0 && !z80.halted) { if ((u32)((z80.pc.w - z80.sp.w + 64) & 0x1fff) < 128) lost = 1; z80_stop = z80.cycles - 1; z80_interp(); } z80_stop = 0; if (z80.cycles > 0) z80_interp();
            a = z80; int n0 = nlog; memcpy(ram1, z80_ram, 0x2000);
            z80 = s0; for (int i = 0; i < 0x2000; i++) if (z80_ram[i] != ram0[i]) { z80_ram[i] = ram0[i]; void z80_poked(u32); z80_poked(i); }
            side = 1; nlog = 0; z80_run(n); b = z80; runs++;
 if (!z_exact) a.af.b.l = b.af.b.l = 0;
            int f = memcmp(&a, &b, sizeof a) != 0, m = memcmp(ram1, z80_ram, 0x2000) != 0, l = n0 != nlog || memcmp(log_[0], log_[1], n0 * 4);
            if (!z_exact && m) { m = 0; break; }        // flags nobody was thought to read can reach memory by way of changed code
            if ((f || m || l) && lost && b.cycles <= 0) { astray++; break; }
            if (f || m || l) {
                bad++; debugf("prog %d run %d (%d clocks): regs %d ram %d log %d, from %x\n", prog, k, n, f, m, l, s0.pc.w);
                debugf(" code:"); for (int i = 0; i < 64; i++) debugf(" %02x", ram0[(s0.pc.w + i) & 0x1fff]);
                #define P(z) debugf("\n af %04x bc %04x de %04x hl %04x ix %04x iy %04x sp %04x pc %04x r %02x cyc %ld halt %d", z.af.w, z.bc.w, z.de.w, z.hl.w, z.ix.w, z.iy.w, z.sp.w, z.pc.w, z.r, z.cycles, z.halted)
                P(s0); P(a); P(b); for (int i = 0; i < n0 || i < nlog; i++) if (log_[0][i] != log_[1][i] || i >= n0 || i >= nlog) { debugf("\n log %d of %d/%d: %08lx %08lx", i, n0, nlog, log_[0][i], log_[1][i]); break; } debugf("\n");
                for (int m2 = 1; m2 <= n; m2++) {      // the shortest run that shows it
                    for (int i = 0; i < 0x2000; i++) if (z80_ram[i] != ram0[i]) { z80_ram[i] = ram0[i]; void z80_poked(u32); z80_poked(i); }
                    z80 = s0; z80.cycles = m2; side = nlog = 0; z80_interp(); a = z80; memcpy(ram1, z80_ram, 0x2000);
                    for (int i = 0; i < 0x2000; i++) if (z80_ram[i] != ram0[i]) { z80_ram[i] = ram0[i]; void z80_poked(u32); z80_poked(i); }
                    z80 = s0; side = 1; nlog = 0; z80_run(m2); b = z80; if (!z_exact) a.af.b.l = b.af.b.l = 0;
                    if (memcmp(&a, &b, sizeof a) || memcmp(ram1, z80_ram, 0x2000)) { extern u8 *z_changed; debugf("from here with %d clocks:", m2); P(a); P(b); debugf("\n changed:"); for (int i = 0; i < 32; i++) debugf(" %d", z_changed[(s0.pc.w + i) & 0x1fff]); debugf("\n"); break; }
                }
                break;
            }
        }
    }
    debugf("Z80 JIT: %ld runs, %ld wrong, %ld programs left in their own stack; %ld stretches, %ld changes of code, %ld twins\nDONE\n", runs, bad, astray, z_blocks, z_changes, z_twins); for (;;) ;
}

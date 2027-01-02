// The Z80 translator against the interpreter: loops that wait, for a byte of the RAM or for the sound chip, and some that only
// look like it. z_back in src/z80_entry.S skips rounds of them, and everything must be as if it hadn't.
#include <rdk.h>
#include <string.h>
#include "../src/md.h"
#include "../src/z80.h"
#include "z_vector.h"
extern int z_keep_r, z_cold, z_looks; extern void z80_interp(void); extern s32 z80_stop; extern u32 z_blocks; md_t md; void z80_poked(u32);
#ifndef SEED
#define SEED 4711
#endif
static u32 seed = SEED; static u32 rnd(void) { seed = seed * 1664525 + 1013904223; return seed >> 12; }
#define NOW 0x100000u
static u32 skips; static u8 then;
static u32 flag(u32 t) { return (t >= snd_t_next ? then : snd_t_flag) | ((s32)t - snd_busy < 1344) << 7; }
u32 z80_read_ext(u32 a) { a &= 0xffff; if (a < 0x4000) return z80_ram[a & 0x1fff]; if (a >= 0x8000) { z80_bus_wait(); return z80.cycles & 255; } return flag(NOW - z80.cycles * 15); }
void z80_write_ext(u32 a, u32 v) { }
u32 fm_wait(u32 t) { return 0; }
u32 fm_stays(u32 t, u32 v) {
    if (flag(t) != v) return 0; u32 n = 1000000; if (t < snd_t_next && snd_t_next - t < n) n = snd_t_next - t;
    if ((s32)t - snd_busy < 1344 && snd_busy + 1344 - t < n) n = snd_busy + 1344 - t;
    skips += n >= 1500; return n / 15;
}
static u32 at; static void b(u32 v) { z80_ram[at++] = v; } static void w(u32 v) { b(v); b(v >> 8); }
#define VAR (0x1800 + (rnd() & 3))
static void item(int depth) {       // a piece of a loop
    u32 k = rnd() % 30;
    switch (k) {
    case 0: case 1: case 2: b(0x3a); w(VAR); break;
    case 3: case 4: b(0x3a); w(0x4000); break;
    case 5: b(0x21); w(VAR); b(0x7e); break;
    case 6: b(0xb7); break;
    case 7: b(0xe6); b(rnd()); break;
    case 8: b(0x32); w(VAR); break;
    case 9: b(0xc5); b(0xd5); b(0xd1); b(0xc1); break;
    case 10: if (depth && rnd() & 1) { u32 q = 0x400 + (rnd() & 3) * 0x40; b(0xcd); w(q); b(0xcd); w(q); break; } if (depth) { b(0xcd); w(0x400 + (rnd() & 3) * 0x40); } break;
    case 11: b(0xe3); b(0xe3); break;
    case 12: b(0x07); break;
    case 13: b(0x06); b(1 + (rnd() & 7)); b(0x10); b(0xfe); break;
    case 14: if (!(rnd() & 3)) { b(0x0b); b(0x78); b(0xb1); } break;
    case 15: if (!(rnd() & 7)) b(0x34); break;
    case 16: b(0xd9); b(0xd9); break;
    case 17: if (rnd() & 1) { b(0xd9); b(0x23); b(0xd9); break; } if (!(rnd() & 7)) b(0xd9); break;
    case 18: if (!(rnd() & 7)) { b(0x3a); w(0x8000); } break;
    case 19: b(0xf3); b(0xfb); break;
    case 20: if (!(rnd() & 3)) { b(0xed); b(0x5f); b(0xe6); b(0x0f); } break;
    case 21: b(0x22); w(0x1804); break;
    case 22: if (depth && !(rnd() & 3)) { b(0xed); b(0x73); w(0x1806); b(0xe1); b(0xe5); b(0x31); w(0x1900 + (rnd() & 1) * 2); } break;
    case 23: b(0xdd); b(0x7e); b(rnd() & 3); break;
    case 24: b(0xdd); b(0x77); b(rnd() & 3); break;
    case 25: { u32 v = VAR; b(0x3a); w(v); b(0x3c); b(0x32); w(v); break; }              // counts
    case 26: if (rnd() & 1) { b(0x2a); w(0x1804); b(0x23); b(0x22); w(0x1804); } break;
    case 27: if (rnd() & 1) { b(0xdd); b(0x34); b(rnd() & 7); } break;
    case 28: if (rnd() & 1) { b(0x21); w(VAR); b(0x35); } break;
    default: if (!(rnd() & 3)) { b(0xf5); b(0xc9 ^ 0x38); } else b(0x00);
    }
}
static const u8 cond[6] = { 0x20, 0x28, 0x30, 0x38, 0x20, 0x28 };
static u8 ram0[0x2000], ram1[0x2000];
int main(void) {
    debug_init_isviewer(); z_vector(); u32 bad = 0, runs = 0, prog, clocks = 0, mine = 0, its = 0, end = TICKS_READ() + TICKS_PER_SECOND * 20; z80_reset(); md.z80_t = NOW;
    for (prog = 0; (s32)(end - TICKS_READ()) > 0 && bad < 6; prog++) {
        memset(z80_ram, 0xc9, 0x2000); for (int i = 0x1800; i < 0x2000; i++) z80_ram[i] = 0; for (int i = 0; i < 4; i++) z80_ram[0x1800 + i] = rnd() & 1 ? 0 : rnd();
        for (int s = 0; s < 4; s++) { at = 0x400 + s * 0x40; if (rnd() & 1) { b(0x18); b(2); b(0xb7); b(0xc9); b(0x18); b(0xfc); continue; } for (int k = rnd() & 3; k--; ) item(0); if (rnd() & 1) { b(cond[rnd() % 6]); u32 o = 0x400 + s * 0x40 - at - 1; b(o); } b(0xc9); }
        at = 0x100; int len = rnd() % 6 + (prog & 1); for (int k = 0; k < len; k++) { u32 f = at; item(1); if (!(rnd() & 7) && at - f < 20) { b(cond[rnd() % 6]); b(f - at - 1); } }
        if (rnd() & 1) { b(cond[rnd() % 6]); b(0x100 - at - 1); } for (int k = rnd() & 3; k--; ) item(1); if (rnd() & 1) { b(0xc3); w(0x100); } else { b(0x18); b(0x100 - at - 1); }
        z_cold = 0; z_looks = 2; z_keep_r = prog & 1; z80_flush(); memset(&z80, 0, sizeof z80); u8 *r = (u8 *)&z80; for (int i = 0; i < 24; i++) r[i] = rnd(); z80.sp.w = 0x1900; z80.ix.w = 0x1800; z80.pc.w = 0x100; z80.im = 1;
        for (int k = 0; k < 24 && bad < 6; k++) {
            int n = 1 + (rnd() & (k & 1 ? 8191 : 255)); if (rnd() & 1) { u32 a = VAR; z80_ram[a] = rnd() & 1 ? 0 : rnd(); z80_poked(a); }
            snd_t_flag = rnd() & 3; then = rnd() & 3; snd_t_next = NOW - (rnd() % (n + n / 2 + 1)) * 15 + (rnd() & 1 ? 0 : 20000); snd_busy = NOW - 1344 - (rnd() % (n + n / 2 + 1)) * 15;
            z80_t s0 = z80, x, y; memcpy(ram0, z80_ram, 0x2000);
            z80.cycles = n; u32 t = TICKS_READ(); while (z80.cycles > 0 && !z80.halted) { z80_stop = z80.cycles - 1; z80_interp(); } z80_stop = 0; if (z80.cycles > 0) z80_interp(); its += TICKS_READ() - t;
            x = z80; memcpy(ram1, z80_ram, 0x2000); z80 = s0; for (int i = 0; i < 0x2000; i++) if (z80_ram[i] != ram0[i]) { z80_ram[i] = ram0[i]; z80_poked(i); }
            t = TICKS_READ(); z80_run(n); mine += TICKS_READ() - t; y = z80; runs++; clocks += n; x.af.b.l = 0; u8 f = y.af.b.l; y.af.b.l = 0; if (!z_keep_r) x.r = y.r = 0;
            int m = 0; for (int i = 0; i < 0x2000; i++) if (z80_ram[i] != ram1[i] && !(i >= 0x1810 && i < 0x1910)) m = i + 1;       // (flags nobody reads can be pushed)
            if (memcmp(&x, &y, sizeof x) || m) {
                bad++; debugf("prog %ld run %d (%d clocks): ram %x\n code:", prog, k, n, m); for (int i = 0; i < 64; i++) debugf(" %02x", ram0[0x100 + i]);
                #define P(z) debugf("\n af %04x bc %04x de %04x hl %04x ix %04x iy %04x sp %04x pc %04x r %02x cyc %ld", z.af.w, z.bc.w, z.de.w, z.hl.w, z.ix.w, z.iy.w, z.sp.w, z.pc.w, z.r, z.cycles)
                P(s0); P(x); P(y); debugf("\n"); break;
            }
            z80.af.b.l = f;
        }
    }
    debugf("Z80 waits: %ld programs, %ld runs, %ld wrong; %ld long waits for the chip, %ld clocks in %ld us, the interpreter %ld us\nDONE\n", prog, runs, bad, skips, clocks, (u32)TICKS_TO_US(mine), (u32)TICKS_TO_US(its)); for (;;) ;
}

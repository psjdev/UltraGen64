#ifndef Z80_H
#define Z80_H
#include "m68k.h"
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
typedef union { struct { u8 h, l; } b; u16 w; } pair_t;
#else
typedef union { struct { u8 l, h; } b; u16 w; } pair_t;
#endif
typedef struct {
    pair_t af, bc, de, hl, ix, iy, sp, pc, af2, bc2, de2, hl2;
    u8 i, r, r7, iff1, iff2, im, halted, irq, ei_wait;
    s32 cycles;             // left in this run; memory hooks may read it
} z80_t;
extern z80_t z80;
extern u8 z80_ram[0x2000];
void z80_reset(void);
void z80_flush(void);                      // forgets translated code (N64)
void z80_tidy(void);
int z80_ahead(void);                       // makes a stretch of code that a busy frame had no time for (N64)
void z80_run(s32 cycles);   // runs at least this long; z80.cycles <= 0 after
// The cartridge's bus is the 68000's: the Z80 gets it three clocks later, or when a copy to the video chip is over
// (z80_lim: what is left of the run at that time). z80_pen adds up what that took, for the translated code.
extern s32 z80_lim, z80_pen; extern u32 z80_rom_reads;
#define Z80_NOLIM 0x3fffffff
static inline void z80_bus_wait(void) { z80_rom_reads++; s32 c = z80.cycles, n = (c > z80_lim ? z80_lim : c) - 3; z80_pen += c - n; z80.cycles = n; }
// everything that isn't the Z80's own RAM
u32 z80_read_ext(u32 a); void z80_write_ext(u32 a, u32 v);
// a stretch of translated code (z80jit.c; crash.c reads them too)
typedef struct { u16 lo, hi; u32 *code, *other, *out; } zblock_t;     // other: where it goes if the first instruction is another now; out: its jump out when the clocks don't suffice
#endif

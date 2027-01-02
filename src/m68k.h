// 68000 state, shared by the interpreter and the translator (dynarec).
#ifndef M68K_H
#define M68K_H
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;

// Field order is known to the assembly in jit_entry.S.
typedef struct {
    u32 r[16];      // 0x00 D0-D7, A0-A7
    u32 fn;         // 0x40 N = bit 31
    u32 fz;         // 0x44 Z set when 0
    u32 fc;         // 0x48 0 or 1
    u32 fv;         // 0x4C V = bit 31
    u32 fx;         // 0x50 0 or 1
    u32 pc;         // 0x54
    s32 cycles;     // 0x58 cycles left in this run
    u32 othersp;    // 0x5C the stack pointer not in use
    u8  super, trace, imask, stopped; // 0x60
    u32 irq;        // 0x64 pending level
} m68k_t;
extern m68k_t cpu68k;

static inline u32 m68k_sr(void) {
    return (cpu68k.trace << 15) | (cpu68k.super << 13) | (cpu68k.imask << 8) | (cpu68k.fx << 4) |
           ((cpu68k.fn >> 31) << 3) | ((cpu68k.fz == 0) << 2) | ((cpu68k.fv >> 31) << 1) | cpu68k.fc;
}
u32  m68k_get_sr(void);
void m68k_set_sr(u32 sr);
void m68k_set_ccr(u32 ccr);
int  m68k_step(void);             // one instruction; returns its cycles
void m68k_reset(void);
int  m68k_take_irq(void);         // 1 if an interrupt was taken
extern struct md_wide { uint32_t h, vb; uint8_t on, hint; } md_wide; void md_settle(void);       // line interrupts that are masked (lines.c)
void m68k_exception(int vector, u32 pushed_pc);
// fixed part of an instruction's time; -1 where the opcode is not legal
int  m68k_ea_cycles(int ea, int size);

// the bus, given by the machine (or by a test)
u32 bus_r8(u32 a);  u32 bus_r16(u32 a);
void bus_w8(u32 a, u32 v); void bus_w16(u32 a, u32 v);
void bus_irq_ack(int level);
#endif

// see wait.c
#ifndef WAIT_H
#define WAIT_H
#include "m68k.h"
#define WAIT_OPS 24
#define WAIT_LOG 64
#define WAIT_STEPS 400
typedef struct {            // a turn of a waiting loop: where it starts, with what (regs: the registers that it has to do with), and all it does
    u32 pc, r[16], othersp, sr; u16 regs; s32 len; u8 mask, once, nops, nlog, bits, hands;     // len: its clocks, 0: nothing known; mask: the lowest on the way; once: not to be used again;
                            // bits: what of the video chip's status it goes by; hands: only the Z80's bus and memory are met
    struct wait_op { u8 kind : 4, z : 4, sort; s16 cost; s32 at; u32 a, v; } op[WAIT_OPS];      // its accesses to chips; sort: LIVE, PAD, STATUS; z: see turns(); at: clocks into the turn
    struct { u16 a; u8 was, set; } log[WAIT_LOG + 64];      // the memory it uses (one instruction writes 64 at most); set: written before it is read
} wait_t;
extern u8 spy, spy_bad; extern u32 (*wait_trace)[2]; extern int wait_steps;
u32 spy_on(int kind, u32 a, u32 v); void spy_ram(u32 a, int set);
int wait_skip(wait_t *w); int wait_regs(const wait_t *w); int wait_input(wait_t *w);
#endif

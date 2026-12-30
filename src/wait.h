// see wait.c
#ifndef WAIT_H
#define WAIT_H
#include "m68k.h"
#define WAIT_OPS 48
#define WAIT_AREA 912       // bytes for a turn's accesses to chips, from the front, and the memory it uses, from the back
#define WAIT_STEPS 400
typedef struct {            // a turn of a waiting loop: where it starts, with what (regs: the registers that it has to do with), and all it does
    u32 pc, r[16], othersp, sr; u16 regs; s32 len; u16 shut; u8 mask, once, nops, nlog, bits, hands, dead;     // len: its clocks, 0: nothing known; shut: the most of them without letting an interrupt in; mask: the lowest on the way; once: not to be used again;
                            // bits: what of the video chip's status it goes by; hands: only the Z80's bus and memory are met; dead: flags that nothing asks for there (translated code leaves them as they were)
    union {
        struct wait_op { u32 kind : 2, sort : 2, z : 4, a : 24; s16 cost, at, in; u16 v; } op[WAIT_AREA / 12];      // its accesses to chips; sort: LIVE, PAD, STATUS; z: see turns(); at: clocks into the turn; in: where an interrupt could last come before it
        struct wait_log { u16 a; u8 was, set; } logs[WAIT_AREA / 4];      // the memory it uses; set: written before it is read
    };
} wait_t;
#define WAIT_LOG(w, k) (w)->logs[WAIT_AREA / 4 - 1 - (k)]
extern u8 spy, spy_bad; extern u32 (*wait_trace)[2]; extern int wait_steps;
u32 spy_on(int kind, u32 a, u32 v); void spy_ram(u32 a, int set);
extern s32 (*wait_int_at)(int n); extern int wait_ints, wait_changed;
int wait_skip(wait_t *w); int wait_regs(const wait_t *w); int wait_input(wait_t *w);
#endif

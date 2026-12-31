// The SVP's state, shared by svp.c and the translator svpjit.c
#include "md.h"
typedef struct {
    struct { u16 none, v; } ram[512];       // two banks of 256 words, each in the second half of 32 bits: LWL and SWL move those from and to the upper half of a register
    u32 a; u16 x, y, st, pc; u32 sp; struct { u32 *code, pc; } stack[8]; u8 half_, set, stop;      // sp: times 8; code: where translated code goes on
    u32 pmc, from[8], to[8];    // the pointers into the memory outside: mode << 16 | address, one to read and one to write for each port
    u8 r[8];                    // half_: PMC has its address; set: has its mode too
    u16 xst, state;             // the word between the two processors; bit 1: the 68000 wrote it, bit 0: the SVP did
    s32 left; u32 key;          // clocks to go; key: which translated code fits now
    u32 was_a, was_xy, was_pc, was_pmc, was_from[8]; u8 ended, high, fresh, waits; u32 t;      // was: at the last jump back; ended: the time is looked at now; fresh: new program memory; waits: only the 68000 can end the loop it is in
    u16 *fast;                  // 1 KW of program memory
} svp_t;
extern svp_t S;
void svp_step(void); u32 svp_port(int n, int write, u32 v); int svp_quiet(u32 from, u32 to), svp_waits(u32 to);
int svpjit_init(void); void svpjit_run(void), svpjit_fresh(void); extern u32 *svpjit_go;      // fresh: the program memory was written
#define P_ ((u32)((s32)(s16)S.x * (s16)S.y) << 1)
#define ROM_CLOCKS 5
#define SVP16(p) ((p)[0] << 8 | (p)[1])

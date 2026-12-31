// The chip's queue for writes, for vdp.c and fast.c
#pragma once
#include "md.h"
extern u32 sat_base, hs_base, queue[4], queue_line, queue_end; extern u8 in_display; extern int queue_at, queue_slot, queue_wide;
// While the picture is drawn the chip takes a write only in 16 or 18 places of a line, and VRAM needs two for a word;
// four words can wait, the 68000 has to wait with the fifth. The places were measured on Nuked-MD (tests/beam/slots.s):
// master clocks from where the horizontal counter is 0, 256 pixels wide and 320.
static const u16 slots[2][32] = {
    { 109, 269, 429, 749, 909, 1069, 1389, 1549, 1709, 2029, 2189, 2349, 2649, 2669, 2969, 3229, 3420 + 109, 3420 + 269, 3420 + 429 },
    { 99, 227, 355, 611, 739, 867, 1123, 1251, 1379, 1635, 1763, 1891, 2147, 2275, 2403, 2643, 2659, 3053, 3420 + 99, 3420 + 227, 3420 + 355 } };
// where to begin the search in a line at this time: never too far on (three places in 655 clocks, less than either row has)
#define SLOT_NEAR(x) ((x) * 75 >> 14)
#ifdef N64
#include "jit.h"
// The clocks may run out before the translated stretch that wrote ends: jit_late() in jit.c looks at that.
extern u32 jit_x[]; extern void fast_late(void);
void waited(void);
#define WAITED() do { if (cpu68k.cycles < 256) waited(); } while (0)
#else
#define WAITED() do { } while (0)
#endif
// the 68000 waits until then (a call: it's out of the way of the writes that don't have to)
#ifdef N64
u32 queue_wait(u32 q, u32 t);       // in fast.c
#else
static inline u32 queue_wait(u32 q, u32 t) { u32 w = TO_68K(q - t) + 1; cpu68k.cycles -= w; return t + TO_MCLK(w); }
#endif
static inline __attribute__((always_inline)) void queue_put(int wide, int vram) {
    u32 t = TO_MCLK(md.slice_end - md.held - cpu68k.cycles), q = queue[queue_at];
    if (t >= queue_end) return;          // a stretch of translated code went on beyond the last line
    if (q > t) t = queue_wait(q, t);
    q = queue[(queue_at + 3) & 3]; if (q < t) q = t;
    // the search goes on where the last one ended
    int k = queue_slot + 1; if (wide != queue_wide) k = 0, queue_wide = wide;
    while (q - queue_line >= MCLK_LINE) { queue_line += MCLK_LINE; k -= wide ? 18 : 16; }
    const u16 *s = slots[wide]; u32 x = q - queue_line; if (k <= 0) k = SLOT_NEAR(x);
    while (x >= s[k]) k++;
    k += vram; queue[queue_at] = queue_line + s[k]; queue_slot = k; queue_at = (queue_at + 1) & 3;
}
// The line counter has eight bits and goes back once on the way down, so that it ends with 255: in America behind line 234 by
// 6, in Europe behind 258 (266 in the high picture) by 57.
#define HV_LAST (LINES == 262 ? 234 : vdp.reg[1] & 8 ? 266 : 258)
#define HV_BACK (LINES == 262 ? 6 : 57)
static inline __attribute__((always_inline)) u32 hv_at(u32 t) {
    u32 l = (t + MCLK_LINE - X_COUNT) / MCLK_LINE, x = t % MCLK_LINE; if (l >= LINES) l -= LINES;
    int wide = vdp.reg[12] & 1; u32 h = wide ? x * 211 / MCLK_LINE : x * 171 / MCLK_LINE;        // in 2-pixel steps
    if (wide) { if (h > 0xb6) h += 0xe4 - 0xb7; } else if (h > 0x93) h += 0xe9 - 0x94;
    if (l > HV_LAST) l -= HV_BACK;
    return (l & 0xff) << 8 | (h & 0xff);
}

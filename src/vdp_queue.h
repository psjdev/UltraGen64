// The chip's queue for writes, for vdp.c and fast.c
#pragma once
#include "md.h"
extern u32 sat_base, hs_base, queue[4], queue_line, queue_end; extern int in_display, queue_at, queue_slot, queue_wide;
// While the picture is drawn the chip takes a write only in 16 or 18 places of a line, and VRAM needs two for a word;
// four words can wait, the 68000 has to wait with the fifth. The places were measured on Nuked-MD (tests/beam/slots.s):
// master clocks from where the horizontal counter is 0, 256 pixels wide and 320.
static const u16 slots[2][32] = {
    { 109, 269, 429, 749, 909, 1069, 1389, 1549, 1709, 2029, 2189, 2349, 2649, 2669, 2969, 3229, 3420 + 109, 3420 + 269, 3420 + 429 },
    { 99, 227, 355, 611, 739, 867, 1123, 1251, 1379, 1635, 1763, 1891, 2147, 2275, 2403, 2643, 2659, 3053, 3420 + 99, 3420 + 227, 3420 + 355 } };
static inline void queue_put(int wide, int vram) {
    u32 t = TO_MCLK(md.slice_end - md.held - cpu68k.cycles), q = queue[queue_at];
    if (t >= queue_end) return;          // a stretch of translated code went on beyond the last line
    if (q > t) { u32 d = q - t, w = TO_68K(d) + 1; cpu68k.cycles -= w; t += TO_MCLK(w); }
    q = queue[(queue_at + 3) & 3]; if (q < t) q = t;
    // the search goes on where the last one ended
    int k = queue_slot + 1; if (wide != queue_wide) k = 0, queue_wide = wide;
    while (q - queue_line >= MCLK_LINE) { queue_line += MCLK_LINE; k -= wide ? 18 : 16; }
    if (k < 0) k = 0;
    const u16 *s = slots[wide]; u32 x = q - queue_line; while (x >= s[k]) k++;
    k += vram; queue[queue_at] = queue_line + s[k]; queue_slot = k; queue_at = (queue_at + 1) & 3;
}

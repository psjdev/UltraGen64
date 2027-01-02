// The shown lines of a picture, for games that take an interrupt on many of them (md_lines in md.c says the same in few
// words). Most line interrupts don't even come here: jit_line in jit_entry.S does those that are nothing special.
#include "md.h"
#include "jit.h"
#define C (&cpu68k)
_Static_assert(__builtin_offsetof(vdp_t, vint) == 245 && __builtin_offsetof(vdp_t, hint) == 246 && __builtin_offsetof(vdp_t, hc) == 248 && __builtin_offsetof(vdp_t, hc_line) == 252
    && __builtin_offsetof(md_t, slice_end) == 72 && __builtin_offsetof(md_t, held) == 76 && __builtin_offsetof(md_t, per_clk) == 80 && __builtin_offsetof(md_t, irq_late) == 120, "jit_line has these");
_Static_assert(__builtin_offsetof(vdp_t, odd) == 244 && __builtin_offsetof(vdp_t, dma_end) == 256 && __builtin_offsetof(vdp_t, marked) == 596 && __builtin_offsetof(vdp_t, marks) == 600
    && __builtin_offsetof(md_t, lines) == 68 && __builtin_offsetof(md_t, pal_tv) == 168 && __builtin_offsetof(frame_t, height) == 3940 && X_COUNT == 2690 && X_BLANK == 2905 && X_BLANK_END == 100, "vdp_stat has these");
extern void jit_lines(void *code, int last, u32 blank);
#define IRQ() (vdp.vint && vdp.reg[1] & 0x20 ? 6 : vdp.hint && vdp.reg[0] & 0x10 ? 4 : 0)
// While the 68000 takes no line interrupts (its mask), nothing ends at a line: they only leave a mark, and when it lets them in again, or
// changes what the line counter counts, md_settle() finds out what has been. Until then cpu68k.irq says that there may be one.
// (Games that load a scene do so like this, and were stopped in the middle of new code at each line.)
struct md_wide md_wide;
void md_settle(void) {
    md_wide.on = 0; vdp.hint = md_wide.hint; u32 at = md.slice_end - md.held - C->cycles, end = md_wide.vb, next = vdp.hc_line + vdp.hc, t = end;
    while (next <= md_wide.h && at >= (t = TO_68K(next * MCLK_LINE - (MCLK_LINE - X_COUNT)))) { vdp.hint = 1; vdp.hc = vdp.reg[10]; vdp.hc_line = next + 1; next = vdp.hc_line + vdp.hc; t = end; }
    C->irq = IRQ(); if (next > md_wide.h || t > end) t = end;
    if (!md.held && C->cycles > 0) C->cycles -= md.slice_end - t, md.slice_end = t;
}
void md_lines(int h, u32 vb) {
    for (;;) {
        if (md_wide.on) md_wide.on = 0, vdp.hint = md_wide.hint, C->cycles += md.held, md.held = 0, md.slice_end -= C->cycles, C->cycles = 0;
        int next = vdp.hc_line + vdp.hc; u32 at = md.slice_end - md.held - C->cycles, t = 0, end = vb;
        while (next <= h && at >= (t = TO_68K(next * MCLK_LINE - (MCLK_LINE - X_COUNT)))) { vdp.hint = 1; vdp.hc = vdp.reg[10]; vdp.hc_line = next + 1; next = vdp.hc_line + vdp.hc; }
        if (at >= vb) return;
        if (vdp.reg[0] & 0x10 && next <= h && t < end) end = t;
        do {
            if (md.irq_late) { at = md_late(at, end); continue; }
            int l = IRQ(); u32 pc = C->pc; C->irq = l; C->cycles = end - at; md.held = 0; md.slice_end = end;
            if (C->imask >= 4 && l <= C->imask && end < vb) {
                C->cycles = vb - at; md.slice_end = end = vb; C->irq = l ? l : 4; md_wide.hint = vdp.hint; vdp.hint = 0; md_wide.h = h; md_wide.vb = vb; md_wide.on = 1;
            }
            if (jit_want_flush | jit_one_step | C->stopped) goto slow;
            if (l > C->imask) {
                u32 a = C->r[15] - 6; if (!C->super || a << 8 < 0xe0000000u || a & 1 || (a & 0xffff) > 0xfffa) goto slow;
                u16 *p = (u16 *)(jit_ram + (a & 0xffff)); p[0] = m68k_sr(); p[1] = pc >> 16; p[2] = pc;
                C->r[15] = a; C->trace = 0; C->imask = l; if (l == 6) vdp.vint = 0; else vdp.hint = 0;
                DEBUG_INT(l) C->irq = IRQ(); C->cycles -= 56; C->pc = pc = ((const u32 *)jit_rom)[24 + l];
            }
            struct jit_ent *e = &JIT_ENT(pc); void *code = e->pc == pc ? e->code : jit_resume(pc);
            if (!code) goto slow;
            jit_x[14] = ((const u32 *)jit_rom)[28]; jit_lines(code, h, vb); end = md.slice_end;
            if (md_wide.on) break;
            if (C->cycles > 0) { at = end - md.held - C->cycles; continue; }     // (rte with the next interrupt waiting already)
            if (0) slow: jit_go(), end = md.slice_end;
            if (md_wide.on) break;
            if (!md.held) break;                // else it stopped early: go on with what changed
            at = end - md.held - C->cycles; md.held = 0; C->cycles = 0; md.slice_end = at;
        } while (!(vdp.reg[0] & 0x10) && at < end);
    }
}

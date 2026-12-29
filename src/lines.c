// The shown lines of a picture, for games that take an interrupt on many of them (md_lines in md.c says the same in few
// words). All that lies between two pieces of translated code is here in one place, for the instruction cache.
#include "md.h"
#include "jit.h"
#define C (&cpu68k)
#define IRQ() (vdp.vint && vdp.reg[1] & 0x20 ? 6 : vdp.hint && vdp.reg[0] & 0x10 ? 4 : 0)
void md_lines(int h, u32 vb) {
    for (;;) {
        int next = vdp.hc_line + vdp.hc; u32 at = md.slice_end - md.held - C->cycles, t = 0, end = vb;
        while (next <= h && at >= (t = TO_68K(next * MCLK_LINE - (MCLK_LINE - X_COUNT)))) { vdp.hint = 1; vdp.hc = vdp.reg[10]; vdp.hc_line = next + 1; next = vdp.hc_line + vdp.hc; }
        if (at >= vb) return;
        if (vdp.reg[0] & 0x10 && next <= h && t < end) end = t;
        do {
            if (md.irq_late) { at = md_late(at, end); continue; }
            int l = IRQ(); u32 pc = C->pc; C->irq = l; C->cycles = end - at; md.held = 0; md.slice_end = end;
            if (jit_want_flush | jit_one_step | C->stopped) goto slow;
            if (l > C->imask) {
                u32 a = C->r[15] - 6; if (!C->super || a << 8 < 0xe0000000u || a & 1 || (a & 0xffff) > 0xfffa) goto slow;
                u16 *p = (u16 *)(jit_ram + (a & 0xffff)); p[0] = m68k_sr(); p[1] = pc >> 16; p[2] = pc;
                C->r[15] = a; C->trace = 0; C->imask = l; if (l == 6) vdp.vint = 0; else vdp.hint = 0;
#ifdef DEBUG            // src/debug.c
                { extern u32 debug_ints; if (l != 6) debug_ints++; }
#endif
                C->irq = IRQ(); C->cycles -= 56; C->pc = pc = ((const u32 *)jit_rom)[24 + l];
            }
            struct jit_ent *e = &jit_table[pc >> 1 & 0x3fff];
            if (e->pc != pc) goto slow;
            jit_enter(e->code);
            if (C->cycles > 0) { at = end - md.held - C->cycles; continue; }     // (rte with the next interrupt waiting already)
            if (0) slow: jit_go();
            if (!md.held) break;                // else it stopped early: go on with what changed
            at = end - md.held - C->cycles; md.held = 0; C->cycles = 0; md.slice_end = at;
        } while (!(vdp.reg[0] & 0x10) && at < end);
    }
}

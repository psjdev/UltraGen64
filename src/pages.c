// Cartridges that leave too little memory for translated code stay where they are: 4 KB pieces are fetched
// when something reads them, into a pool that is smaller than the cartridge.
//
// The TLB traps on a piece that isn't mapped. One that is in the pool goes from rom_pte into the TLB in a few
// instructions (jit_vec_page in jit_entry.S), any other comes here. The C code sees the whole cartridge at ROM_VA, in
// its own order, the same way.
#include <libdragon.h>
#include <string.h>
#include "jit.h"
#include "md.h"

#define PIECES (ROM_MOST >> 12)
u32 rom_pte[1024 + PIECES] __attribute__((aligned(16)));    // EntryLo of each piece: at the 68000's addresses, at ROM_VA
#define at_c (rom_pte + 1024)
static u16 where[PIECES], *owner; static u8 *pinned, seen[PIECES];      // piece -> place in the pool, and back, plus one
static u8 *pool; static int nplaces, hand[2]; static u32 cart; static s8 shows[8];         // which 512 KB of the cartridge are there
u32 jit_page_loads; static u32 veil_from = 1, veil_to;
#define PI(r) (((volatile u32 *)0xA4600000)[r])

static void tlb_forget(void) {
    u32 hi = C0_ENTRYHI(); C0_WRITE_PAGEMASK(0);
    for (int i = 2; i < 32; i++) {
        C0_WRITE_INDEX(i); C0_WRITE_ENTRYHI(0x80000000 + i * 0x2000); C0_WRITE_ENTRYLO0(1); C0_WRITE_ENTRYLO1(1);
        asm volatile("nop; nop; nop; tlbwi; nop; nop; nop");
    }
    C0_WRITE_ENTRYHI(hi);
}
// A place whose piece hasn't been read since the last time around. The data cache is chosen by bits 4 to 12 of the
// address, so an odd piece has to lie at an odd place, or its bytes could be in the cache twice.
static int place(int odd) {
    int softened = 0, f;
    for (;;) {
        f = hand[odd]; hand[odd] = f + 2 < nplaces ? f + 2 : odd;
        if (pinned[f]) continue;
        if (!owner[f]) break;
        u32 p = owner[f] - 1; if (!seen[p]) { where[p] = 0; break; }
        seen[p] = 0; at_c[p] = 1; for (int w = 0; w < 8; w++) if (shows[w] == (int)(p >> 7)) rom_pte[w << 7 | (p & 127)] = 1;
        softened = 1;
    }
    if (softened) tlb_forget();
    return f;
}
static u32 bring(u32 p) {       // interrupts are off
    if (!where[p]) {
        int f = place(p & 1); u8 *at = pool + f * 4096; jit_page_loads++;
        while (PI(4) & 3) {}
        for (int i = 0; i < 4096; i += 16) asm volatile("cache 0x11, 0(%0)" : : "r"(at + i));
        PI(0) = PhysicalAddr(at); PI(1) = cart + p * 4096; PI(3) = 4095;
        while (PI(4) & 3) {}
        owner[f] = p + 1; where[p] = f + 1;
    }
    seen[p] = 1; return PhysicalAddr(pool + (where[p] - 1) * 4096) >> 6 | 3 << 3 | 2 | 1;
}
// from jit_page_fault, inside the exception; 0: no cartridge there
int jit_page_in(u32 va) {
    u32 e = (va & 0xffffff) >> 12, p;
    if (va - ROM_VA < ROM_MOST) p = (va - ROM_VA) >> 12, e = 1024 + p; else if (shows[e >> 7] < 0 || (e >= veil_from && e <= veil_to)) return 0; else p = shows[e >> 7] << 7 | (e & 127);
    rom_pte[e] = bring(p); e &= ~1;
    asm volatile("nop; nop; nop; tlbp; nop; nop");
    if (!(C0_INDEX() >> 31)) { C0_WRITE_PAGEMASK(0); C0_WRITE_ENTRYLO0(rom_pte[e]); C0_WRITE_ENTRYLO1(rom_pte[e + 1]); asm volatile("nop; nop; nop; tlbwi; nop; nop; nop"); }
    return 1;
}
// Where a byte of the cartridge can be changed, up to the end of its 4 KB. The piece stays in memory from now on.
u8 *md_rom_at(const u8 *a) {
    if (!pool) return (u8 *)a;
    u32 o = (u32)a - ROM_VA, p = o >> 12; disable_interrupts(); if (!where[p]) bring(p); enable_interrupts();
    int f = where[p] - 1; pinned[f] = 1; return pool + f * 4096 + (o & 4095);
}
void jit_page_window(int w, const void *at) {
    disable_interrupts(); shows[w] = at ? ((u32)at - ROM_VA) >> 19 : -1;
    for (int e = w << 7; e < (w + 1) << 7; e++) rom_pte[e] = 1;
    tlb_forget(); enable_interrupts();
}
// battery memory lies in front of these for a while: see jit_hide()
void jit_page_hide(u32 from, u32 to, int on) {
    disable_interrupts(); u32 hi = C0_ENTRYHI(); veil_from = on ? from >> 12 : 1; veil_to = on ? to >> 12 : 0; C0_WRITE_PAGEMASK(0);
    if (on) for (u32 e = from >> 12 & ~1; e <= to >> 12; e += 2) {
        rom_pte[e] = rom_pte[e + 1] = 1; C0_WRITE_ENTRYHI(e << 12); asm volatile("nop; nop; nop; tlbp; nop; nop");
        if (!(C0_INDEX() >> 31)) { C0_WRITE_ENTRYLO0(1); C0_WRITE_ENTRYLO1(1); asm volatile("nop; nop; nop; tlbwi; nop; nop; nop"); }
    }
    C0_WRITE_ENTRYHI(hi); enable_interrupts();
}
int jit_paged(void) { return pool != 0; }
// before jit_init and jit_map; at: aligned to 8 KB. Gives the address for them and everybody else.
const u8 *jit_pages(void *at, u32 bytes, u32 cart_addr) {
    pool = at; nplaces = bytes >> 12; cart = cart_addr & 0x1fffffff; owner = calloc(nplaces, 2); pinned = calloc(nplaces, 1); hand[0] = 0; hand[1] = 1;
    for (int e = 0; e < 1024 + PIECES; e++) rom_pte[e] = 1; memset(shows, -1, sizeof shows);
    data_cache_hit_writeback_invalidate(at, bytes); return (const u8 *)ROM_VA;
}

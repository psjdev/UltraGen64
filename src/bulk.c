// Loops that fill or copy into the video memory through the data port, a word or two at a time: games clear it and
// load graphics this way, thousands of times a picture. jit.c finds them (bulk_find) and asks here at the end of each
// turn how many more can be done at once. The last turns are always left to the translated code, which sets the flags.
#include "vdp_queue.h"
#include "jit.h"
#define R(n) vdp.reg[n]
extern u64 vram_dirty; extern u8 copying;
enum { VRAM_WORD = 1 };
#define KIND(x) ((x) >> 8 & 3)
// how many steps from a (inc at a time) stay clear of the size bytes at base
static u32 clear_of(u32 a, u32 inc, u32 most, u32 base, u32 size) {
    if (a >= base + size) return most;
    if (a + 1 >= base) return 0;
    u32 n = (base - a - 1 + inc - 1) / inc; return n < most ? n : most;
}
// d: see bulk_find. Everything the 68000 has is in cpu68k.
void jit_bulk_c(const u32 *d) {
    u32 *r = cpu68k.r, turn = d[0] >> 16, inc = R(15), at = vdp.addr; int count = d[1] & 7, n = d[1] >> 8 & 0xff, words = d[1] >> 16, from = d[1] >> 3 & 31;
    if ((vdp.code & 15) != VRAM_WORD || vdp.fill || copying || (in_display && R(1) & 0x40) || at & 1 || inc & 1 || !inc) return;
    s32 left = cpu68k.cycles - (s32)(d[0] & 0xffff); if (left < (s32)turn * 4) return;
    u32 m = left / turn, have = r[count] & 0xffff; if (m > have) m = have;
    d += 2;
    for (int k = 0; k < n; k++) if (((r[8 + (d[k * 2] & 7)] + ((s32)d[k * 2] >> 16)) & 0xffffff) != 0xc00000 && !(d[k * 2] & 0x40)) return;
    const u16 *s = 0; u32 step = 0;
    if (from) {
        u32 a = r[from] & 0xffffff, room; step = 0; for (int k = 0; k < n; k++) if (KIND(d[k * 2]) == 1) step += d[k * 2] & 0x80 ? 4 : 2;
        if (a & 1) return;
        if (a >= 0xe00000) s = (const u16 *)(jit_ram + (a & 0xffff)), room = 0x10000 - (a & 0xffff);
        else { if (a >= 0x400000 || !(s = (const u16 *)jit_window_at(a))) return; room = 0x80000 - (a & 0x7ffff); }
        if (m > room / step) m = room / step;
    }
    u32 most = m * words, w = most, over = (0x10000 - at + inc - 1) / inc; if (w > over) w = over;
    w = clear_of(at, inc, w, sat_base, 640); if (in_display) w = clear_of(at, inc, w, hs_base, 1024);
    if (w < most) m = w / words;
    if (m < 3) return;
    w = m * words;
    for (u32 k = at >> 10, e = (at + inc * (w - 1)) >> 10; k <= e; k++) vram_dirty |= 1ull << (63 - k);
    u8 *o = vram + at;
    if (n == 1 && from) for (u32 k = w; k--; o += inc) *(u16 *)o = *s++;
    else if (n == 1 && words == 1) {
        u32 v = (KIND(d[0]) ? d[1] : r[d[0] >> 3 & 7]) & 0xffff, k = w;
        if (inc == 2) { if ((u32)o & 2) *(u16 *)o = v, o += 2, k--; v |= v << 16; for (; k >= 2; k -= 2, o += 4) *(u32 *)o = v; }
        for (; k--; o += inc) *(u16 *)o = v;
    } else for (u32 t = m; t--; ) for (int k = 0; k < n; k++) {
        u32 x = d[k * 2], v;
        if (KIND(x) == 1) { v = *s++; if (x & 0x80) v = v << 16 | *s++; } else v = KIND(x) ? d[k * 2 + 1] : r[x >> 3 & 7];
        if (x & 0x80) *(u16 *)o = v >> 16, o += inc;
        *(u16 *)o = v; o += inc;
    }
    vdp.addr = at + inc * w; vdp.pending = 0; r[count] -= m; if (from) r[from] += m * step; cpu68k.cycles -= m * turn;
}

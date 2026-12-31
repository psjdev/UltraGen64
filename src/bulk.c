// Loops that fill or copy into the video memory through the data port, a word or two at a time: games clear it and
// load graphics this way, thousands of times a picture. jit.c finds them (bulk_find) and asks here at the end of each
// turn how many more can be done at once. The last turns are always left to the translated code, which sets the flags.
#include "vdp_queue.h"
#include "jit.h"
#define R(n) vdp.reg[n]
extern u8 copying;
enum { VRAM_WORD = 1, CRAM_WORD = 3, VSRAM_WORD = 5 };
#define KIND(x) ((x) >> 8 & 3)
// how many steps from a (inc at a time) stay clear of the size bytes at base
static u32 clear_of(u32 a, u32 inc, u32 most, u32 base, u32 size) {
    if (a >= base + size) return most;
    if (a + 1 >= base) return 0;
    u32 n = (base - a - 1 + inc - 1) / inc; return n < most ? n : most;
}
// The same while the picture is drawn: each word waits for its place (queue_put() in vdp_queue.h), and what the picture is made
// from on the way down, the sprite table and the scroll table, may only be written with what is there already. For loops of one
// instruction. A turn is only begun if it is over before the clocks are, however long it waits. Returns how many were done.
// pal: into the colours, with what is there already, so that only the time passes
static __attribute__((noinline)) u32 shown(const u32 *d, const u16 *s, u32 m, u32 inc, int pal) {
    if (!pal) {     // not into a KB that nothing has been written to in this picture: its first word is for mid.c
        u32 at = vdp.addr, k = at >> 10; while (k < 64 && (long long)(vram_dirty << k) < 0) k++;
        if (k < 64) { u32 room = k << 10 <= at ? 0 : ((k << 10) - at + inc - 1) / inc / (d[1] >> 16); if (m > room) m = room; if (!m) return 0; }
    }
    u32 a = vdp.addr, turn = d[0] >> 16, words = d[1] >> 16, step = words, sat = sat_base, hs = hs_base, left = m, base = md.slice_end - md.held, clk = md.clk; u16 same[2];
    // Loops that ask whether the queue is full never wait there but with the next word (branch_exit() in jit.c), so that is only time.
    u32 lead = d[1] & 0x8000 ? d[5] : 0;        // from the start of a turn to its word
    s32 most = base - (d[0] & 0xffff) - turn * 2 - words - 1, now = base - cpu68k.cycles; if (most <= now) return 0;
    u32 end = (u32)most * clk >> 10, last_line = queue_end - MCLK_LINE; if (end > last_line) end = last_line;
    if (!s) { u32 v = KIND(d[2]) ? d[3] : cpu68k.r[d[2] >> 3 & 7]; if (words == 1) same[0] = v; else same[0] = v >> 16, same[1] = v; s = same; step = 0; }
    int at = queue_at, k = queue_slot, wide = R(12) & 1, slots_a_line = wide ? 18 : 16; const u16 *row = slots[wide]; if (wide != queue_wide) k = -1;
    u32 q0 = queue[at], q1 = queue[(at + 1) & 3], q2 = queue[(at + 2) & 3], q3 = queue[(at + 3) & 3], line = queue_line; u64 per = md.per_clk; u8 *to = vram + a, *sats = vram + sat, *hss = vram + hs;
    now += lead;
    for (; left; left--) {
        u32 t = (u32)now * clk >> 10; if (t >= end || (words == 1 ? q0 : q1) >= end || q3 >= last_line) break;      // (it waits for the oldest words only)
        for (u32 w = 0; w < words; w++) {       // (nothing has happened yet when this finds something new)
            if (pal) break;
            u16 *b = (u16 *)(to + w * inc); u32 v = s[w], o = (u8 *)b - sats;
            if (o < 640) { if (*b != v || (!(o & 4) && ((u16 *)&vdp.satcache[o >> 3])[o >> 1 & 1] != v)) goto out; }
            else if (*b != v && (u32)((u8 *)b - hss) < 1024) goto out;
        }
        for (u32 w = 0; ; ) {
            if (q0 > t) { now += (u32)(((u64)((q0 - t) << 10) * per) >> 44) + 1; t = (u32)now * clk >> 10; }
            u32 last = q3 < t ? t : q3, x = last - line;
            k++; while (x >= MCLK_LINE) { line += MCLK_LINE; x -= MCLK_LINE; k -= slots_a_line; }
            if (k < 0) k = 0;
            while (x >= row[k]) k++;
            if (!pal) k++;      // (a word of the video memory takes two places, a colour one)
            q0 = q1; q1 = q2; q2 = q3; q3 = line + row[k];
            u32 v = s[w]; if (!pal) *(u16 *)to = v;
            to += inc; if (++w == words) break;
        }
        now += turn; s += step;
    }
out:
    if (left == m) return 0;
    queue[0] = q0; queue[1] = q1; queue[2] = q2; queue[3] = q3; queue_at = 0; queue_slot = k; queue_line = line; queue_wide = wide; cpu68k.cycles = base - now + (s32)lead; vdp.addr = to - vram;
    return m - left;
}
// The same for the colours: Crusader of Centy clears them 1024 times over at a change of scene, 16 pictures long. And for words
// that go nowhere, because the address was set for reading (World Heroes).
static __attribute__((noinline)) void to_colors(const u32 *d, const u16 *s, u32 m, u32 inc) {
    u32 *r = cpu68k.r, at = vdp.addr, words = d[1] >> 16, count = d[1] & 7, from = d[1] >> 3 & 31, over = (0x10000 - at + inc - 1) / inc / words; if (m > over) m = over;
    if ((d[1] >> 8 & 0x7f) != 1) return;
    int none = (vdp.code & 15) != CRAM_WORD; u32 w = m * words, few = none ? 0 : w < 64 ? w : 64, v = from ? 0 : KIND(d[2]) ? d[3] : r[d[2] >> 3 & 7]; if (words == 1) v = (v & 0xffff) * 0x10001;
    if (!in_display) {
        if (none) ; else if (from) for (u32 k = 0, a = at; k < w; k++, a += inc) vdp.cram[a >> 1 & 63] = s[k] & 0xeee;
        else for (u32 k = 0, a = at; k < few; k++, a += inc) vdp.cram[a >> 1 & 63] = v >> (k & 1 ? 0 : 16) & 0xeee;
    } else {
        if (from) return;
        for (u32 k = 0, a = at; k < few; k++, a += inc) if (vdp.cram[a >> 1 & 63] != (v >> (k & 1 ? 0 : 16) & 0xeee)) return;
        if (R(1) & 0x40) { if ((m = shown(d, 0, m, inc, 1))) vdp.pending = 0, r[count] -= m; return; }
    }
    vdp.addr = at + inc * w; vdp.pending = 0; r[count] -= m; if (from) r[from] += w * 2; cpu68k.cycles -= m * (d[0] >> 16);
}
// d: see bulk_find. Everything the 68000 has is in cpu68k.
static inline __attribute__((always_inline)) void bulk_c(const u32 *d) {
    u32 *r = cpu68k.r, turn = d[0] >> 16, inc = R(15), at = vdp.addr; int count = d[1] & 7, n = d[1] >> 8 & 0x7f, words = d[1] >> 16, from = d[1] >> 3 & 31;
    int to = vdp.code & 15; if ((to == VRAM_WORD && copying) || to == VSRAM_WORD || vdp.fill || at & 1 || inc & 1 || !inc) return;
    s32 left = cpu68k.cycles - (s32)(d[0] & 0xffff); if (left < (s32)turn * 4) return;
    u32 m = left / turn, have = r[count] & 0xffff; if (m > have) m = have;
    d += 2;
    for (int k = 0; k < n; k++) if (((r[8 + (d[k * 2] & 7)] + ((s32)d[k * 2] >> 16)) & 0xffffff) != 0xc00000 && !(d[k * 2] & 0x40)) return;
    if (d[-1] & 0x8000 && ((r[8 + (d[n * 2] & 7)] + ((s32)d[n * 2] >> 16)) & 0xfffffd) != 0xc00004 && !(d[n * 2] & 0x40)) return;
    const u16 *s = 0; u32 step = 0;
    if (from) {
        u32 a = r[from] & 0xffffff, room; step = 0; for (int k = 0; k < n; k++) if (KIND(d[k * 2]) == 1) step += d[k * 2] & 0x80 ? 4 : 2;
        if (a & 1) return;
        if (a >= 0xe00000) s = (const u16 *)(jit_ram + (a & 0xffff)), room = 0x10000 - (a & 0xffff);
        else { if (a >= 0x400000 || !(s = (const u16 *)jit_window_at(a))) return; room = 0x80000 - (a & 0x7ffff); }
        if (m > room / step) m = room / step;
    }
    if (to != VRAM_WORD) { to_colors(d - 2, s, m, inc); return; }
    if (in_display && R(1) & 0x40) {
        u32 over = (0x10000 - at + inc - 1) / inc / words; if (m > over) m = over; if (n != 1) return;
        m = shown(d - 2, s, m, inc, 0); if (m) vdp.pending = 0, r[count] -= m; if (from) r[from] += m * step; return;
    }
    u32 most = m * words, w = most, over = (0x10000 - at + inc - 1) / inc; if (w > over) w = over;
    w = clear_of(at, inc, w, sat_base, 640); if (in_display) w = clear_of(at, inc, w, hs_base, 1024);
    if (w < most) m = w / words;
    if (m < 3) return;
    w = m * words;
    for (u32 k = at >> 10, e = (at + inc * (w - 1)) >> 10; k <= e; k++) DIRTY(k << 10);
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
// Line interrupts that the 68000 doesn't take now only leave a mark: such a loop goes on over them. (The Ooze clears the
// video memory with one on each line, and stopped at every one.)
#define LINE_AT(l) TO_68K((l) * MCLK_LINE - (MCLK_LINE - X_COUNT))
void jit_bulk_c(const u32 *d) {
    u32 h = jit_x[11], vb = jit_x[12], was = md.slice_end; int over = R(0) & 0x10 && h && was < vb && cpu68k.imask >= 4 && !md.held && !md.irq_late;
    if (over) cpu68k.cycles += vb - was, md.slice_end = vb;
    s32 c = cpu68k.cycles; bulk_c(d); if (!over) return;
    if (cpu68k.cycles == c) { cpu68k.cycles -= vb - was; md.slice_end = was; return; }
    u32 now = vb - cpu68k.cycles, next = vdp.hc_line + vdp.hc;
    while (next <= h && now >= LINE_AT(next)) vdp.hint = 1, vdp.hc = R(10), vdp.hc_line = next + 1, next += 1 + R(10);
    cpu68k.irq = vdp_irq(); u32 end = next <= h && LINE_AT(next) < vb ? LINE_AT(next) : vb; cpu68k.cycles -= vb - end; md.slice_end = end;
}

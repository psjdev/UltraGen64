// Video memory that a game writes while the picture is shown. A picture is drawn at its end, all at once (draw.c), with what
// is in the memory then: a change of its graphics would show from the top on. So the first write to each KB is noted with its
// line, and what was there is kept. Where that shows, the picture is drawn in two parts, the upper one with the old contents.
#include <string.h>
#include "md.h"
#ifdef N64
#include <libdragon.h>
#endif
#define BIT(k) (1ull << (63 - (k)))
u64 vram_dirty;                         // KBs changed since the picture began, bit 63 first. The first write to one goes through vram_first().
                                        // (Not in .data: that lies where the stack of the translated code does in the cache.)
static u64 before, mid;                 // KBs changed between the last picture and this one; those changed while this one is shown
static u8 line_of[64]; static s8 slot[64];
extern int in_display;
#define KEPT 8
static u8 kept[KEPT][1024] __attribute__((aligned(16))); static int nkept;     // KBs that were changed before the picture too: no copy has them
u32 mid_t, mid_from;                    // a DMA's start, and the address it began with: its words are all written at once

void mid_begin(void) { before |= vram_dirty; vram_dirty = mid = 0; nkept = 0; }
void mid_drawn(void) { before = vram_dirty = mid = 0; nkept = 0; }
u64 mid_all(void) { return before | vram_dirty; }
__attribute__((noinline)) void vram_first(u32 a) {
    u32 k = a >> 10 & 63; vram_dirty |= BIT(k); if (!in_display) return;
    u32 t = now_mclk(); if (mid_t) { u32 at = k << 10; t = mid_t + (at > mid_from ? (at - mid_from) * MCLK_LINE / (vdp.reg[12] & 1 ? 18 : 16) : 0); }
    u32 l = (t + MCLK_LINE - 2806) / MCLK_LINE + 1; if (l >= (u32)frame->height) return;        // (as S_HS in vdp.c: a line's graphics are read from the end of the one before)
    slot[k] = -1; if (before & BIT(k)) { if (nkept == KEPT) return; memcpy(kept[nkept], vram + k * 1024, 1024); slot[k] = nkept++; }
    mid |= BIT(k); line_of[k] = l;
}
// those that change after line l; *next: the first line that has fewer
static u8 list[64]; static int nlist;
static u64 after(int l, int *next) {
    u64 s = 0; int n = MAXH; for (int i = 0; i < nlist; i++) { int k = list[i], at = line_of[k]; if (at > l) { s |= BIT(k); if (at < n) n = at; } }
    *next = n; return s;
}
static u64 graphics(u32 cell) { return BIT((cell & 0x7ff) >> 5); }
static u32 (*fresh)(u32 nt, int mask);
static u64 row(u32 nt, int c, int n, int mask) {        // the KBs that n cells need, by fours
    u64 s = BIT(nt >> 10); const u64 *w = (const u64 *)(vram + nt); u32 look = fresh ? fresh(nt, mask) : ~0u; if (!look) return s;
    for (n = (c + n + 3) >> 2, c >>= 2, mask >>= 2; c < n; c++) {
        if (!(look >> (c & 31) & 1)) continue;
        u64 v = w[c & mask]; if (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) v = __builtin_bswap64(v);
        for (int k = 4; k--; v >>= 16) s |= 1ull << (~(u32)v >> 5 & 63);
    }
    return s;
}
static int same(const u64 *a, const u64 *b) { for (const u64 *e = a + 128; a < e; a += 4, b += 4) if ((a[0] ^ b[0]) | (a[1] ^ b[1]) | (a[2] ^ b[2]) | (a[3] ^ b[3])) return 0; return 1; }
// What a changed KB held before. copy: the video memory as it was when the last picture was drawn.
const u8 *mid_old(int k, const u8 *copy) {
    if (slot[k] >= 0) return kept[slot[k]];
#ifdef N64
    data_cache_hit_invalidate((void *)(copy + k * 1024), 1024);     // (the RSP writes it)
#endif
    return copy + k * 1024;
}
int mid_kept(int k) { return slot[k] >= 0; }
// Which of the changed KBs show above the line of their change, with what else in them than now? *cut: the last of these lines.
// news: which fours of a row of cells, 32 bits, have anything new since the last picture; 0 if nobody knows.
u64 mid_show(const frame_t *f, const u8 *copy, int *cut, u32 (*news)(u32 nt, int mask)) {
    if (!mid || f->interlace) return 0;
    fresh = news;
    int next = 0, end = 0; u64 show = 0, wait = 0; nlist = 0; for (int k = 0; k < 64; k++) if (mid & BIT(k)) { list[nlist++] = k; if (line_of[k] > end) end = line_of[k]; }
    u32 last[3] = { ~0u, ~0u, ~0u };
    for (int l = 0; l < end; l++) {
        const line_t *t = &f->line[l]; if (l == next) wait = after(l, &next); if (!(wait & ~show)) continue;
        if (!(t->flags & LF_ON)) continue;
        if (t->flags & LF_COLS) { show |= wait; continue; }              // (each column has rows of its own: all that it could be, then)
        const planes_t *p = &f->set[t->set]; int W = t->flags & LF_H40 ? 40 : 32; u64 s = 0;
        for (int b = 0; b < 2; b++) {
            if (!b && !t->win0 && t->win1 >= W) continue;
            u32 vs = b ? t->vs_b : t->vs_a, x = (b ? t->hs_b : t->hs_a) >> 3 & p->wmask, nt = ((b ? p->nt_b : p->nt_a) + ((vs >> 3 & p->hmask) << (p->wsh + 1))) & 0xffff, now = nt << 8 | x >> 2;
            if (last[b] == now) continue;
            if (last[b] >> 8 == nt && (((x >> 2) - last[b] + 1) & p->wmask >> 2) <= 2) s |= row(nt, x, 1, p->wmask) | row(nt, x + W, 1, p->wmask);        // the same row a little further on
            else s |= row(nt, x, W + 1, p->wmask);
            last[b] = now;
        }
        if (t->win1 > t->win0) {
            int sh = W == 40 ? 7 : 6; u32 nt = (p->nt_w + ((l >> 3) << sh)) & 0xffff;
            if (last[2] != nt) last[2] = nt, s |= row(nt, t->win0, t->win1 - t->win0, (1 << (sh - 1)) - 1);
        }
        show |= s & wait;
    }
    for (int i = 0; i < f->nspr && show != mid; i++) {
        const spr_t *s = &f->spr[i]; int y = s->y > f->group[s->group].from ? s->y : f->group[s->group].from; if (y < 0) y = 0;
        if (y >= end || y >= f->group[s->group].to || y >= s->y + s->h * 8 || s->x <= -32 || s->x >= 320) continue;
        u32 c = s->attr & 0x7ff; u64 u = graphics(c) | graphics(c + s->w * s->h - 1); if (u & mid & ~show) show |= u & after(y, &next);
    }
    *cut = 0;
    for (int i = 0; i < nlist; i++) { int k = list[i]; if (!(show & BIT(k))) continue; if (same((const u64 *)mid_old(k, copy), (const u64 *)(vram + k * 1024))) show &= ~BIT(k); else if (line_of[k] > *cut) *cut = line_of[k]; }
    return show;
}

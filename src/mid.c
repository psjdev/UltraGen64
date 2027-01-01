// Video memory that a game writes while the picture is shown. A picture is drawn at its end, all at once (draw.c), with what
// is in the memory then: a change of its graphics would show from the top on. So the first write to each KB is noted with its
// line, and what was there is kept. Where that shows, the picture is drawn in two parts, the upper one with the old contents.
#include <string.h>
#include "md.h"
#ifdef N64
#include <rdk.h>
#endif
#define VR16(a) ((u32)vram[a] << 8 | vram[(a) + 1])
#define BIT(k) (1ull << (63 - (k)))
u64 vram_dirty;                         // KBs changed since the picture began, bit 63 first. The first write to one goes through vram_first().
                                        // (Not in .data: that lies where the stack of the translated code does in the cache.)
static u64 before, mid;                 // KBs changed between the last picture and this one; those changed while this one is shown
static u8 line_of[64]; static s8 slot[64];
extern u8 in_display;
#define KEPT 24
static u8 kept[KEPT][1024] __attribute__((aligned(16))); static int nkept;     // KBs that were changed before the picture too: no copy has them
u32 mid_t, mid_from;                    // a DMA's start, and the address it began with: its words are all written at once

// The video chip's own copies and fills go at their pace, 1 KB in some 60 lines: these tell which 32 bytes (a cell's graphics,
// or 16 places of a map) change on which line.
// (What follows runs a few times a picture at most and stays out of the way of the busy code: ASKS.)
#define ASKS __attribute__((noinline, section(".text.asks")))
#define RUNS 24
static struct { u32 from, len, t, rate; } runs[RUNS + 1];        // runs[RUNS].len: how many
#define nruns runs[RUNS].len
static struct { u32 at, t, rate; } was;    // the last KB that the 68000 began to write: when it goes on into the next one, the pace is known
u32 mid_early[64];                      // which of a KB's cells the upper part of the picture shows new already, the first in bit 0

void mid_begin(void) { before |= vram_dirty; vram_dirty = mid = 0; nkept = 0; }
void mid_drawn(void) { before = vram_dirty = mid = 0; nkept = 0; }
// len bytes from `from` on, from master clock t on, `rate` of them a line
ASKS void mid_run(u32 t, u32 from, u32 len, u32 rate) { if (!mid) nruns = 0, was.at = 1 << 20; if (nruns < RUNS) runs[nruns].from = from, runs[nruns].len = len, runs[nruns].t = t, runs[nruns++].rate = rate; }
u64 mid_all(void) { return before | vram_dirty; }
int mid_any(void) { return mid != 0; }
void mid_keep(void *to, const void *from) { u64 *d = to; const u64 *s = from; for (u64 *e = d + 128; d < e; d += 2, s += 2) { CLAIM(d); d[0] = s[0]; d[1] = s[1]; } }
ASKS static void shown(u32 a) {
    if (!mid && !mid_t) nruns = 0, was.at = 1 << 20;            // the first of this picture
    u32 k = a >> 10 & 63;
    u32 t = now_mclk(); if (mid_t) { u32 at = k << 10; t = mid_t + (at > mid_from ? (at - mid_from) * MCLK_LINE / (vdp.reg[1] & 0x40 ? vdp.reg[12] & 1 ? 18 : 16 : vdp.reg[12] & 1 ? 204 : 166) : 0); }
    u32 l = (t + MCLK_LINE - 2806) / MCLK_LINE + 1; if (l >= (u32)frame->height) { if (!mid_t) return; l = frame->height; }      // (as S_HS in vdp.c: a line's graphics are read from the end of the one before.
        // A long copy goes on after the picture, which shows nothing of that)
    if (!mid_t) {
        u32 n = (a & 0xffff) - was.at; if (!(a & 0x3e0) && n - 1 < 1024 && t > was.t) { was.rate = n * MCLK_LINE / (t - was.t); if (was.rate - 4 < 200) mid_run(was.t, was.at, n, was.rate); else was.rate = 0; } else was.rate = 0;
        was.at = a & 0xffff; was.t = t;
    }
    slot[k] = -1; if (before & BIT(k)) { if (nkept == KEPT) return; mid_keep(kept[nkept], vram + k * 1024); slot[k] = nkept++; }
    mid |= BIT(k); line_of[k] = l;
}
__attribute__((noinline)) void vram_first(u32 a) { vram_dirty |= BIT(a >> 10 & 63); if (in_display) shown(a); }
// What a changed KB held before. copy: the video memory as it was when the last picture was drawn.
const u8 *mid_old(int k, const u8 *copy) {
    if (slot[k] >= 0) return kept[slot[k]];
#ifdef N64
    data_cache_hit_invalidate((void *)(copy + k * 1024), 1024);     // (the RSP writes it)
#endif
    return copy + k * 1024;
}
int mid_kept(int k) { return slot[k] >= 0; }
// Each changed cell: at = the line of its change (sure: a run covers it; if not, it changed at this line or later); then where it
// is seen: how many lines before and after that, the last one before and the first one after.
static struct { u8 at, last, first, above, below, sure; } cells[2048];
static u8 list[64], done[64]; static int nlist;     // the changed KBs; done: when the last of a KB changes
ASKS static void kb_lines(int H) {
    nlist = 0; for (int k = 0; k < 64; k++) if (mid & BIT(k)) list[nlist++] = k, done[k] = line_of[k];
    for (int i = 0; i < nruns; i++) for (u32 at = runs[i].from, e = at + runs[i].len; at < e; at = (at | 1023) + 1) {
        u32 k = at >> 10 & 63, z = (at | 1023) + 1; if (z > e) z = e; u32 l = done[k] >= H ? H : (runs[i].t + (z - runs[i].from) * MCLK_LINE / runs[i].rate + MCLK_LINE - 2806) / MCLK_LINE + 1; if (l > (u32)H) l = H; if (l > done[k]) done[k] = l;
    }
}
ASKS static void cell_lines(int H, u64 which) {
    for (int k = 0; k < 64; k++) if (which & BIT(k)) { typeof(cells[0]) *p = &cells[k * 32]; int at = line_of[k]; for (int c = 0; c < 32; c++, p++) p->at = at, p->last = 0, p->first = H, p->above = p->below = p->sure = 0; }
    for (int i = 0; i < nruns; i++) {
        u32 c = (runs[i].from + 15) >> 5, o = c * 32 + 16 - runs[i].from, x = (runs[i].t + MCLK_LINE - 2806 + o * MCLK_LINE / runs[i].rate) << 8, step = (32 * MCLK_LINE << 8) / runs[i].rate, l = (x >> 8) / MCLK_LINE + 1, next = l * (MCLK_LINE << 8);
        for (; o < runs[i].len; ) {
            c &= 2047; if (!(which & BIT(c >> 5))) { u32 n = 32 - (c & 31); o += n * 32, c += n, x += n * step; continue; }
            while (x >= next && l < (u32)H) l++, next += MCLK_LINE << 8;
            if (l >= (u32)H) x = l = H, step = 0, next = ~0u;
            if (!cells[c].sure || l < cells[c].at) cells[c].at = l, cells[c].sure = 1;
            o += 32, c++, x += step;
        }
    }
}
static const u8 *olds[65];         // the same, looked up once a picture; the last one is `copy`
static const u8 *old_of(int k) { return olds[k] ? olds[k] : (olds[k] = mid_old(k, olds[64])); }
// those that change after line l; *next: the first line that has fewer
ASKS static u64 after(int l, int *next) {
    u64 s = 0; int n = MAXH; for (int i = 0; i < nlist; i++) { int k = list[i], at = done[k]; if (at > l) { s |= BIT(k); if (at < n) n = at; } }
    *next = n; return s;
}
static u64 graphics(u32 cell) { return BIT((cell & 0x7ff) >> 5); }
static u32 (*fresh)(u32 nt, int c, int n, int mask);
ASKS static u64 row(u32 nt, int c, int n, int mask) {        // the KBs that n cells need, by fours
    u64 s = BIT(nt >> 10); const u64 *w = (const u64 *)(vram + nt), *o = mid & s ? (const u64 *)(old_of(nt >> 10) + (nt & 1023)) : 0; u32 look_at = fresh ? fresh(nt, c, n, mask) : ~0u; if (!look_at) return s;        // o: a map that changed; what the old one names counts too
    for (n = (c + n + 3) >> 2, c >>= 2, mask >>= 2; c < n; c++) {
        if (!(look_at >> (c & 31) & 1)) continue;
        u64 v = w[c & mask]; if (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) v = __builtin_bswap64(v);
        for (int k = 4; k--; v >>= 16) s |= 1ull << (~(u32)v >> 5 & 63);
        if (o) { v = o[c & mask]; if (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) v = __builtin_bswap64(v); for (int k = 4; k--; v >>= 16) s |= 1ull << (~(u32)v >> 5 & 63); }
    }
    return s;
}
ASKS static int same(const u64 *a, const u64 *b) { for (const u64 *e = a + 128; a < e; a += 4, b += 4) if ((a[0] ^ b[0]) | (a[1] ^ b[1]) | (a[2] ^ b[2]) | (a[3] ^ b[3])) return 0; return 1; }
// Each pair of cells has a height of its own (render_ref.c). Until a line that scrolls as a whole. Lines that scroll alike are taken
// together, for a column meets a new row of cells only every 8 lines, and so are columns side by side that are at the same row.
ASKS static u64 columns(const frame_t *f, int b, int l, u64 show) {
    int at[21], next = 0, H = f->height; u64 wait = 0; u32 (*was)(u32 nt, int c, int n, int mask) = fresh; fresh = 0; for (int c = 0; c < 21; c++) at[c] = -1;
    for (int e; l < H; l = e) {
        const line_t *t = &f->line[l]; if (l >= next) { wait = after(l, &next); if (!(wait & ~show)) break; }
        e = l + 1; if (!(t->flags & LF_ON)) continue;
        if (!(t->flags & LF_COLS)) break;
        const planes_t *p = &f->set[t->set]; const u16 *v = f->cols[t->cols]; u32 hs = b ? t->hs_b : t->hs_a, c0 = (hs + 15) >> 4, base = b ? p->nt_b : p->nt_a; int h40 = t->flags & LF_H40, n = h40 ? 21 : 17, first = hs & 15 ? 0 : 1;
        for (const line_t *u = t + 1; e < H && e < next; e++, u++) { u32 h = b ? u->hs_b : u->hs_a; if (u->cols != t->cols || u->set != t->set || (u->flags & (LF_ON | LF_COLS | LF_H40)) != (LF_ON | LF_COLS | h40) || (h + 15) >> 4 != c0 || (hs ^ h) & 15 && !(h & 15 && hs & 15)) break; }
        u8 y[21], z[21]; for (int c = first; c < n; c++) { u32 vs = c ? v[c * 2 - 2 + b] : h40 ? v[38] & v[39] : 0; y[c] = (vs + l) >> 3 & p->hmask; z[c] = ((vs + l) & 7) + e - l - 1 >> 3; }       // the first row and how many follow it
        u32 key = t->set << 16 | (c0 & 255) << 8;
        for (int c = first, d; c < n; c = d) {
            for (d = c + 1; d < n && y[d] == y[c] && z[d] == z[c] && at[d] == at[c]; d++) ;
            for (int k = 0; k <= z[c]; k++) {
                int r = (y[c] + k) & p->hmask, here = key | r; if (at[c] == here) continue;
                show |= wait & row((base + (r << (p->wsh + 1))) & 0xffff, ((c0 + c - 1) * 2) & p->wmask, (d - c) * 2, p->wmask); for (int i = c; i < d; i++) at[i] = here;
            }
        }
    }
    fresh = was; return show;
}
static inline void cell_seen(u32 c, int l, int to) {
    typeof(cells[0]) *p = &cells[c]; int t = p->at; if (l >= to) return;
    if (l < t) { int e = to < t ? to : t; if (e > p->last) p->last = e; int n = p->above + e - l; p->above = n > 255 ? 255 : n; l = e; }
    if (l < to) { if (l < p->first) p->first = l; int n = p->below + to - l; p->below = n > 255 ? 255 : n; }
}
static inline u64 names(const u8 *p) { u64 v = *(const u64 *)p; return __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? __builtin_bswap64(v) : v; }       // four names of a map
// Bit 0: does one of four names stand for a cell in these KBs?
static inline u64 kbs(u64 v, u64 all) { return all >> (~(u32)v >> 5 & 63) | all >> (~(u32)(v >> 16) >> 5 & 63) | all >> (~(u32)(v >> 32) >> 5 & 63) | all >> (~(u32)(v >> 48) >> 5 & 63); }
// The line at which most of them are right if the picture is cut there. *show: without the KBs that need no cut.
ASKS static int best_cut(const frame_t *f, const seen_t *seen, int n, u64 *show) {
    int H = f->height; const u64 all = *show; cell_lines(H, all);
    #define SHOWN(c) ((long long)(all << ((c) >> 5)) < 0)
    for (int i = 0; i < n; i++) {
        const seen_t *s = &seen[i]; int to = s->mask & SEEN_WIN ? s->line + 8 : i + 1 < n && s[1].line > s->line && !(s[1].mask & SEEN_WIN) ? s[1].line : H, mask = s->mask & 127;
        const u8 *o = *show & BIT(s->nt >> 10) ? old_of(s->nt >> 10) : 0; int was = -1, l = s->line, t = 0;       // o: up to its change the old map
        for (int c = 0, e; c < s->count; c = e) {              // by fours: most name nothing that changed
            int at = (s->first + c) & mask; u32 a = (s->nt + at * 2) & 0xffff; e = c + 4 - (at & 3); if (e > s->count) e = s->count;
            if (o) { if ((int)(a >> 5) != was) { was = a >> 5; cell_seen(was, l, to); t = cells[was].at; if (t > to) t = to; } }
            int from = l;
            if (l < t) { u64 v = names(o + (a & 1016)); if (kbs(v, all) & 1) { v <<= (at & 3) * 16; for (int k = c; k < e; k++, v <<= 16) { u32 g = (u32)(v >> 48) & 0x7ff; if (SHOWN(g)) cell_seen(g, l, t); } } from = t; }
            if (from >= to) continue;
            u64 v = names(vram + (a & ~7u)); if (kbs(v, all) & 1) { v <<= (at & 3) * 16; for (int k = c; k < e; k++, v <<= 16) { u32 g = (u32)(v >> 48) & 0x7ff; if (SHOWN(g)) cell_seen(g, from, to); } }
        }
    }
    for (int i = 0; i < f->nspr; i++) {
        const spr_t *s = &f->spr[i]; int from = f->group[s->group].from, to = f->group[s->group].to; if (s->x <= -32 || s->x >= 320) continue;
        for (int y = 0; y < s->h; y++) {
            int a = s->y + y * 8, b = a + 8; if (a < from) a = from; if (b > to) b = to; if (a < 0) a = 0; if (b > H) b = H; if (a >= b) continue;
            for (int x = 0; x < s->w; x++) { u32 g = ((s->attr & 0x7ff) + x * s->h + (s->attr & 0x1000 ? s->h - 1 - y : y)) & 0x7ff; if (SHOWN(g)) cell_seen(g, a, b); }
        }
    }
    static s16 gain[MAXH + 2]; memset(gain, 0, sizeof gain);
    #define EACH for (int k = 0; k < 64; k++) if (all & BIT(k)) for (int c = k * 32; c < k * 32 + 32; c++)
    EACH if (cells[c].above || (!cells[c].sure && cells[c].below)) {
        int v = cells[c].above + cells[c].below, from = cells[c].last, to = cells[c].below ? cells[c].first : H; if (!cells[c].sure) from = cells[c].at, to = H;
        gain[from] += v; gain[to + 1] -= v;
    }
    int cut = 0, most = 0; for (int l = 1, v = gain[0]; l <= H; l++) { v += gain[l]; if (v > most) most = v, cut = l; }
    u64 need = 0; for (int k = 0; k < 64; k++) mid_early[k] = 0;
    EACH { int old = !cells[c].sure ? 1 : cells[c].above && (cells[c].first >= cut || cells[c].above >= cells[c].below); if (old) { if (cells[c].above | cells[c].below) need |= BIT(k); } else mid_early[k] |= 1u << (c & 31); }
    *show = need; return cut;
}
// Which of the changed KBs show above the line of their change, with what else in them than now? *cut: the last of these lines.
// seen: the n rows of cells in the picture; count 0: from this line on, plane `first` scrolls by columns.
// news: which fours of a row's cells, 32 bits, have anything new since the last picture (n cells from c on are asked for); 0 if nobody knows.
ASKS static u64 look(const frame_t *f, seen_t *seen, int n, const u8 *copy, int *cut, u32 (*news)(u32 nt, int c, int n, int mask)) {
    if (was.at < 0x10000 && was.rate) mid_run(was.t, was.at, 1024 - (was.at & 1023), was.rate), was.rate = 0;       // the last one, at the same pace
    memset(olds, 0, sizeof olds); olds[64] = copy; fresh = news; kb_lines(f->height);
    // a row that scrolls from line to line counts once, with all of its cells that it shows
    int m = 0; for (int i = 0; i < n; i++) {
        seen_t *p = &seen[m - 1]; const seen_t s = seen[i]; int all = (s.mask & 127) + 1, c = s.count < all ? s.count : all;
        if (m && c && p->count && p->nt == s.nt && p->mask == s.mask && s.line > p->line) {
            int d = (s.first - p->first) & (all - 1), e; if (d < all >> 1) e = d + c; else e = p->count + all - d, p->first = s.first, e = e < c ? c : e;
            if (e > p->count) p->count = e < all ? e : all;
        } else seen[m] = s, seen[m++].count = c;
    }
    n = m;
    int from = 1, next = 0; u64 show = 0, wait = 0; const seen_t *all = seen; int total = n;
    for (; n--; seen++) {
        if (seen->line >= next || seen->line < from) wait = after(from = seen->line, &next);
        if (!(wait & ~show)) continue;
        show |= seen->count ? wait & row(seen->nt, seen->first, seen->count, seen->mask & 127) : columns(f, seen->first, seen->line, show);
        if (!seen->count) next = 0;
    }
    int end = 0; for (int i = 0; i < nlist; i++) if (done[list[i]] > end) end = done[list[i]];
    for (int i = 0; i < f->nspr && show != mid; i++) {
        const spr_t *s = &f->spr[i]; int y = s->y > f->group[s->group].from ? s->y : f->group[s->group].from; if (y < 0) y = 0;
        if (y >= end || y >= f->group[s->group].to || y >= s->y + s->h * 8 || s->x <= -32 || s->x >= 320) continue;
        u32 c = s->attr & 0x7ff; u64 u = graphics(c) | graphics(c + s->w * s->h - 1); if (u & mid & ~show) show |= u & after(y, &next);
    }
    *cut = 0;
    for (int i = 0; i < nlist; i++) { int k = list[i]; if (!(show & BIT(k))) continue; if (same((const u64 *)mid_old(k, copy), (const u64 *)(vram + k * 1024))) show &= ~BIT(k); }
    if (!show) return 0;
    int cols = 0; for (int i = 0; i < total; i++) cols |= !all[i].count;
    if (cols) { for (int k = 0; k < 64; k++) { mid_early[k] = 0; if (show & BIT(k) && line_of[k] > *cut) *cut = line_of[k]; } return show; }
    *cut = best_cut(f, all, total, &show); return show;
}
u64 mid_show(const frame_t *f, seen_t *seen, int n, const u8 *copy, int *cut, u32 (*news)(u32 nt, int c, int n, int mask)) { return !mid || f->interlace ? 0 : look(f, seen, n, copy, cut, news); }

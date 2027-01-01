// Hands a noted frame to the RSP. rsp_plan.S finds out which rows of which name tables are needed, and where each line of the
// picture finds its layers; rsp_sprites.S and rsp_vdp.S draw. rsp_cols.S comes first if planes scroll
// by columns, with rsp_gather.S after the rows if they do that wildly. Double height, which few games have, those programs don't know: for that the same lists are made here (lists_here()).
#include <rdk.h>
#include <malloc.h>
#include <string.h>
#include "rcp.h"
#include "vdpr.h"
extern rsp_ucode_t rsp_vdp, rsp_plan, rsp_cols, rsp_sprites, rsp_gather;
static u32 arena_size;                  // for the strips
#define MAXSTRIP 4096
#define CCOPY ((MAXCHANGE * 2 + 959) / 960 * 960)
#define SLAYER_LINES 256                // 8 above and 8 below the picture
static u8 *arena, *slayer_mem, *slayer, *copy; static vstrip_t *strips; static vseg_t base[MAXH] PLACE(second.a) __attribute__((aligned(16))), *segs; static vspr_t sprs[80] __attribute__((aligned(16)));
#define LISTS 15                        // of sprites, for 16 lines each
static vspr_t *many;                    // 80 for each list
static u32 vparams[2][VPARAMS / 4] __attribute__((aligned(16))), plans[2][PPARAMS / 4] __attribute__((aligned(16)));     // for the picture, or its upper and its lower part
static u8 *lcopy, *ccopy, *gcopy, *kept_rows;   // for rsp_plan.S: the lines and the colour changes, and what it knows of the rows
extern u8 copying;                      // the RSP may still be reading the console's video memory
static int nstrip;
#define ASKS __attribute__((noinline, section(".text.asks")))     // what few pictures need stays out of the way of the busy code

// ---- rows of the name tables, kept unpacked ----
// A row has 64 or 128 cells in pieces of 4 (32 cells: twice the same), and its first 48 again at the end, so that a
// screen's width can be read from any place. A piece stays good until its name table words or its patterns change.
#define MAXRANGE 20        // see VP_GROUPS
#define MAXROW 192
typedef struct {
    u32 at; u16 nt, pitch; u8 cells, mask, used; u32 good, need;     // a bit per piece
    u64 ntbit;                                          // KB of video memory where the row lies
    u64 words[32], dep[32];
} row_t;
static u64 uses[MAXROW];                // that and the KBs of all its patterns, 0 if no piece is good
static row_t *rows; static int nrows, nwant; static u8 want[MAXROW]; static u8 rowof[2048]; static u32 kept, top; static int full;   // kept: bytes taken by rows; top: what a frame alone needs comes from the end
// Double height (see md.h). The two halves of all patterns are put apart, and the rows of the name tables are written out
// with the numbers that these have then. A row's name has bit 0 set if it shows the lower lines.
#define NAMES 32768                     // at the end of the arena
static int tall, nnames; static u8 nameof[2048];
#define ROWKEY(nt) (((nt) & 0xffff) >> 6 | ((nt) & 1) << 10)
static u32 lower(u32 y) { return y >> 15 & 1; }
ASKS static void halves(u64 dirty) {
    for (int k = 0; k < 64; k++) {
        if (!(dirty >> (63 - k) & 1)) continue;
        const u64 *s = (const u64 *)(vram + k * 1024); u64 *u = (u64 *)(copy + k * 512), *l = u + 4096;
        for (int i = 0; i < 64; i++) { u64 a = s[i * 2], b = s[i * 2 + 1]; u[i] = (a & 0xffffffff00000000ull) | b >> 32; l[i] = a << 32 | (u32)b; }
        data_cache_hit_writeback_invalidate(u, 512); data_cache_hit_writeback_invalidate(l, 512);
    }
}
// Where the RSP finds a row of mask + 1 bytes.
ASKS static u32 names(u32 nt, u32 mask) {
    if (!tall) return nt;
    u8 *n = &nameof[ROWKEY(nt)]; u32 at = *n * 256; if (*n != 255) return at;
    if (nnames == NAMES / 256) return 0;
    *n = nnames++; at = *n * 256;
    const u64 *s = (const u64 *)(vram + (nt & 0xfffe)); u64 *d = (u64 *)(arena + arena_size - NAMES + at), flip = nt & 1 ? 0x0400040004000400ull : 0;
    for (u32 i = 0; i <= mask / 8; i++) d[i] = (s[i] & 0xfbfffbfffbfffbffull) | ((s[i] >> 2 ^ flip) & 0x0400040004000400ull);
    data_cache_hit_writeback_invalidate(d, 256); return at;
}
ASKS static void rows_drop(void) { nrows = nwant = 0; kept = 0; memset(rowof, 255, sizeof rowof); }
ASKS static row_t *row_get(u32 nt, int wsh) {
    int i = rowof[ROWKEY(nt)]; row_t *r;
    if (i != 255 && rows[i].nt == nt && rows[i].mask == (1 << (wsh - 2)) - 1) r = &rows[i];
    else {
        int cells = wsh > 6 ? 128 : 64; u32 pitch = cells * 8 + 384;
        if (i != 255 && rows[i].cells == cells && !rows[i].used) r = &rows[i];
        else {
            if (nrows >= MAXROW - 1 || kept + pitch * 8 > top) { full = 1; return &rows[MAXROW - 1]; }
            i = nrows++; r = &rows[i]; r->at = PhysicalAddr(arena) + kept; kept += pitch * 8; r->used = 0;
        }
        r->nt = nt; r->pitch = pitch; r->cells = cells; r->mask = (1 << (wsh - 2)) - 1; r->good = 0; uses[i] = 0; r->ntbit = 1ull << (63 - (nt >> 10)); rowof[ROWKEY(nt)] = i;
    }
    if (!r->used) { r->used = 1; r->need = 0; want[nwant++] = r - rows; }
    return r;
}
// pieces under pixels x to x + w - 1, x inside the row
static inline u32 pieces(const row_t *r, int x, int w) {
    int a = x >> 5, n = ((x & 31) + w + 31) >> 5; u32 m = (1u << n) - 1;
    if (r->cells == 128) return m << a | (a ? m >> (32 - a) : 0);
    m <<= a & 15; return a > 15 ? m : (m | m >> 16) & 0xffff;
}
ASKS static void row_check(int i, u64 dirty) {
    row_t *r = &rows[i]; const u64 *w = (const u64 *)(vram + (r->nt & 0xfffe)); u32 g = r->good; int nt = (r->ntbit & dirty) != 0; u64 all = 0;
    for (int c = 0; c < 32 && g >> c; c++) if (g >> c & 1) { if (r->dep[c] & dirty || (nt && w[c & r->mask] != r->words[c])) r->good &= ~(1u << c); else all |= r->dep[c] | r->ntbit; }
    uses[i] = all;
}
ASKS static void rows_check(u64 dirty) {
    if (dirty) for (int i = 0; i < nrows; i++) if (uses[i] & dirty) {
        if (uses[i] & ~dirty & ~rows[i].ntbit) row_check(i, dirty); else rows[i].good = 0, uses[i] = 0;      // (all patterns are new: no need to look)
    }
}      // what changed isn't good any more
// for mid.c: which pieces of this row have to be made
ASKS static u32 rows_news(u32 nt, int c, int n, int mask) {
    int i = rowof[ROWKEY(nt)]; if (i == 255 || rows[i].nt != nt || rows[i].mask != mask >> 2) return ~0u;
    u32 m = rows[i].need & ~rows[i].good; return rows[i].cells == 128 ? m : m | m << 16;
}
ASKS static void rows_build(u64 old) {          // lists what is missing. old: KBs whose names are those in the RSP's copy
    int page = tall ? 4 : 5;            // 1 KB: 16 or 32 patterns
    for (int k = 0; k < nwant; k++) {
        row_t *r = &rows[want[k]]; u32 m = r->need & ~r->good; if (!m) continue;
        const u64 *v = (const u64 *)((old & r->ntbit ? copy : vram) + (r->nt & 0xfffe)); u32 at = names(r->nt, r->mask * 8 + 7); r->good |= m; u64 all = r->ntbit; int n = r->cells / 4;
        for (int c = 0; c < n; c++) {
            if (!(m >> c & 1)) continue;
            int e = c; for (; e < n && m >> e & 1 && e - c < 10 && (e < 12) == (c < 12); e++) {
                u64 w = v[e & r->mask], d = 0; r->words[e] = w;
                for (int q = 0; q < 4; q++, w >>= 16) d |= 1ull << (63 - (w >> page & 63));
                r->dep[e] = d; all |= d;
            }
            if (nstrip >= MAXSTRIP) return;
            vstrip_t *s = &strips[nstrip++]; s->dst = r->at + c * 32; s->nt = at; s->mask = r->mask * 8 + 7; s->first = c * 8 & s->mask, s->from = 0; s->count = (e - c) * 4; s->len = (e - c) * 32; s->skip = r->pitch - s->len; s->again = c < 12 ? r->cells : 0;
            c = e - 1;
        }
        uses[want[k]] |= all;
    }
}
void draw_init(u32 bytes) {
    slayer_mem = memalign(16, SLAYER_LINES * SPITCH); slayer = slayer_mem + 8 * SPITCH + 24;
    copy = memalign(8192, 4096 + 65536); assertf(copy, "draw: no memory"); copy += 4096;      // (mid.c compares it with the video memory, which begins at a multiple of 8 KB: so they don't share places in the data cache)
    rows = memalign(16, MAXROW * sizeof *rows); strips = memalign(16, MAXSTRIP * sizeof *strips); segs = memalign(16, 3 * MAXH * sizeof *segs);
    gcopy = memalign(16, G_COLS + (MAXH + 12) * 80); assertf(gcopy, "draw: no memory"); data_cache_hit_writeback_invalidate(gcopy, G_COLS + (MAXH + 12) * 80);
    lcopy = memalign(16, 4096); ccopy = memalign(16, CCOPY); data_cache_hit_writeback_invalidate(ccopy, CCOPY); kept_rows = memalign(16, PL_ROWS + PL_ROWS2); assertf(lcopy && ccopy && kept_rows, "draw: no memory"); data_cache_hit_writeback_invalidate(lcopy, 4096); data_cache_hit_writeback_invalidate(kept_rows, PL_ROWS + PL_ROWS2);
    data_cache_hit_writeback_invalidate(strips, MAXSTRIP * sizeof *strips); data_cache_hit_writeback_invalidate(segs, 3 * MAXH * sizeof *segs);      // (the RSP writes them; nothing old may come out of the cache over it)
    arena_size = bytes; arena = memalign(16, bytes); many = memalign(16, LISTS * 80 * sizeof *many); assertf(many && arena && slayer_mem && strips && segs && rows, "draw: no memory"); rows_drop(); rows[MAXROW - 1] = (row_t){ .at = PhysicalAddr(arena), .pitch = 896, .cells = 64, .mask = 15 };
    data_cache_hit_writeback_invalidate(arena, arena_size); data_cache_hit_writeback_invalidate(slayer_mem, SLAYER_LINES * SPITCH); data_cache_hit_writeback_invalidate(copy, 65536);
}
typedef vseg_t where_t;                 // RDRAM address of each line's first pixel in the word a (or b, if the pointer is one word on)
// Scrolling by columns: each pair of cells has its own height. The lines from l on whose columns are the
// same cells get a layer of their own, columns of equal height side by side in one strip.
#define PITCH 352
static int same_columns(const u16 *v, const u16 *w, int b) {
    for (int c = b; c < 40; c += 2) if (v[c] != w[c]) return 0;
    return (v[38] & v[39]) == (w[38] & w[39]);
}
ASKS static int columns(const frame_t *f, int b, int l, where_t *w) {
    const line_t *t = &f->line[l]; const planes_t *p = &f->set[t->set]; const u16 *v = f->cols[t->cols];
    int H = f->height, W = t->flags & LF_H40 ? 320 : 256, e = l + 1, some = 0, l0 = l; u32 mask = p->wmask * 2 + 1;
    #define HS(q) (b ? (q)->hs_b : (q)->hs_a)
    int c0 = (HS(t) + 15) >> 4 & p->wmask >> 1;
    for (; e < H; e++) { const line_t *q = &f->line[e]; if (q->set != t->set || (q->cols != t->cols && !same_columns(v, f->cols[q->cols], b)) || (q->flags ^ t->flags) & (LF_ON | LF_H40 | LF_COLS) || ((HS(q) + 15) >> 4 & p->wmask >> 1) != c0) break; }
    u32 size = PITCH * (e - l + 16); if (kept + size > top) { full = 1; for (; l < e; l++) w[l].a = PhysicalAddr(arena); return e; }
    top -= size; u32 at = top + PhysicalAddr(arena);
    for (; l < e; l++) { int s = -HS(&f->line[l]) & 15; some |= s; w[l].a = at + (8 + l - l0) * PITCH + 16 - s; }
    int height[21]; height[0] = t->flags & LF_H40 ? v[38] & v[39] : 0; for (int c = 0; c < W / 16; c++) height[c + 1] = v[c * 2 + b];
    for (int c = some ? 0 : 1, n; c <= W / 16; c += n) {
        for (n = 1; c + n <= W / 16 && height[c + n] == height[c]; n++) ;
        int vs = height[c]; u32 first = (c0 + c - 1) * 4 & mask;
        for (int r = (l0 + vs) >> 3; r <= (e - 1 + vs) >> 3 && nstrip < MAXSTRIP; r++) {
            vstrip_t *s = &strips[nstrip++]; u32 nt = names((((b ? p->nt_b : p->nt_a) + ((r & p->hmask) << (p->wsh + 1))) & 0xffff) | lower(vs), mask);
            s->dst = at + (8 + r * 8 - vs - l0) * PITCH + c * 16; s->count = n * 2; s->again = 0; s->from = 0; s->len = n * 16; s->skip = PITCH - n * 16;
            if (n == 1) { s->nt = nt + (first & ~7); s->mask = 7; s->first = first & 7; } else { s->nt = nt; s->mask = mask; s->first = first; }
        }
    }
    return e;
}
static seen_t seen[MAXSEEN]; static int nseen, sees;       // for mid.c, in pictures where it has something to look for
#define SEEN(...) do { if (sees && nseen < MAXSEEN) seen[nseen++] = (seen_t){ __VA_ARGS__ }; } while (0)
ASKS static void plane(const frame_t *f, int b, where_t *w) {
    int H = f->height, lx = -1, hf = -1, cols = 0, next = 0; row_t *r = 0; u32 lnt = ~0u;
    for (int l = 0; l < H;) {        // next: where the next stretch of lines begins (frame_t's more)
        while (next <= l) next += f->more[next] + 1;
        const line_t *t = &f->line[l]; int vs = b ? t->vs_b : t->vs_a, hs = b ? t->hs_b : t->hs_a;
        // nothing of plane A shows on a line full of window
        if (!(t->flags & LF_ON) || (!b && !t->win0 && t->win1 * 8 >= (t->flags & LF_H40 ? 320 : 256))) { w[l].a = PhysicalAddr(arena); l++; continue; }
        if (t->flags & LF_COLS) {       // as one if all columns stand at the same height
            const u16 *v = f->cols[t->cols]; vs = v[b]; if (!cols) { cols = 1; SEEN(l, 0, b, 0, 0); }
            if (t->cols != hf) { int c = b; while (c < 40 && v[c] == vs) c += 2; if (c >= 40) hf = t->cols; }
            if (t->cols != hf || (hs & 15 && (t->flags & LF_H40 ? v[38] & v[39] : 0) != vs)) { l = columns(f, b, l, w); continue; }
            vs += l;
        }
        else cols = 0;
        const planes_t *p = &f->set[t->set];
        u32 nt = (((b ? p->nt_b : p->nt_a) + ((vs >> 3 & p->hmask) << (p->wsh + 1))) & 0xffff) | lower(vs); int x = hs & (p->wmask * 8 + 7);
        if (nt != lnt) { lnt = nt; r = row_get(nt, p->wsh); lx = -1; }
        if (x >> 3 != lx) { lx = x >> 3; if (!cols) SEEN(l, p->wmask, lx, t->flags & LF_H40 ? 41 : 33, nt); r->need |= pieces(r, x | 7, t->flags & LF_H40 ? 320 : 256); }
        u32 at = r->at + (vs & 7) * r->pitch + x; w[l++].a = at;
        // the lines below it in the same row of cells, as long as they are scrolled alike: 64 bits at a time
        typedef u64 __attribute__((may_alias)) four; const four *q = (const four *)t; const u64 here = b ? 0xffff0000ffffull : 0xffff0000ffff0000ull, one = b ? 1 : 0x10000, what = 0xff00ffffff000000ull; u32 pitch = r->pitch;
        int k = ~vs & 7, n = next - l; if (t->flags & LF_COLS) continue;
        if (n) { if (n > k) n = k; k -= n; q += 2 * n; while (n--) w[l++].a = at += pitch; if (l < next) continue; }
        for (; k && l < H && !(((q[2] ^ (q[0] + one)) & here) | ((q[3] ^ q[1]) & what)); k--, q += 2) w[l++].a = at += pitch;
    }
}
// ---- sprites ----
// Which sprite holds from where to where. A list that changes in the middle of the picture (vdp.c) keeps most of its
// sprites: those that are in the next one too go on, in the same order, so that the RSP gets them once.
static struct { s16 spr, from, to; } hold[MAXSPR]; static struct { s16 from, to; } range[MAXRANGE];
ASKS static int sprites_held(const frame_t *f) {
    static struct { s16 spr, from, to, next; } node[MAXSPR]; static s16 live[MAXSPR];       // a list; those of the group before this one, in order
    int n = 0, head = -1, last = -1, g = -1, from = 0, to = f->height, nlive = 0, c = 0; u64 some = 0;     // some: a bit for each place where one of those is
    #define SPOT(o) (1ull << (((o)->x ^ (o)->y * 5) & 63))
    for (int i = 0; i < f->nspr; i++) {
        const spr_t *s = &f->spr[i]; if (s->group != g) {
            g = s->group, last = -1, from = f->group[g].from, to = f->group[g].to; nlive = c = 0; some = 0;
            for (int k = head; k >= 0; k = node[k].next) if (node[k].to == from) live[nlive++] = k, some |= SPOT(&f->spr[node[k].spr]);
        }
        int k = nlive; if (some & SPOT(s)) for (k = c; k < nlive; k++) {
            const spr_t *o = &f->spr[node[live[k]].spr]; if (o->y == s->y && o->x == s->x && o->attr == s->attr && o->w == s->w && o->h == s->h) break;
        }
        if (k < nlive) last = live[k], node[last].to = to, c = k + 1;
        else { k = n++; node[k].spr = i; node[k].from = from; node[k].to = to; if (last < 0) node[k].next = head, head = k; else node[k].next = node[last].next, node[last].next = k; last = k; }
    }
    n = 0; for (int k = head; k >= 0; k = node[k].next, n++) hold[n].spr = node[k].spr, hold[n].from = node[k].from, hold[n].to = node[k].to;
    return n;
}
// More than 80 in a picture, as in a game with two players' halves: each 16 lines have a list of their own then, with
// what is seen there: a line shows 20 at most (16 if it is 256 wide). A range counts only where it cuts the sprite in these lines.
ASKS static int sprites_many(const frame_t *f, int held, u32 *lists, u32 *smask, u32 *sops) {
    u8 n[LISTS] = { 0 }, on[MAXH + 16] = { 0 }; int nr = 0, most = f->h40 ? 20 : 16; u32 mask = 0, ops = 0;
    for (int i = 0; i < held; i++) {
        const spr_t *s = &f->spr[hold[i].spr]; int from = hold[i].from, to = hold[i].to, a = s->y > from ? s->y : from, e = s->y + s->h * 8; if (e > to) e = to;
        for (int l = a & ~15; l < e; l += 16) {
            int b = l >> 4, first = a > l ? a : l, end = e < l + 16 ? e : l + 16, top = first == from && from > s->y, low = end == to && to < s->y + s->h * 8, r = 0, seen = 0;
            for (int k = first; k < end; k++) seen |= on[k]++ < most;
            if (!seen || n[b] == 80) continue;
            if (top || low) {               // any range will do that cuts it in the same places
                while (r < nr && ((top ? range[r].from != from : range[r].from > first) || (low ? range[r].to != to : range[r].to < end))) r++;
                if (r == MAXRANGE) continue;
                if (r == nr) range[nr].from = from, range[nr++].to = to;
                r++;
            }
            many[b * 80 + n[b]++] = (vspr_t){ .y = s->y, .x = s->x, .attr = s->attr, .w = s->w | r << 3, .h = s->h * 8 };
            if (s->x == -128) continue;
            u32 m = (a < l + 8 && e > l ? 1u : 0) | (a < l + 16 && e > l + 8 ? 2u : 0); mask |= m << (l >> 3); if ((s->attr & 0x6000) == 0x6000) ops |= m << (l >> 3);
        }
    }
    for (int b = 0; b < LISTS; b++) lists[b] = PhysicalAddr(&many[b * 80]) | n[b] << 24, data_cache_hit_writeback(&many[b * 80], n[b] * 8 + 8);
    *smask = mask; *sops = ops; return nr;
}

// Changed KBs, for a picture in two parts: `to` gets what they hold now, the RSP's copy what the upper part shows
ASKS static void two_parts(u64 show, u8 *to) {
    for (int k = 0; k < 64; k++) if (show >> (63 - k) & 1) {
        mid_keep(to, vram + k * 1024); data_cache_hit_writeback_invalidate(to, 1024); to += 1024; u8 *c = copy + k * 1024;
        u32 early = mid_early[k]; int old = mid_kept(k); if (old) mid_keep(c, mid_old(k, copy)); for (int i = 0; early; i++, early >>= 1) if (early & 1) memcpy(c + i * 32, vram + k * 1024 + i * 32, 32), old = 1;
        if (old) data_cache_hit_writeback(c, 1024);
    }
}
// What both ways of making the lists leave behind
typedef struct {
    u32 mask, ops, lists[LISTS]; int nr;            // sprites: strips of 8 lines that have some, and some that change the light; the lists; ranges
    u64 dirty, show; int cut; u8 *news;             // KBs that changed; those that the part of the picture above line `cut` shows as they were, and what is in them now
    vseg_t *list; int nstrip, upper, nseg, all;     // (from lists_here:) pieces of rows, those of the upper part; lines likewise
} job_t;
ASKS static void lists_here(const frame_t *f, job_t *j) {
    static u32 ww[MAXH]; int H = f->height, W = f->h40 ? 320 : 256; int again = 0; const u32 mask = j->mask, ops = j->ops; u64 dirty = j->dirty;
    rows_check(dirty);
    int any = f->any_win;
    vseg_t *w = base, *list = any ? segs : base; for (int l = 0; l < H; l++) CLAIM(&w[l]);     // without a window the lines' places are the list for the RSP already
restart:
    nstrip = 0; nwant = 0; full = 0; nseen = 0; sees = mid_any(); top = arena_size; if (tall) { top -= NAMES; nnames = 0; memset(nameof, 255, sizeof nameof); }
    plane(f, 0, w); plane(f, 1, (where_t *)&w->b);
    // the window's rows
    if (any) for (int l = 0, run = 0, next = f->more[0] + 1; l < H;) {        // (line `run` stands for all up to `next`)
        while (next <= l) run = next, next += f->more[next] + 1;
        const line_t *t = &f->line[run]; int e = (l | 7) + 1; if (e > H) e = H;
        int lo = 99, hi = 0;
        for (const line_t *q = t; ; run = next, next += f->more[next] + 1, q = &f->line[run]) {
            if (q->win1 > q->win0 && q->flags & LF_ON) { if (q->win0 < lo) lo = q->win0; if (q->win1 > hi) hi = q->win1; if (hi == q->win1) t = q; }
            if (next >= e) break;
        }
        if (hi > lo) {
            u32 sh = t->flags & LF_H40 ? 7 : 6; row_t *r = row_get(((f->set[t->set].nt_w + ((l >> 3) << sh)) & 0xffff) | f->interlace >> 1, sh - 1);
            SEEN(l, ((1 << (sh - 1)) - 1) | SEEN_WIN, lo, hi - lo, r->nt); r->need |= pieces(r, lo * 8, (hi - lo) * 8); for (int k = l; k < e; k++) ww[k] = r->at + (k & 7) * r->pitch;
        }
        l = e;
    }
    if (full && !again) { again = 1; for (int i = 0; i < nrows; i++) rows[i].used = 0; rows[MAXROW - 1].used = 0; rows_drop(); goto restart; }
    // Graphics that changed while the picture was shown (mid.c): the lines above that are drawn first, with what was there
    // before, and the rest in a second run of the RSP. That one gets the new contents packed, from the arena.
    int cut = 0, nseg = 0; u64 show = full ? 0 : mid_show(f, seen, nseen, copy, &cut, rows_news); u8 *news = 0;
    if (show) {
        u32 n = __builtin_popcountll(show) * 1024; if (kept + n > top) show = 0;
        else {
            top -= n; news = arena + top; dirty &= ~show; two_parts(show, news);
            for (int i = 0; i < nrows; i++) if (rows[i].ntbit & show) rows[i].good = 0, uses[i] = 0;
        }
    }
    int straight = nstrip; rows_build(show); int upper = nstrip;
    if (show) {
        for (int i = 0; i < straight && nstrip < MAXSTRIP; i++) strips[nstrip++] = strips[i];           // (those of columns(), again)
        for (int k = 0; k < nwant; k++) if (uses[want[k]] & show) row_check(want[k], show);
        rows_build(0);
    }
    for (int k = 0; k < nwant; k++) rows[want[k]].used = 0;
    // the lines
    vseg_t *g = list; u32 spr = PhysicalAddr(slayer); const line_t *t = f->line;
    if (!any && f->all_on == f->any_on && f->all_on & LF_ON) {         // all lines alike: their places are there already (list is base)
        int fl = SEG_ANY | SEG_LAST | (f->all_on & LF_SH ? SEG_SH : 0) | (f->all_on & LF_LEFT ? SEG_LEFT : 0); nseg = cut;
        for (int l = 0; l < H; l += 8, spr += 8 * SPITCH) {
            u32 what = (u32)(fl | (mask >> (l >> 3) & 1 ? SEG_SPR : 0) | (ops >> (l >> 3) & 1 ? SEG_OPS : 0)) << 8 | l, s = spr;
            for (vseg_t *e = g + 8; g < e; g++, what++, s += SPITCH) ((u32 *)g)[2] = what, g->spr = s;
        }
    } else for (int l = 0, same = 0; l < H; l++, spr += SPITCH) {
        if (l == cut) nseg = g - list;
        if (same) same--; else t = &f->line[l], same = f->more[l];       // (one line of the data cache for all that are alike)
        int fl = SEG_ANY | (mask >> (l >> 3) & 1 ? SEG_SPR : 0) | (t->flags & LF_SH ? SEG_SH : 0) | (ops >> (l >> 3) & 1 ? SEG_OPS : 0) | (t->flags & LF_LEFT ? SEG_LEFT : 0);
        u32 a = w[l].a, b = w[l].b; if (any) FRESH(g);
        if (!(t->flags & LF_ON)) { *g++ = (vseg_t){ 0, 0, 0, SEG_ANY | SEG_OFF | SEG_LAST, l, spr }; continue; }
        int w0 = t->win0 * 8, w1 = t->win1 * 8; if (w1 > W) w1 = W;
        if (w1 <= w0) *g++ = (vseg_t){ a, b, 0, fl | SEG_LAST, l, spr };
        else {
            if (w0) *g++ = (vseg_t){ a, b, 0, fl, l, spr };
            *g++ = (vseg_t){ ww[l] + w0, b + w0, w0, w1 < W ? fl : fl | SEG_LAST, l, spr };
            if (w1 < W) *g++ = (vseg_t){ a + w1, b + w1, w1, fl | SEG_LAST, l, spr };
        }
    }
    if (cut == H) nseg = g - list;      // (all of the picture is above it: the second run only copies)
    j->dirty = dirty; j->show = show; j->cut = cut; j->news = news; j->list = list; j->nstrip = nstrip; j->upper = upper; j->nseg = nseg; j->all = g - list;
    data_cache_hit_writeback(strips, nstrip * sizeof *strips); data_cache_hit_writeback(list, (u8 *)g - (u8 *)list);
}
// Sprites: a strip of 8 lines each for the RSP
static __attribute__((noinline)) void sprite_lists(const frame_t *f, job_t *j) {
    u32 mask = 0, ops = 0, *lists = j->lists; int H = f->height, ns = 0, nr = 0, held = f->nspr;
    if (f->ngroups <= 1 && held <= 80) {            // nearly always: one list for all of the picture
        int from = f->group[0].from, to = f->group[0].to;
        for (; ns < held; ns++) {
            const spr_t *s = &f->spr[ns]; int a = s->y, e = a + s->h * 8, r = 0; if (a < from) a = from; if (e > to) e = to;
            if (a > s->y && from > 0 || e < s->y + s->h * 8 && to < H) r = nr = 1;
            FRESH(&sprs[ns]); sprs[ns] = (vspr_t){ .y = s->y, .x = s->x, .attr = s->attr, .w = s->w | r << 3, .h = s->h * 8 };
            if (s->x != -128 && e > a) { u32 m = (2u << ((e - 1) >> 3)) - (1u << (a >> 3)); mask |= m; if ((s->attr & 0x6000) == 0x6000) ops |= m; }
        }
        range[0].from = from; range[0].to = to; data_cache_hit_writeback(sprs, ns * 8 + 8); for (int b = 0; b < LISTS; b++) lists[b] = PhysicalAddr(sprs) | ns << 24;
        j->mask = mask; j->ops = ops; j->nr = nr; return;
    }
    held = sprites_held(f); if (held <= 80) {
        for (; ns < held; ns++) {
            const spr_t *s = &f->spr[hold[ns].spr]; int from = hold[ns].from, to = hold[ns].to, r = 0, y = s->y, e = y + s->h * 8;
            #define LO(a) ((a) > y ? (a) : y)
            #define HI(b) ((b) < e ? (b) : e)
            if (LO(from) > LO(0) || HI(to) < HI(H)) {      // a range that is the same for this sprite's lines will do
                for (r = 0; r < nr && (LO(range[r].from) != LO(from) || HI(range[r].to) != HI(to)); r++) ;
                if (r == MAXRANGE) break;
                if (r == nr) range[nr].from = from, range[nr++].to = to;
                r++;
            }
            sprs[ns] = (vspr_t){ .y = s->y, .x = s->x, .attr = s->attr, .w = s->w | r << 3, .h = s->h * 8 };
            int a = s->y >> 3, z = (s->y + s->h * 8 - 1) >> 3; if (a < from >> 3) a = from >> 3; if (z > (to - 1) >> 3) z = (to - 1) >> 3; if (s->x != -128) for (; a <= z; a++) { mask |= 1u << a; if ((s->attr & 0x6000) == 0x6000) ops |= 1u << a; }
        }
        data_cache_hit_writeback(sprs, ns * 8 + 8); for (int b = 0; b < LISTS; b++) lists[b] = PhysicalAddr(sprs) | ns << 24;
    }
    if (ns < held) nr = sprites_many(f, held, lists, &mask, &ops);
    j->mask = mask; j->ops = ops; j->nr = nr;
}
// The same from what rsp_plan.S knows of its rows: 0 if all these cells are unpacked and nothing they are made from has changed
static u32 changed32; static u64 changed;
ASKS static u32 plan_news(u32 nt, int c, int n, int mask) {
    if (changed >> (63 - (nt >> 10)) & 1) return ~0u;
    typedef u64 __attribute__((may_alias)) four; const four *q = (const four *)(kept_rows + PL_NT); u32 name = nt | (mask + 1) >> 6; u64 all = name * 0x10001u; all |= all << 32; int i = 0;
    for (;; i += 4) { if (i == 128) return ~0u; u64 v = q[i / 4] ^ all; if ((v - 0x0001000100010001ull) & ~v & 0x8000800080008000ull) break; }
    while (((u16 *)q)[i] != name) if (++i & 3) ; else return ~0u;
    int a = c >> 2, m = mask == 127 ? 31 : 15; u32 good = ((u32 *)(kept_rows + PL_GOOD))[i]; for (n = ((c & 3) + n + 3) >> 2; n--; a++) if (!(good >> (a & m) & 1)) return ~0u;
    return ((u32 *)(kept_rows + PL_USES))[i] & changed32 ? ~0u : 0;
}
// The rows of cells that the picture shows, for mid_show(): as rows_seen() in render_ref.c, but whole stretches of lines at a time
ASKS static void rows_seen(const frame_t *f) {
    int n = 0, H = f->height;
    for (int b = 0; b < 2; b++) for (int l = 0, end = 0, last = -1, cols = 0; l < H;) {
        while (end <= l) end += f->more[end] + 1;
        const line_t *t = &f->line[l]; const planes_t *p = &f->set[t->set]; int W = t->flags & LF_H40 ? 40 : 32, vs = b ? t->vs_b : t->vs_a;
        if (!(t->flags & LF_ON) || (!b && !t->win0 && t->win1 >= W)) { l = end; continue; }
        if (t->flags & LF_COLS) { if (!cols) cols = 1, seen[n++] = (seen_t){ l, 0, b, 0, 0 }; l = end; continue; }
        cols = 0;
        int x = (b ? t->hs_b : t->hs_a) >> 3 & p->wmask, nt = ((b ? p->nt_b : p->nt_a) + ((vs >> 3 & p->hmask) << (p->wsh + 1))) & 0xffff;
        if (last != (nt << 8 | x)) last = nt << 8 | x, seen[n++] = (seen_t){ l, p->wmask, x, W + 1, nt };
        l += 8 - (vs & 7); if (l > end) l = end;
    }
    if (f->any_win) for (int l = 0; l < H; l += 8) {
        const line_t *t = &f->line[l]; int lo = 99, hi = 0; for (int k = l; k < l + 8 && k < H; k++) { const line_t *q = &f->line[k]; if (q->win1 > q->win0 && q->flags & LF_ON) { if (q->win0 < lo) lo = q->win0; if (q->win1 > hi) hi = q->win1; if (hi == q->win1) t = q; } }
        if (hi > lo) { int sh = t->flags & LF_H40 ? 7 : 6; seen[n++] = (seen_t){ l, ((1 << (sh - 1)) - 1) | SEEN_WIN, lo, hi - lo, f->set[t->set].nt_w + ((l >> 3) << sh) }; }
    }
    nseen = n;
}
// Columns: do so many lines begin at other ones than the two lines before that rsp_gather.S is the faster way? It knows one layout,
// of 32 rows and not more than 64 cells across.
ASKS static int scattered(const frame_t *f, int most) {
    if (f->nsets > 1 || f->set[0].hmask > 31 || f->set[0].wsh > 6 || most - LAYER_B * 2 / (896 * 8) < 100) return 0;
    int n = f->ncols; u32 a = ~0u, b = ~0u; for (int l = 0; l < f->height; l++) {
        const line_t *t = &f->line[l]; if ((t->flags & (LF_ON | LF_COLS)) != (LF_ON | LF_COLS)) continue;
        u32 at = (*(const u32 *)&t->hs_a + 0xf000f) & 0x3f003f0; if (at != a && at != b) n++;
        b = a; a = at;
    }
    return n > 48;
}
void draw_frame(const frame_t *f, u8 *out) {
    static u8 sh, wide, theirs; static job_t j; int H = f->height, W = f->h40 ? 320 : 256;      // theirs: the arena has rows of rsp_plan.S
    int cols = f->any_on & LF_COLS, drop = 0, w = 0; for (int i = 0; i < f->nsets; i++) w |= f->set[i].wsh == 7;
    int here = f->interlace; if (here) cols = 0;
    if (sh != f->any_sh) { sh = f->any_sh; drop = 1; }     // they look different then: see VP_ATTR
    j.dirty = mid_all(); j.show = 0; j.cut = 0;
    sprite_lists(f, &j);
    int slot = w ? 1408 * 8 : 896 * 8, most = (arena_size - 32 * 1024) / slot - 1; if (most > 127) most = 127;
    if (!here) {
        if (tall) tall = 0, j.dirty = ~0ull, theirs = 0;
        // Graphics that changed while the picture was shown (mid.c): the lines above that are drawn first, with what was there
        // before, and the rest in a second run of the RSP. That one gets the new contents packed, from behind the rows.
        if (mid_any()) {
            changed = j.dirty; changed32 = 0; for (int k = 0; k < 64; k++) if (changed >> (63 - k) & 1) changed32 |= 1u << (31 - (k >> 1));
            int know = theirs && !drop && w == wide; if (know) data_cache_hit_invalidate(kept_rows, PL_ROWS);
            rows_seen(f); j.show = mid_show(f, seen, nseen, copy, &j.cut, know ? plan_news : 0);
            if (j.show) {
                u32 at = cols ? arena_size - __builtin_popcountll(j.show) * 1024 : (most + 1) * slot; if (at + __builtin_popcountll(j.show) * 1024 > arena_size) here = 1, cols = 0;
                else j.news = arena + at, j.dirty &= ~j.show, two_parts(j.show, j.news);
            }
        }
    }
    if (here) { if (theirs || drop) rows_drop(); theirs = 0; lists_here(f, &j); }
    else { if (!theirs || w != wide) drop = 1; theirs = 1; wide = w; }
    // for the drawing
    u32 *p = UncachedAddr(vparams[0]); u64 dirty = j.dirty, show = j.show; int cut = j.cut;
    #define P(x) p[((x) - VDATA) / 4]
    P(VP_COPY) = PhysicalAddr(copy); P(VP_STRIPS) = PhysicalAddr(strips); P(VP_NSTRIP) = show ? j.upper : j.nstrip; P(VP_SMASK) = j.mask; P(VP_SLAYER) = PhysicalAddr(slayer);
    P(VP_SEGS) = PhysicalAddr(here ? j.list : segs); P(VP_NSEG) = j.all; P(VP_OUT) = PhysicalAddr(out); P(VP_WIDTH) = W; P(VP_MAXSPR) = f->h40 ? 20 : 16;
    P(VP_NTS) = tall ? PhysicalAddr(arena + arena_size - NAMES) : PhysicalAddr(copy); for (int r = 0; r < j.nr; r++) P(VP_GROUPS + r * 8) = range[r].from << 16 | range[r].to; for (int b = 0; b < LISTS; b++) P(VP_LISTS + b * 8) = j.lists[b];
    for (int i = 0; i < 8; i++) {
        u32 k = 0x40 | (i & 3) << 4, pr = i >> 2;
        P(VP_ATTRS + i * 4) = (k | pr << 7) << 12; P(VP_ATTR + i * 4) = f->any_sh && pr ? k << 12 | 0x8080 : (k | pr << 7) << 12;       // (/ 16)
    }
    u32 colors = rcp_colors_job(lcopy, ccopy); P(VP_COLORS) = show ? 0 : colors;
    // for what comes before it
    u32 *q = UncachedAddr(plans[0]);
    #define Q(x) q[((x) - PDATA) / 4]
    if (!tall) for (int k = 0; k < 64; k++) if (dirty >> (63 - k) & 1) data_cache_hit_writeback(vram + k * 1024, 1024);
    if (tall) halves(dirty), dirty = 0;
    data_cache_hit_writeback(f->line, H * sizeof(line_t)); if (f->nchanges) data_cache_hit_writeback(f->change, f->nchanges * 2);
    Q(P_LINES) = PhysicalAddr(f->line); Q(P_CHANGES) = PhysicalAddr(f->change); Q(P_CCOPY) = PhysicalAddr(ccopy); Q(P_NCOPY) = colors ? (f->nchanges * 2 + 959) / 960 : 0; Q(P_LCOPY) = PhysicalAddr(lcopy); Q(P_VRAM) = PhysicalAddr(vram); Q(P_COPY) = PhysicalAddr(copy);
    Q(P_DIRTY) = dirty >> 32; Q(P_DIRTY + 4) = dirty; Q(P_MARK) = show >> 32; Q(P_MARK + 4) = show; Q(P_CLEAN) = 1024;
    Q(P_WHAT) = here ? 0 : PLAN_LISTS | (drop ? PLAN_DROP : 0) | (w ? PLAN_WIDE : 0) | (cols ? PLAN_COLS : 0); Q(P_ROWS) = PhysicalAddr(kept_rows); Q(P_ARENA) = PhysicalAddr(arena);
    Q(P_FROM) = 0; Q(P_TO) = show ? cut : H; Q(P_W) = W; Q(P_SLAYER) = PhysicalAddr(slayer); Q(P_SMASK) = j.mask; Q(P_OPS) = j.ops; Q(P_SEGS) = PhysicalAddr(segs); Q(P_STRIPS) = PhysicalAddr(strips);
    Q(P_VDATA) = PhysicalAddr(rsp_vdp.data + VDATA); Q(P_VPARAMS) = PhysicalAddr(vparams[0]); P(VP_VDP) = PhysicalAddr(rsp_vdp.code); P(VP_SPRITES) = PhysicalAddr(rsp_sprites.code); Q(P_MOST) = most;
    Q(P_NCOLS) = 0; Q(P_COLS) = PhysicalAddr(f->cols); Q(P_STRIPEND) = PhysicalAddr(strips + MAXSTRIP - 128 * 4); Q(P_LAYEND) = PhysicalAddr(show ? j.news : arena + arena_size) & ~15; Q(P_HEIGHT) = H; Q(P_PCODE) = PhysicalAddr(rsp_plan.code); Q(P_CCODE) = PhysicalAddr(rsp_cols.code); Q(P_HCOPY) = PhysicalAddr(gcopy + G_COLS); Q(P_NHCOPY) = (f->ncols + 11) / 12;
    P(VP_GATHER) = Q(P_GATHER) = 0; P(VP_PART) = 0;
    if (cols && scattered(f, most)) {
        u32 *g = UncachedAddr(gcopy); const planes_t *s = f->set; g[G_ROWS / 4] = PhysicalAddr(kept_rows); g[G_ARENA / 4] = PhysicalAddr(arena); g[G_LAYER / 4] = Q(P_LAYEND) - 2 * LAYER_B; g[G_HEIGHT / 4] = H;
        g[G_NTS / 4] = s->nt_a << 16 | s->nt_b; g[G_SHIFT / 4] = s->wsh; g[G_DOWN / 4] = s->hmask; g[G_ACROSS / 4] = s->wmask * 8 + 7; g[G_NCOLS / 4] = f->ncols;
        P(VP_GATHER) = Q(P_GATHER) = PhysicalAddr(gcopy); P(VP_GCODE) = PhysicalAddr(rsp_gather.code);
    }
    if (cols) data_cache_hit_writeback(f->cols, f->ncols * sizeof f->cols[0]);
    for (int i = 0; i < f->nsets * 3; i++) Q(P_SETS + i * 4) = ((const u32 *)f->set)[i];
    mid_drawn();
    if (show) {                         // the lower part: from cut on, with sprites from the 8 lines that it is in
        u32 upper = j.mask & ((2u << ((cut - 1) >> 3)) - 1), lower = j.mask & ~0u << (cut >> 3), *a = p, *b = q;
        P(VP_SMASK) = upper; P(VP_NSEG) = j.nseg;
        p = UncachedAddr(vparams[1]); q = UncachedAddr(plans[1]); for (int i = 0; i < VPARAMS / 4; i++) p[i] = a[i]; for (int i = 0; i < PPARAMS / 4; i++) q[i] = b[i];
        a[(VP_PART - VDATA) / 4] = STRIP_LOWER, P(VP_PART) = STRIP_UPPER;
        P(VP_STRIPS) = PhysicalAddr(strips + j.upper); P(VP_NSTRIP) = j.nstrip - j.upper; P(VP_SMASK) = lower; P(VP_COLORS) = colors;
        P(VP_SEGS) = PhysicalAddr(here ? j.list + j.nseg : segs); P(VP_NSEG) = j.all - j.nseg; if (!here) P(VP_STRIPS) = PhysicalAddr(strips);
        Q(P_LINES) = 0; Q(P_NCOPY) = 0; Q(P_NCOLS) = -1; Q(P_VRAM) = PhysicalAddr(j.news); Q(P_CLEAN) = 0; Q(P_DIRTY) = show >> 32; Q(P_DIRTY + 4) = show; Q(P_MARK) = Q(P_MARK + 4) = 0;
        Q(P_WHAT) &= ~(PLAN_DROP | PLAN_COLS); Q(P_FROM) = cut; Q(P_TO) = H; Q(P_VPARAMS) = PhysicalAddr(vparams[1]);
    }
    *SP_STATUS = SP_WSTATUS_CLEAR_SIG0;
    copying = 1; rcp_draw_start(plans[0], show ? plans[1] : 0);
}
void draw_sync(void) { while (!(*SP_STATUS & SP_STATUS_SIG0)) ; copying = 0; }
void draw_strips(int *n, u32 *bytes) { *n = nstrip; *bytes = kept + arena_size - top; }

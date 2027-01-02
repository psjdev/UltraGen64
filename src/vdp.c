// The Mega Drive's video chip as its programs see it: ports, DMA, interrupts. Nothing is drawn
// here; the state is noted line by line (frame_t) and drawn later, all at once.
#include <string.h>
#include "md.h"

vdp_t vdp; u8 *vram; frame_t *frame;
#define V (&vdp)
#define R(n) V->reg[n]
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define VR16(a) (*(u16 *)(vram + (a)))
#define VW16(a, v) (*(u16 *)(vram + (a)) = (v))
#else
#define VR16(a) (vram[a] << 8 | vram[(a) + 1])
#define VW16(a, v) (vram[a] = (v) >> 8, vram[(a) + 1] = (v))
#endif
#define H40 (R(12) & 1)
#define VDISP (R(1) & 8 ? 240 : 224)
u32 sat_base, hs_base; u8 copying, in_display;             // (copying: the RSP may still be reading the video memory. Every write looks at both: side by side they can't throw each other out of the cache)
void draw_sync(void);

static void bases(void) {
    sat_base = (R(5) & (H40 ? 0x7e : 0x7f)) << 9; hs_base = (R(13) & 0x3f) << 10;
}
u16 vdp_rgb555(u16 c, int shade) {
    int r = c >> 1 & 7, g = c >> 5 & 7, b = c >> 9 & 7, o = 0;
    if (shade) { if (shade == 2) o = 7; } else r *= 2, g *= 2, b *= 2;
    #define Q(x) (((x + o) * 31 + 7) / 14)
    return Q(r) << 11 | Q(g) << 6 | Q(b) << 1 | 1;
}
void vdp_reset(void) {
    memset(V, 0, sizeof *V); memset(vram, 0, 65536); vram_dirty = ~0ull;
    R(1) = 4; R(12) = 0x81; R(15) = 2; R(10) = 0xff; V->hc = 255; bases();
}
#include "vdp_queue.h"
u32 queue[4], queue_line, queue_end; int queue_at, queue_slot, queue_wide;
u8 cols_new;         // the column scrolls have changed since they were noted
void vdp_frame_start(void) {
    mid_begin();
    frame->nsets = frame->ncols = frame->nspr = frame->ngroups = frame->nchanges = 0; frame->npals = 1; memcpy(frame->pal0, V->cram, 128); frame->any_sh = frame->any_win = frame->any_on = 0; frame->all_on = 255; frame->one_bg = 1;
    V->line_done = V->spr_done = 0; memset(queue, 0, sizeof queue); queue_line = 0; queue_slot = -1; V->pal_dirty = 0; V->set_dirty = V->line_dirty = cols_new = 1; in_display = 1;
    frame->height = VDISP; queue_end = TO_MCLK(TO_68K(frame->height * MCLK_LINE + X_VINT)); frame->h40 = H40; frame->interlace = (R(12) & 6) == 6 ? 1 | V->odd << 1 : 0; frame->field = R(12) & 2 ? 1 + V->odd : 0;
}
static int set_now;        // the plane tables in use
// A height of the double picture as one of this half of it: see md.h.
static u32 half(u32 y) { y += V->odd; return y >> 1 | (y & 1) << 15; }
// note the lines before this one with the state as it is now
#ifdef N64
int note_lines(int upto);       // fast.c: those that are like the one before them
#endif
u32 line_mask;             // what a line's two scroll values are cut off with
void vdp_catch_up(int upto) {
    int l = V->line_done; if (upto > frame->height) upto = frame->height;
    if (l >= upto) return;
#ifdef N64
    if (note_lines(upto)) return;
    if (!l) { extern u8 copying; if (copying) draw_sync(); }        // (the RSP may still be reading the last picture's lines)
#endif
    V->line_done = upto;
    if (V->pal_dirty) { frame->npals++; V->pal_dirty = 0; }
    if (V->set_dirty) {
        static const u8 sh[4] = { 5, 6, 6, 7 };
        planes_t q; int k = 0;
        q.nt_a = (R(2) & 0x38) << 10; q.nt_b = (R(4) & 7) << 13; q.nt_w = (R(3) & (H40 ? 0x3c : 0x3e)) << 10;
        q.wsh = sh[R(16) & 3]; q.hsh = sh[R(16) >> 4 & 3]; if (q.wsh == 7) q.hsh = 5; else if (q.wsh == 6 && q.hsh == 7) q.hsh = 6;
        q.wmask = (1 << q.wsh) - 1; q.hmask = (1 << q.hsh) - 1;
        while (k < frame->nsets && memcmp(&frame->set[k], &q, sizeof q)) k++;       // games that go to and fro use one again
        if (k == frame->nsets) { if (k < 8) frame->set[frame->nsets++] = q; else k = 7; }
        set_now = k; V->set_dirty = 0; V->line_dirty = 1;
    }
    // what lines have in common until a register changes; some games come here for every line
    static line_t t; static u32 wm; static int wx, wy, cells;
    if (V->line_dirty) {
        int bg = t.bg; V->line_dirty = 0; memset(&t, 0, sizeof t);
        t.flags = (R(1) & 0x40 ? LF_ON : 0) | (H40 ? LF_H40 : 0) | (R(12) & 8 ? LF_SH : 0) | (R(0) & 0x20 ? LF_LEFT : 0) | (R(11) & 4 ? LF_COLS : 0);
        if (R(12) & 8) frame->any_sh = 1;
        t.set = set_now; t.bg = R(7) & 0x3f; if (l && t.bg != bg) frame->one_bg = 0; wm = (8u << frame->set[set_now].wsh) - 1; line_mask = wm << 16 | wm;
        cells = H40 ? 40 : 32; wx = (R(17) & 0x1f) * 2; wy = (R(18) & 0x1f) * 8; if (wx > cells) wx = cells;
    }
    t.pal = frame->npals - 1;
    if (t.flags & LF_COLS) { int k = frame->ncols; if (!cols_new) t.cols = k - 1; else { t.cols = k; frame->ncols++; cols_new = 0;
        if (frame->interlace) for (int c = 0; c < 40; c++) frame->cols[k][c] = half(V->vsram[c]); else memcpy(frame->cols[k], V->vsram, 80); } }
    frame->all_on &= t.flags; frame->any_on |= t.flags;
    int hm = R(11) & 3; u32 va = V->vsram[0], vb = V->vsram[1]; if (frame->interlace) { va = half(va); vb = half(vb); }
#ifdef N64
    // The same in words of 64 bits, for as many lines as the window stays as it is: most pictures come here once, for all of theirs.
    typedef u64 __attribute__((may_alias)) four; four *o = (four *)&frame->line[l]; const u8 *hs = vram + hs_base; u32 low = R(18) & 0x80;
    while (l < upto) {
        int e = upto, in = low ? l >= wy : l < wy; if (l < wy && wy < e) e = wy;
        if (in) t.win0 = 0, t.win1 = cells; else if (R(17) & 0x80) t.win0 = wx, t.win1 = cells; else t.win0 = 0, t.win1 = wx;
        if (t.win1 > t.win0) frame->any_win = 1;
        u64 what = ((const four *)&t)[1]; u32 both = wm << 16 | wm;
        while (l < e) {         // stretches with one scroll value: all, a row of 8, or a single line
            const u8 *h = hs + (hm == 0 ? 0 : hm == 3 ? l * 4 : hm == 2 ? (l >> 3) * 32 : (l & 7) * 4); int to = hm == 0 ? e : hm == 2 ? (l | 7) + 1 : l + 1; if (to > e) to = e; frame->more[l] = to - l - 1;
            u32 v = *(const u32 *)h; u64 a = (u64)(((0u - (v & 0xffff0000u)) | (-v & 0xffff)) & both) << 32;
            do { CLAIM(o); o[0] = a | (u64)((va + l) & 0xffff) << 16 | ((vb + l) & 0xffff); o[1] = what; o += 2; } while (++l < to);
        }
    }
#else
    for (; l < upto; l++) {
        line_t *o = &frame->line[l]; CLAIM(o); *o = t;
        u32 h = hs_base + (hm == 0 ? 0 : hm == 3 ? l * 4 : hm == 2 ? (l >> 3) * 32 : (l & 7) * 4);
        o->hs_a = -VR16(h) & wm; o->hs_b = -VR16(h + 2) & wm;
        o->vs_a = va + l; o->vs_b = vb + l;
        int wv = R(18) & 0x80 ? l >= wy : l < wy;
        if (wv) { o->win0 = 0; o->win1 = cells; } else if (R(17) & 0x80) { o->win0 = wx; o->win1 = cells; } else { o->win0 = 0; o->win1 = wx; }
        if (o->win1 > o->win0) frame->any_win = 1;
    }
#endif
}
// The sprite list, in the chip's order, for these lines. Games that write it while the picture is shown change it line by
// line, mostly at sprites that are elsewhere: if the lines before look the same with it, they and these are one group.
static void sprite_list(int from, int to) {
    #define ON_LINES(s, a, b) ((s)->y < (b) && (s)->y + (s)->h * 8 > (a))
    int max = H40 ? 80 : 64, n = frame->nspr, k = 0, g = frame->ngroups, was = from, same = g && frame->group[g - 1].to == from;
    spr_t *old = &frame->spr[n], *add = old, *s = add; if (same || g == MAXGROUP) { was = frame->group[g - 1].from; while (old > frame->spr && old[-1].group == g - 1) old--; }
    spr_t *next = old;
    for (int c = 0; c < max; c++) {
        u32 e = V->satcache[k], w2, w3;
        w2 = VR16(sat_base + k * 8 + 4); w3 = VR16(sat_base + k * 8 + 6);
        s->y = (int)(e >> 16 & 0x1ff) - 128; s->x = (int)(w3 & 0x1ff) - 128;    // x = -128 masks, see the renderer
        s->w = (e >> 10 & 3) + 1; s->h = (e >> 8 & 3) + 1; s->attr = w2;
        if (frame->interlace) { int y = V->odd + 256 - (int)(e >> 16 & 0x3ff); s->y = -(y >> 1); s->attr = (w2 & 0xfbff) | ((y ^ w2 >> 12) & 1) << 10; }
        if (same && ON_LINES(s, was, from)) {
            if (next < add && next->y == s->y && next->x == s->x && next->attr == s->attr && next->w == s->w && next->h == s->h) next++; else same = 0;
        }
        s += ON_LINES(s, was, to); k = e & 0x7f; if (!k || k >= max) break;
    }
    spr_t *end = s, *o = add;
    if (same && next == add) { g--; o = old; from = was; }
    else if (g == MAXGROUP) { g--; o = old; from = was; }                   // too many: the last ones become one
    if (g == frame->ngroups) frame->group[frame->ngroups++].from = from;
    frame->group[g].to = to;
    for (s = add; s < end && o < &frame->spr[MAXSPR]; s++) if (ON_LINES(s, from, to)) { *o = *s; o++->group = g; }
    frame->nspr = o - frame->spr;
}
// From the last line that has its sprites noted to this one. They are looked up while the line before is shown, so
// there are none on the first line after the display was off.
static void sprites(int to) {
    #define ON(l) (frame->line[l].flags & LF_ON)
    int l = V->spr_done; if (l >= to) return; V->spr_done = to;
    for (;;) {
        while (l < to && !ON(l)) l++;
        if (l == to) return;
        int from = l && !ON(l - 1) ? l + 1 : l; while (l < to && ON(l)) l++;
        if (from < l) sprite_list(from, l);
    }
}
// The chip marks in its status when a line had more sprites than it shows, and when two of them had a dot in the same
// place; reading the status takes both marks away. Hardly a game asks for them, so they are looked up only where the
// program does: marks() has those of the lines since the last time.
enum { MARK_HIT = 0x20, MARK_MANY = 0x40 };
// Which of them does the program ask for, right after the instruction before pc has read the status?
static __attribute__((cold, noinline)) u32 asks_here(u32 pc) {
    u32 m = 0, at = md_code(pc - 2); if (md_code(pc - 4) != 0xc0 || (at & ~1) != 4) return 0;
    if (md_code(pc - 8) == 0x839) return at & 1 ? 1u << (md_code(pc - 6) & 7) & 0x60 : 0;                      // btst #n,$c00005
    u32 d = md_code(pc - 6); if ((d & 0xf1ff) != 0x3039 && (d & 0xf1ff) != 0x1039) return 0;                   // move $c00004,Dn
    d = d >> 9 & 7; for (int k = 0; k < 10; k += 2) {
        u32 op = md_code(pc + k), v = md_code(pc + k + 2);
        if (op == (0x800 | d)) m |= 1u << (v & 31);                                                            // btst #n,Dn
        else if ((op == (0x200 | d) || op == (0x240 | d)) && !(v & 0xff & ~0x60)) m |= v;                      // andi #n,Dn
    }
    return m & 0x60;
}
// And if the status goes on from Dn to memory: is it looked at there at once? (A section of its own: asks_here has its place among
// the functions of src/hot.txt, and should not push them on.)
__attribute__((noinline, section(".text.asks"))) u32 vdp_asks(u32 pc) {
    u32 d = md_code(pc - 6), to = md_code(pc), ea = (to >> 3 & 56) | (to >> 9 & 7), n = d >> 9 & 7;
    if (((d & 0xf1ff) != 0x3039 && (d & 0xf1ff) != 0x1039) || md_code(pc - 4) != 0xc0 || md_code(pc - 2) >> 1 != 2 || ((to & 0xf03f) != (0x3000 | n) && (to & 0xf03f) != (0x1000 | n)) || ea < 16) return asks_here(pc);
    u32 q = pc + (ea == 57 ? 6 : ea == 56 || ea >> 3 == 5 ? 4 : 2), op = md_code(q), v = md_code(q + 2);
    if ((op == (0x200 | ea) || op == (0x240 | ea)) && v & 0x60) return v & 0x60;                               // andi #n,(memory)
    return (op & 0xc1ff) == ea && op >> 12 && v == md_code(pc + 2) ? 0x60 : 0;                                 // move (memory),Dn
}
// does this line, with its sprites in this group, have two dots in one place?
static __attribute__((cold, noinline)) int hit(int l, int g) {
    u32 have[20]; memset(have, 0, sizeof have); int w = H40 ? 320 : 256, count = 0, dots = 0, seen = 0, tall = frame->interlace;     // (as in render_ref.c)
    for (const spr_t *s = frame->spr, *e = s + frame->nspr; s < e; s++) {
        int y = l - s->y, h = s->h * 8; if (s->group != g || y < 0 || y >= h) continue;
        if (count++ >= w / 16) break;
        if (s->x == -128) { if (seen) break; dots += s->w * 8; continue; }
        seen = 1; if (s->attr & 0x1000) y = h - 1 - y;
        for (int c = 0; c < s->w; c++) {
            if (dots >= w) return 0;
            dots += 8; u32 cell = s->attr + c * s->h + (y >> 3), a = tall ? (cell & 0x3ff) * 64 + ((y & 7) * 2 + (cell >> 10 & 1)) * 4 : (cell & 0x7ff) * 32 + (y & 7) * 4;
            for (int k = 0; k < 8; k++) {
                int x = s->x + (s->attr & 0x800 ? s->w - 1 - c : c) * 8 + (s->attr & 0x800 ? 7 - k : k); if (x < 0 || x >= w || !(vram[a + (k >> 1)] & (k & 1 ? 15 : 240))) continue;
                if (have[x >> 5] >> (x & 31) & 1) return 1;
                have[x >> 5] |= 1u << (x & 31);
            }
        }
        if (dots >= w) break;
    }
    return 0;
}
static __attribute__((cold, noinline)) void marks(int to, u32 want) {
    int from = V->marked; if (from >= to) return; V->marked = to;
    for (int g = 0; g < frame->ngroups; g++) {
        int a = frame->group[g].from, b = frame->group[g].to; if (a < from) a = from; if (b > to) b = to; if (a >= b) continue;
        s8 many[MAXH + 1]; u8 meet[MAXH]; memset(many + a, 0, b - a + 1); memset(meet + a, 0, b - a);
        for (const spr_t *s = frame->spr, *e = s + frame->nspr; s < e; s++) {
            int y0 = s->y, y1 = y0 + s->h * 8; if (y0 < a) y0 = a; if (y1 > b) y1 = b; if (s->group != g || y0 >= y1) continue;
            many[y0]++; many[y1]--; if (!(want & MARK_HIT)) continue;
            for (const spr_t *o = s + 1; o < e; o++) if (o->group == g && o->x < s->x + s->w * 8 && s->x < o->x + o->w * 8 && o->y < y1 && o->y + o->h * 8 > y0)
                for (int y = o->y < y0 ? y0 : o->y; y < y1 && y < o->y + o->h * 8; y++) meet[y] = 1;
        }
        for (int l = a, n = 0; l < b; l++) if ((n += many[l]) > (H40 ? 20 : 16)) { V->marks |= MARK_MANY; break; }
        if (want & MARK_HIT) for (int l = a; l < b && !(V->marks & MARK_HIT); l++) if (meet[l] && hit(l, g)) V->marks |= MARK_HIT;
    }
}
void vdp_frame_end(void) { vdp_catch_up(frame->height); in_display = 0; sprites(frame->height); if (V->marks_asked) marks(frame->height, V->marks_asked); V->marked = 0; V->odd = R(12) & 2 ? !V->odd : 0; }

// Lines that a change comes too late for are noted before it. The chip reads the scroll of a line while the line before is
// shown (S_VS and S_HS: from there on a write is for the line after the next). Registers and colours change at once, 8 clocks
// a pixel; here the whole line changes, if at least half of it would.
enum { S_VS = MCLK_LINE - 2526, S_HS = MCLK_LINE - 2806, S_NOW = MCLK_LINE - (3326 + 1280) };
static inline void before_change(int s) { if (in_display) { int t = now_mclk() + s; if (t >= 0) vdp_catch_up(t / MCLK_LINE + 1); } }

static __attribute__((noinline)) void sprites_before(void) {
    int t = now_mclk() + S_HS; if (t < 0) return; int l = t / MCLK_LINE + 1; if (l > frame->height) l = frame->height;
    vdp_catch_up(l); sprites(l);
}
static void sat_write(u32 a) {      // keep the chip's own copy of y, size, link
    u32 o = a - sat_base, k = o >> 3; if (k < 80 && !(o & 4)) V->satcache[k] = (u32)VR16(sat_base + k * 8) << 16 | VR16(sat_base + k * 8 + 2);
}
// The RSP keeps a copy of the video memory: note what changes (DIRTY in md.h), and let it finish copying before that.
#ifdef N64
extern u8 copying; void draw_sync(void);
#define TOUCH() do { if (__builtin_expect(copying, 0)) draw_sync(); } while (0)
#else
#define TOUCH()
#endif
// Whole cache lines are claimed without reading them from memory first.
static void vram_set(u32 a, u8 b, u32 n) {
    u64 v = b * 0x0101010101010101ull; for (; n && a & 15; n--) vram[a++] = b;
    for (; n >= 16; n -= 16, a += 16) { u64 *d = (u64 *)(vram + a); CLAIM(d); d[0] = v; d[1] = v; }
    for (; n; n--) vram[a++] = b;
}
static void vram_copy(u32 a, const u8 *p, u32 n) {
#ifdef N64
    if (!(((u32)p ^ a) & 7)) {
        for (; n && a & 15; n -= 2, a += 2, p += 2) *(u16 *)(vram + a) = *(u16 *)p;
        for (; n >= 16; n -= 16, a += 16, p += 16) { u64 *d = (u64 *)(vram + a), x = ((u64 *)p)[0], y = ((u64 *)p)[1]; CLAIM(d); d[0] = x; d[1] = y; }
    } else {                    // a source at another place in its 8 bytes: read with ldl and ldr
        typedef struct { u64 v; } __attribute__((packed)) any64;
        for (; n && a & 15; n -= 2, a += 2, p += 2) *(u16 *)(vram + a) = *(u16 *)p;
        for (; n >= 16; n -= 16, a += 16, p += 16) { u64 *d = (u64 *)(vram + a), x = ((any64 *)p)[0].v, y = ((any64 *)p)[1].v; CLAIM(d); d[0] = x; d[1] = y; }
    }
    for (; n; n -= 2, a += 2, p += 2) *(u16 *)(vram + a) = *(u16 *)p;
#else
    memcpy(vram + a, p, n);
#endif
}
static void dirty(u32 a, u32 n) { if (n) for (u32 k = a >> 10; k <= (a + n - 1) >> 10; k++) DIRTY(k << 10); }
static inline void vram_w16(u32 a, u32 v) {
    if (a & 1) v = (v >> 8 | v << 8) & 0xffff;
    a &= 0xfffe;
    if (in_display && a - hs_base < 1024) before_change(S_HS);
    if (in_display && a - sat_base < 640 && VR16(a) != v) sprites_before();
    TOUCH(); DIRTY(a); VW16(a, v); if (a - sat_base < 640) sat_write(a);
}
static __attribute__((noinline)) void color(int i, u32 v) {
    V->cram[i] = v; if (!in_display) return;
    before_change(S_NOW); int n = frame->nchanges; if (n == MAXCHANGE) return; if (!n) TOUCH();       // (the RSP may still be reading the last picture's)
    frame->change[n] = (V->pal_dirty ? 0 : CHANGE_NEW) | CHANGE(i, v); V->pal_dirty = 1; frame->nchanges = n + 1;
}
static inline void queue_write(void) { if (in_display && R(1) & 0x40) queue_put(H40 != 0, (V->code & 15) == 1); }
static void data_w(u32 v) {
    switch (V->code & 15) {
    case 1: vram_w16(V->addr, v); break;
    case 3: { int i = V->addr >> 1 & 63; v &= 0xeee; if (V->cram[i] != v) color(i, v); break; }
    case 5: { int i = V->addr >> 1 & 63; if (i < 40 && V->vsram[i] != (v & 0x7ff)) { before_change(S_VS); V->vsram[i] = v & 0x7ff; cols_new = 1; } break; }
    }
    V->addr += R(15);
}
static u32 data_r(void) {
    u32 v = 0;
    switch (V->code & 15) {
    case 0: v = VR16(V->addr & 0xfffe); break;
    case 4: { int i = V->addr >> 1 & 63; v = i < 40 ? V->vsram[i] : V->vsram[0]; break; }
    case 8: v = V->cram[V->addr >> 1 & 63]; break;
    }
    V->addr += R(15); V->pending = 0; return v;
}



// master clocks for n bytes moved from now on: fast in the blank, slow as soon as the picture begins
static u32 dma_time(u32 n, int kind) {
    static const u8 rate[2][2] = {{ 16, 18 }, { 166, 204 }}; int off = !(R(1) & 0x40);
    u32 t0 = now_mclk(), t = t0; if (kind == 2) n *= 2;
    for (;;) {
        u32 l = t / MCLK_LINE, f = l / LINES * LINES; l -= f; int blank = off || (l >= (u32)frame->height && l < LINES - 1);
        u32 per = rate[blank][H40 != 0], end = (f + (blank ? LINES - 1 : l < LINES - 1 ? frame->height : LINES + frame->height)) * MCLK_LINE;
        u32 need = (u64)n * MCLK_LINE / per; if (off || t + need <= end) return t + need - t0;
        n -= (u64)(end - t) * per / MCLK_LINE; t = end;
    }
}
// every other word, or down a column of cells: returns how many were done before the address starts again at 0
static __attribute__((noinline)) u32 dma_steps(const u8 *p, u32 run, u32 inc) {
    u32 a = V->addr, m = (0x10000 - a + inc - 1) / inc; if (run > m) run = m;
    u32 all = run * inc; if (all > 0x10000 - a) all = 0x10000 - a;
    if (in_display && a < hs_base + 1024 && a + all > hs_base) before_change(S_HS);
    if (in_display && a < sat_base + 640 && a + all > sat_base) sprites_before();
    TOUCH(); dirty(a, all); u8 *to = vram + a; u32 n = run;
#ifdef N64
    // A line of the cache for each word would be read and written back for two bytes: past the cache, then. (Racing games turn
    // a picture on its side like that, thousands of words of it.)
    if (inc >= 16 && !(inc & 15)) {
        u8 *line = (u8 *)((u32)to & ~15);
        #define PAST(at) (*(volatile u16 *)((u32)(at) | 0x20000000))
        #define LEAVE(at) asm volatile("cache 0x15, 0(%0)" :: "r"(at))
        for (; n >= 4; n -= 4, p += 8, to += inc * 4, line += inc * 4) {
            u64 v = ((struct { u64 v; } __attribute__((packed)) *)p)->v; LEAVE(line); LEAVE(line + inc); LEAVE(line + inc * 2); LEAVE(line + inc * 3);
            PAST(to) = v >> 48; PAST(to + inc) = v >> 32; PAST(to + inc * 2) = v >> 16; PAST(to + inc * 3) = v;
        }
        for (; n; n--, p += 2, to += inc, line += inc) { LEAVE(line); PAST(to) = *(u16 *)p; }
    }
#endif
    for (; n >= 4; n -= 4, p += 8, to += inc * 4) {
        u16 a = ((u16 *)p)[0], b = ((u16 *)p)[1], c = ((u16 *)p)[2], d = ((u16 *)p)[3];
        *(u16 *)to = a; *(u16 *)(to + inc) = b; *(u16 *)(to + inc * 2) = c; *(u16 *)(to + inc * 3) = d;
    }
    for (; n; n--, p += 2, to += inc) *(u16 *)to = *(u16 *)p;
    if (a < sat_base + 640 && a + all > sat_base) for (u32 k = 0; k < 80; k++) sat_write(sat_base + k * 8);
    V->addr += run * inc; return run;
}
// for mid.c: a copy of n words to memory tgt, or a fill of n bytes (tgt 0), begins at t
static __attribute__((noinline, section(".text.asks"))) void at_pace(u32 t, u32 n, u32 tgt) {
    if (!tgt && (!in_display || (V->code & 15) != 1 || R(15) != 1)) return;        // (a fill that isn't in one piece writes at its start)
    mid_t = t + 1; mid_from = V->addr; if (in_display && (!tgt || (tgt == 1 && R(15) == 2))) mid_run(t, mid_from, n << tgt, R(1) & 0x40 ? H40 ? 18 : 16 : H40 ? 204 : 166);
}
static void dma_68k(void) {
    u32 len = R(19) | R(20) << 8, src = (R(21) | R(22) << 8 | (R(23) & 0x7f) << 16) << 1, inc = R(15); if (!len) len = 0x10000;
    u32 n = len, tgt = V->code & 15; const u8 *p = 0;
    u32 t0 = now_mclk(), took = dma_time(tgt == 1 ? len * 2 : len, 0); z80_sync(t0); md.dma_until = t0 + took; cpu68k.cycles -= TO_68K(took); at_pace(t0, len, tgt);
    if (md.sram_light && src >> 19 == md.sram_start >> 19) sram_settle();
    // the source counter wraps in 128 KB
    while (n) {
        u32 run = (0x20000 - (src & 0x1ffff)) >> 1; if (run > n) run = n;
        if (src >= 0xe00000) { u32 o = src & 0xffff; p = md.ram + o; if (run > (0x10000 - o) >> 1) run = (0x10000 - o) >> 1; }
        else if (src < 0x400000 && md.win[src >> 19]) { u32 o = src & 0x7ffff; p = md.win[src >> 19] + o; if (run > (0x80000 - o) >> 1) run = (0x80000 - o) >> 1; }
        else p = own_source(src);
        if (p && tgt == 1 && inc == 2 && !(V->addr & 1)) {
            u32 a = V->addr; if (run > (0x10000 - a) >> 1) run = (0x10000 - a) >> 1;
            if (in_display && a < hs_base + 1024 && a + run * 2 > hs_base) before_change(S_HS);
            if (in_display && a < sat_base + 640 && a + run * 2 > sat_base) sprites_before();
            TOUCH(); dirty(a, run * 2); vram_copy(a, p, run * 2);
            if (a < sat_base + 640 && a + run * 2 > sat_base) for (u32 k = 0; k < 80; k++) sat_write(sat_base + k * 8);
            V->addr += run * 2;
        } else if (p && tgt == 1 && inc && !(inc & 1) && !(V->addr & 1)) run = dma_steps(p, run, inc);
        else for (u32 i = 0; i < run; i++) data_w(p ? p[i * 2] << 8 | p[i * 2 + 1] : 0xffff);
        n -= run; src = (src & 0xfe0000) | ((src + run * 2) & 0x1ffff);
    }
    mid_t = 0; src >>= 1; R(21) = src; R(22) = src >> 8; R(19) = R(20) = 0;
}
// does a fill or copy reach these bytes?
static int fills(u32 at, u32 n, u32 len, u32 inc) { u32 a = V->addr, e = a + len * inc; return (a < at + n && e > at) || e > at + 0x10000; }
static void dma_fill(u32 v) {
    u32 len = R(19) | R(20) << 8, inc = R(15); if (!len) len = 0x10000;
    V->fill = 0; V->dma_end = now_mclk() + dma_time(len, 1);
    at_pace(now_mclk(), len, 0);
    data_w(v);
    if ((V->code & 15) == 1) {
        u8 b = v >> 8; before_change(S_HS); if (in_display && fills(sat_base, 640, len, inc)) sprites_before(); TOUCH();
        if (inc == 1 && len > 32) for (; len >= 2; ) {      // byte after byte
            if (V->addr & 1) { DIRTY(V->addr); vram[V->addr ^ 1] = b; if ((u32)(V->addr - sat_base) < 640) sat_write(V->addr & 0xfffe); V->addr++; len--; continue; }
            u32 a = V->addr, n = len & ~1; if (n > 0x10000 - a) n = 0x10000 - a;
            dirty(a, n); vram_set(a, b, n); V->addr += n; len -= n;
            if (a < sat_base + 640 && a + n > sat_base) for (u32 k = 0; k < 80; k++) sat_write(sat_base + k * 8);
        }
        for (u32 i = 0; i < len; i++) { DIRTY(V->addr); vram[V->addr ^ 1] = b; if ((u32)(V->addr - sat_base) < 640) sat_write(V->addr & 0xfffe); V->addr += inc; }
    } else for (u32 i = 0; i < len; i++) data_w(v);
    mid_t = 0; R(19) = R(20) = 0;
}
static void dma_copy(void) {
    u32 len = R(19) | R(20) << 8, src = R(21) | R(22) << 8, inc = R(15); if (!len) len = 0x10000;
    V->dma_end = now_mclk() + dma_time(len, 2); before_change(S_HS); if (in_display && fills(sat_base, 640, len, inc)) sprites_before(); TOUCH();
    for (u32 i = 0; i < len; i++) { DIRTY(V->addr); vram[V->addr ^ 1] = vram[(src & 0xffff) ^ 1]; if ((u32)(V->addr - sat_base) < 640) sat_write(V->addr & 0xfffe); src++; V->addr += inc; }
    R(19) = R(20) = 0;
}
int vdp_irq(void) { return V->vint && R(1) & 0x20 ? 6 : V->hint && R(0) & 0x10 ? 4 : 0; }
static u8 both;            // two words in one instruction
static void reg0_changed(u32 old, u32 v);
// end this stretch so that an interrupt or a new line counter is seen
static void stop_here(void) { if (cpu68k.cycles > 0) { md.held += cpu68k.cycles; cpu68k.cycles = 0; WAITED(); } }
static void irq_changed(void) {
    int l = vdp_irq(); if (l > (int)cpu68k.irq && !both) md.irq_late = l;
    cpu68k.irq = l;
    stop_here();
}
static void reg_w(int r, u32 v) {
    if (r >= 24 || R(r) == v) return;
    if (md_wide.on && (r == 10 || (r < 2 && (R(r) ^ v) & (r ? 0x20 : 0x10)))) { md_settle(); stop_here(); }
    if (r < 19 && r != 15 && r != 10) before_change(S_NOW);
    if (r == 5 && in_display) sprites_before();
    if (r > 10 && !(R(1) & 4)) return;       // out of reach in the Master System's mode
    u8 old = R(r); R(r) = v; if (r < 19 && r != 15 && r != 10) V->line_dirty = 1;
    switch (r) {
    case 0: if ((old ^ v) & 0x12) reg0_changed(old, v); break;
    case 1: if ((old ^ v) & 0x20) irq_changed(); break;
    case 12: V->set_dirty = 1; bases(); if (V->line_done == 0) frame->h40 = H40; break;
    case 2: case 3: case 4: case 16: V->set_dirty = 1; break;
    case 5: case 13: bases(); break;
    }
}
static void ctrl_w(u32 v) {
    if (!V->pending) {
        if ((v & 0xc000) == 0x8000) { reg_w(v >> 8 & 31, v & 0xff); V->code &= 0x3c; return; }
        V->pending = 1; V->addr = (V->addr & 0xc000) | (v & 0x3fff); V->code = (V->code & 0x3c) | v >> 14; return;
    }
    V->pending = 0; V->addr = (V->addr & 0x3fff) | (v & 3) << 14; V->code = (V->code & 3) | (v >> 2 & 0x3c);
    if (V->code & 0x20 && R(1) & 0x10) {
        switch (R(23) >> 6) { case 0: case 1: dma_68k(); break; case 2: V->fill = 1; break; default: dma_copy(); }
    }
}
// both halves at once
void vdp_write32(u32 a, u32 v) {
    if (a & 4) {
        if (!V->pending && v >> 30 != 2 && !(v & 0x80)) { V->addr = (v >> 16 & 0x3fff) | (v & 3) << 14; V->code = v >> 30 | (v >> 2 & 0x3c); return; }
        both = 1; ctrl_w(v >> 16); ctrl_w(v & 0xffff); both = 0; return;
    }
    V->pending = 0; if (V->fill) { dma_fill(v >> 16); data_w(v & 0xffff); return; }
    queue_write(); data_w(v >> 16); queue_write(); data_w(v & 0xffff);
}
#ifdef N64
// Rows of writes from the translated code (row_of in jit.c). Each comes at its own time: cpu68k.cycles goes along.
#include "jit.h"
static __attribute__((noinline)) const u16 *row_colours(const u16 *s, int n, int per, u32 clocks) {
    // the same as queue_write() and color() for each, as long as they are for a line that has been noted up to the one before
    s32 cycles = cpu68k.cycles; u32 base = md.slice_end - md.held, a = V->addr, inc = R(15), fresh = V->pal_dirty ? 0 : CHANGE_NEW, on = R(1) & 0x40;
    u32 end = V->line_done * MCLK_LINE - S_NOW, last = queue[(queue_at + 3) & 3], line = queue_line; int at = queue_at, k = queue_slot, wide = H40, room = MAXCHANGE - 8 - frame->nchanges;
    u16 *note = &frame->change[frame->nchanges], *first = note; if (!V->line_done || end > queue_end) return s;
    if (n > room) return s;
    if (wide != queue_wide) k = -1;
    for (int c = per; n--; ) {
        u32 t = TO_MCLK(base - cycles);
        if (on) {
            u32 q = queue[at], w = 0; if (q > t) { w = TO_68K(q - t) + 1; t += TO_MCLK(w); }
            if (t + 30 >= end) break;
            cycles -= w; if (last < t) last = t;
            k++; while (last - line >= MCLK_LINE) { line += MCLK_LINE; k -= wide ? 18 : 16; }
            if (k < 0) k = 0;
            const u16 *p = &slots[wide][k]; u32 x = last - line; while (x >= *p) p++, k++;
            queue[at] = last = line + *p; at = (at + 1) & 3;
        } else if (t >= end) break;
        u32 i = a >> 1 & 63, v = *s++ & 0xeee; a += inc; if (V->cram[i] != v) { V->cram[i] = v; FRESH(note); *note++ = fresh | CHANGE(i, v); fresh = 0; }
        if (!--c) c = per, cycles -= clocks;
    }
    if (on) queue_at = at, queue_slot = k, queue_line = line, queue_wide = wide;
    if (note != first) frame->nchanges += note - first, V->pal_dirty = 1;
    cpu68k.cycles = cycles; V->addr = a; return s;
}
int jit_row_c(u32 d) {
    u32 *from = &cpu68k.r[8 + (d & 7)], a = *from & 0xffffff, n = d >> 6 & 63, per = 1 + (d >> 12 & 1), clocks = d >> 16, words = n * per; const u16 *s, *e;
    s32 all = n * clocks; if (V->fill || a & 1 || !(V->code & 1) || cpu68k.cycles < all) return 0;       // (the clocks run out on the way: the stop is at a single one)
    if (a >= 0xe00000) { if ((a & 0xffff) + words * 2 > 0x10000) return 0; s = (const u16 *)(jit_ram + (a & 0xffff)); }
    else if (a >= 0x400000 || (a & 0x7ffff) + words * 2 > 0x80000 || !(s = (const u16 *)jit_window_at(a))) return 0;
    V->pending = 0; e = s + words;
    if (!in_display && (V->code & 15) == 1 && !(V->addr & 1) && !(R(15) & 1) && (u32)(V->addr + words * R(15)) <= 0x10000
        && (V->addr >= sat_base + 640 || V->addr + words * R(15) <= sat_base)) {
        u32 o = V->addr, inc = R(15); TOUCH(); for (; s < e; o += inc) { DIRTY(o); VW16(o, *s++); }
        V->addr = o; *from += words * 2; return 1;
    }
    for (u32 c = per; s < e; ) {
        if (c == per && in_display && (V->code & 15) == 3) {
            const u16 *q = row_colours(s, e - s, per, clocks); c = per - ((q - s) & (per - 1)); s = q; if (s == e) break;
        }
        queue_write(); data_w(*s++); if (!--c) c = per, cpu68k.cycles -= clocks;
    }
    if (jit_x[8] == (u32)fast_late) jit_x[8] = jit_x[10];       // (it goes on in the middle of the stretch)
    cpu68k.cycles += all; *from += words * 2; return 1;
}
#endif
static u32 hv_held;
static __attribute__((noinline, section(".text.asks"))) void reg0_changed(u32 old, u32 v) { if (v & ~old & 2) hv_held = hv_at(now_mclk()); if ((old ^ v) & 0x10) irq_changed(); }      // bit 1: the counters stand still
static u32 hv(void) { return R(0) & 2 ? hv_held : hv_at(now_mclk()); }
static __attribute__((cold, noinline)) u32 ask_marks(u32 want) {
    V->marks_asked |= want; if (in_display) { sprites_before(); marks(V->spr_done, want); }
    return V->marks & want;
}
static __attribute__((noinline, section(".text.asks"))) u32 ask(void) { u32 want = vdp_asks(cpu68k.pc & 0xffffff); return want ? ask_marks(want) : 0; }
// Words wait in the queue, or it is full. A loop that only waits as long as it is full gets "not full": the next word waits just as long
// by itself, and Mortal Kombat II asks after each of thousands. (In translated code compile() sees to that.)
static __attribute__((noinline, section(".text.asks"))) int full_loop(u32 pc) {
    u32 n = 0, op = md_code(pc); if ((op & 0xfff8) == 0x800 && (md_code(pc + 2) & 31) == 8) n = 4;             // move status,Dn; btst #8,Dn
    else if (((md_code(pc - 6) & 0xfff8) != 0x828 || md_code(pc - 4) & 7) && (md_code(pc - 8) != 0x839 || md_code(pc - 6) & 7) && ((md_code(pc - 4) & 0xfff8) != 0x810 || md_code(pc - 2) & 7)) return 0;       // btst #0,status
    op = md_code(pc + n); s32 to = (s32)n + 2 + (s8)op; return op >> 8 == 0x66 && to < 0 && to >= -8;          // bne back
}
static __attribute__((noinline, section(".text.asks"))) u32 queue_full(u32 s) { return s ^ (full_loop(cpu68k.pc & 0xffffff) ? 0x200 : 0x300); }
static __attribute__((noinline)) u32 queued(u32 s) {        // (small, as it has the last free place in src/hot.txt)
    u32 t = TO_MCLK(md.slice_end - md.held - cpu68k.cycles); if (queue[(queue_at + 3) & 3] <= t) return s; if (queue[queue_at] <= t) return s ^ 0x200;
#ifdef N64
    if (!md.stepping) return s ^ 0x300;
#endif
    return queue_full(s);
}
// it is full until the oldest leaves, and not empty until the newest does
static __attribute__((noinline)) u32 queue_next(u32 mask, u32 t, u32 n) {
    u32 q = queue[queue_at]; if (!(mask & 0x100) || q <= t) { q = queue[(queue_at + 3) & 3]; if (!(mask & 0x200) || q <= t) return n; }
    return q - t < n ? q - t : n;
}
static u32 status(void) {
    u32 t = now_mclk(), l = (t + MCLK_LINE - X_COUNT) / MCLK_LINE, x = t % MCLK_LINE, s = 0x3600;
    // (a read takes until the end of its instruction: the last one before the interrupt sees its flag already, and Tyrants waits for just that)
    if (V->vint || queue_end - t - 1 < TO_MCLK(12)) s |= 0x80;
    if (((int)l >= frame->height && l < LINES - 1) || !(R(1) & 0x40)) s |= 8;
    if (x < X_BLANK_END || x >= X_BLANK) s |= 4;                               // horizontal blank
    if (t < V->dma_end) s |= 2;
    if (V->odd) s |= 0x10;
#ifdef N64
    if (md.stepping == 1) s |= ask();           // (the translator leaves those reads to the interpreter)
#else
    if (md.stepping != 2) s |= ask();
#endif
    V->marks = V->pending = 0; s |= md.pal_tv; if (!in_display) return s;
    V->marked = l; return queued(s);
}
// master clocks until one of these status bits can change, counted from a time that long ago
u32 vdp_wait(u32 mask, u32 ago) {
    u32 t = now_mclk() - ago, n = LINES * MCLK_LINE, l = (t + MCLK_LINE - X_COUNT) / MCLK_LINE; if (t >= n) return 0;
#define COUNTS(l) ((l) * MCLK_LINE - (MCLK_LINE - X_COUNT))        // when the line counter steps to this
    u32 last = HV_LAST, back = HV_BACK, w = mask & 0x10000 ? mask & 0xff : mask >> 8 & 0xff, to = LINES;       // to: the next line that has the number w
    if (mask & 0x50000) { if (w + back > l && w + back > last && w + back < to) to = w + back; if (w + 256 > l && w + 256 <= last) to = w + 256; if (w > l && w <= last) to = w; }
    if (mask & 0x30000) {                                           // the line counter: until the next line, or a given one
        if (!(mask & 0x10000)) to = l + 1;
        return COUNTS(to) > t ? COUNTS(to) - t : 0;
    }
    if (mask & 0x40000) {                                           // both counters against a number: until the line that has it, or one where they jump
        if (((l > last ? l - back : l) & 0xff) == w) return 0;
        if (l < 256 && last >= 256 && to > 256) to = 256; if (l <= last && to > last + 1) to = last + 1;
        return COUNTS(to) > t ? COUNTS(to) - t : 0;
    }
    n -= t;
    if (mask & 4) { u32 x = t % MCLK_LINE, h = x < X_BLANK_END ? X_BLANK_END - x : x < X_BLANK ? X_BLANK - x : MCLK_LINE + X_BLANK_END - x; if (h < n) n = h; }
    u32 v = frame->height; if (l < v) { if (COUNTS(v) - t < n) n = COUNTS(v) - t; } else if (l < LINES - 1 && COUNTS(LINES - 1) - t < n) n = COUNTS(LINES - 1) - t;
    if (mask & 0x300 && in_display) n = queue_next(mask, t, n);
    if (mask & 2 && t < V->dma_end && V->dma_end - t < n) n = V->dma_end - t;
    return n;
}
u32 vdp_read(u32 a) {
    switch (a & 0x1c) { case 0: return data_r(); case 4: return status(); case 8: case 12: return hv(); }
    return 0xffff;
}
void vdp_write(u32 a, u32 v) {
    switch (a & 0x1c) {
    case 0: V->pending = 0; if (V->fill) dma_fill(v); else { queue_write(); data_w(v); } return;
    case 4: ctrl_w(v); return;
    case 16: case 20: psg_write(now_mclk(), v & 0xff); return;
    }
}

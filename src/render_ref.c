// Draws a noted frame in plain C, pixel by pixel: the yardstick for the RSP's drawing.
#include <string.h>
#include "md.h"
#include "render.h"
#define VR16(a) (vram[a] << 8 | vram[(a) + 1])
static int tall;                             // patterns of 16 lines, see md.h
static u8 pix(u32 cell, int x, int y) {      // cell: attribute word of a name table
    if (cell & 0x800) x = 7 - x; if (cell & 0x1000) y = 7 - y;
    u32 a = (tall ? (cell & 0x3ff) * 64 + (y * 2 + (cell >> 10 & 1)) * 4 : (cell & 0x7ff) * 32 + y * 4) + (x >> 1); int c = x & 1 ? vram[a] & 15 : vram[a] >> 4;
    return (cell >> 8 & 0x80) | (c ? 0x40 | (cell >> 9 & 0x30) | c : 0);
}
static u32 name(u32 cell, u32 lower) { return tall ? (cell & 0xfbff) | ((cell >> 12 ^ lower) & 1) << 10 : cell; }
static u8 plane(const planes_t *p, u32 nt, u32 x, u32 y) {
    u32 cx = x >> 3 & p->wmask, cy = y >> 3 & p->hmask; return pix(name(VR16((nt + ((cy << p->wsh) + cx) * 2) & 0xfffe), y >> 15), x & 7, y & 7);
}
void frame_palettes(const frame_t *f, u16 (*out)[64]) {
    int k = 0, at = 0; for (int p = 0; p < f->npals; p++) { memcpy(out[p], p ? out[p - 1] : f->pal0, 128); for (int c; k < f->nchanges; k++) { c = f->change[k]; if (c & CHANGE_NEW && at++ == p) { at--; break; } out[p][CHANGE_I(c)] = CHANGE_V(c); } }
}
// a number for all colours of a picture, to compare builds with
u32 frame_colours(const frame_t *f) {
    u32 h = 2166136261u; for (int k = 0; k < 64; k++) h = (h ^ f->pal0[k]) * 16777619u; for (int k = 0, p = 0; k < f->nchanges; k++) { int c = f->change[k]; p += c >> 15; h = (h ^ (p << 24 | CHANGE_I(c) << 16 | CHANGE_V(c))) * 16777619u; }
    for (int l = 0; l < f->height; l++) h = (h ^ (f->line[l].pal << 8 | f->line[l].bg)) * 16777619u; return h;
}
// Columns begin where a pair of cells does; what is left of the first one has a height of its own.
static u32 col_scroll(const frame_t *f, const line_t *t, int x, u32 hs, int b) {
    const u16 *v = f->cols[t->cols]; x -= -hs & 15; return x < 0 ? (t->flags & LF_H40 ? v[38] & v[39] : 0) : v[(x >> 4) * 2 + b];
}
static void lines(const frame_t *f, u8 *out, int stride, int l, int to) {
    tall = f->interlace; out += l * stride;
    for (; l < to; l++, out += stride) {
        const line_t *t = &f->line[l]; const planes_t *p = &f->set[t->set]; int w = t->flags & LF_H40 ? 320 : 256;
        memset(out, 0, 320); if (!(t->flags & LF_ON)) continue;
        u8 spr[320]; memset(spr, 0, sizeof spr);
        int count = 0, dots = 0, seen = 0, maxn = w == 320 ? 20 : 16;
        for (int i = 0; i < f->nspr; i++) {
            const spr_t *s = &f->spr[i]; int y = l - s->y, h = s->h * 8; if (y < 0 || y >= h || l < f->group[s->group].from || l >= f->group[s->group].to) continue;
            if (count++ >= maxn) break;
            if (s->x == -128) { if (seen) break; dots += s->w * 8; continue; }
            seen = 1; if (s->attr & 0x1000) y = h - 1 - y;
            for (int c = 0; c < s->w; c++) {
                if (dots >= w) break; dots += 8;
                u32 cell = ((s->attr + c * s->h + (y >> 3)) & 0x7ff) | (s->attr & 0xe800);
                for (int k = 0; k < 8; k++) { int x = s->x + (s->attr & 0x800 ? s->w - 1 - c : c) * 8 + k; if (x >= 0 && x < w && !(spr[x] & 0x40)) spr[x] = pix(cell, k, y & 7); }
            }
            if (dots >= w) break;
        }
        for (int x = 0; x < w; x++) {
            u32 ya = t->vs_a, yb = t->vs_b; if (t->flags & LF_COLS) { ya = col_scroll(f, t, x, t->hs_a, 0) + l; yb = col_scroll(f, t, x, t->hs_b, 1) + l; }
            u8 b = plane(p, p->nt_b, x + t->hs_b, yb), a, s = spr[x], o;
            if (x >> 3 >= t->win0 && x >> 3 < t->win1) a = pix(name(VR16((p->nt_w + ((l >> 3) * (w == 320 ? 64 : 32) + (x >> 3)) * 2) & 0xfffe), f->interlace >> 1), x & 7, l & 7);
            else a = plane(p, p->nt_a, x + t->hs_a, ya);
            #define TOP(v) ((v) & 0x40 ? (v) >> 6 : 0)
            o = a & 0x40 && TOP(a) >= TOP(b) ? a : b & 0x40 ? b : 0;
            if (t->flags & LF_SH) {
                int dark = !((a | b) & 0x80); u8 r = o & 0x3f;
                if (s & 0x40 && TOP(s) >= TOP(o)) {
                    int c = s & 0x3f;
                    if (c == 0x3e) dark = dark ? 0 : 2; else if (c == 0x3f) dark = 1;
                    else { r = c; if (s & 0x80 || (c & 15) == 14) dark = 0; }
                }
                out[x] = r | (dark == 1 ? 0x40 : dark == 2 ? 0x80 : 0);
            } else { if (s & 0x40 && TOP(s) >= TOP(o)) o = s; out[x] = o & 0x3f; }
        }
        if (t->flags & LF_LEFT) memset(out, 0, 8);
    }
}
void render_ref(const frame_t *f, u8 *out, int stride) { lines(f, out, stride, 0, f->height); }
// The rows of cells that a picture shows, as draw.c finds them
static int rows_seen(const frame_t *f, seen_t *o) {
    int n = 0, H = f->height;
    for (int b = 0; b < 2; b++) for (int l = 0, cols = 0, last = -1; l < H; l++) {
        const line_t *t = &f->line[l]; const planes_t *p = &f->set[t->set]; int W = t->flags & LF_H40 ? 40 : 32;
        if (!(t->flags & LF_ON) || (!b && !t->win0 && t->win1 >= W)) continue;
        if (t->flags & LF_COLS) { if (!cols) cols = 1, o[n++] = (seen_t){ .line = l, .first = b, .of = b }; continue; }
        cols = 0; int x = (b ? t->hs_b : t->hs_a) >> 3 & p->wmask, nt = ((b ? p->nt_b : p->nt_a) + ((((b ? t->vs_b : t->vs_a) >> 3) & p->hmask) << (p->wsh + 1))) & 0xffff;
        if (last != (nt << 8 | x)) last = nt << 8 | x, o[n++] = (seen_t){ l, p->wmask, x, W + 1, nt, b };
    }
    for (int l = 0; l < H; l += 8) {
        const line_t *t = &f->line[l]; int lo = 99, hi = 0; for (int k = l; k < l + 8 && k < H; k++) { const line_t *q = &f->line[k]; if (q->win1 > q->win0 && q->flags & LF_ON) { if (q->win0 < lo) lo = q->win0; if (q->win1 > hi) hi = q->win1; if (hi == q->win1) t = q; } }
        if (hi > lo) { int sh = t->flags & LF_H40 ? 7 : 6; o[n++] = (seen_t){ l, (1 << (sh - 1)) - 1, lo, hi - lo, f->set[t->set].nt_w + ((l >> 3) << sh), 2 }; }
    }
    return n;
}
// In two parts, as draw.c does it, if graphics changed while the picture was shown. Returns the first line of the lower one. (mid_drawn() is for the caller.)
int render_mid(const frame_t *f, u8 *out, int stride) {
    static u8 last[65536], now[65536]; static seen_t seen[MAXSEEN]; int cut; u64 show = mid_show(f, seen, rows_seen(f, seen), last, &cut, 0); if (!show) cut = 0;
    if (show) {
        memcpy(now, vram, 65536); for (int k = 0; k < 64; k++) if (show >> (63 - k) & 1) { memcpy(vram + k * 1024, mid_old(k, last), 1024); for (int i = 0; i < 32; i++) if (mid_early[k] >> i & 1) memcpy(vram + k * 1024 + i * 32, now + k * 1024 + i * 32, 32); }
        lines(f, out, stride, 0, cut); memcpy(vram, now, 65536);
    }
    lines(f, out, stride, cut, f->height); memcpy(last, vram, 65536); return cut;
}

// The RSP's and the RDP's work of a frame, one piece after the other: drawing, FM, and as soon
// as the drawing is done, the RDP turns its colour numbers into the picture for the screen.
#include <libdragon.h>
#include <malloc.h>
#include <string.h>
#include "rcp.h"
#include "fm.h"
#include "vdpr.h"
DEFINE_RSP_UCODE(rsp_fm);
static u8 fm_state[(FM_STATE_SIZE + 15) & ~15] __attribute__((aligned(16)));
static volatile int running;            // 0 nothing, 1 drawing, 2 FM
static volatile int fm_waits, draw_waits; void (*rcp_fm_done)(void); DEFINE_RSP_UCODE(rsp_vdp); static struct { u32 cmds, out, stream, edges, words, start, n; } fm_job;
static u64 *volatile rdp_list, *volatile rdp_end; static volatile int rdp_busy;
u32 rcp_t0, rcp_ticks[5];               // time the pieces took: drawing, FM, RDP; the longest of the first two
static u32 rdp_t0;
#define DP(r) (((volatile u32 *)0xA4100000)[r])

static void fm_start(void) {
    rsp_load_code(rsp_fm.code, (u8 *)rsp_fm.code_end - rsp_fm.code, 0);
    u32 *p = UncachedAddr(rsp_fm.data + FM_STATE_SIZE); p[0] = fm_job.cmds; p[1] = fm_job.out; p[2] = fm_job.stream; p[3] = PhysicalAddr(fm_state);
    p = UncachedAddr(rsp_fm.data + FM_LISTS); p[0] = fm_job.edges; p[1] = fm_job.words; p[2] = fm_job.start; p[3] = fm_job.n;
    rsp_load_data(rsp_fm.data, (u8 *)rsp_fm.data_end - rsp_fm.data, 0);
    fm_waits = 0; running = 2; rcp_t0 = TICKS_READ(); rsp_run_async();
}
static const u32 *volatile second;       // what the drawing's second part gets, if there is one
static void draw_start(void) {
    rsp_load_code(rsp_vdp.code, (u8 *)rsp_vdp.code_end - rsp_vdp.code, 0);
    rsp_load_data(rsp_vdp.data + VDATA, (u8 *)rsp_vdp.data_end - rsp_vdp.data - VDATA, VDATA);
    draw_waits = 0; running = 1; rcp_t0 = TICKS_READ(); rsp_run_async();
}
static void draw_on(void) {              // (the code is there, the upper part's numbers aren't what this one starts with)
    rsp_load_data(rsp_vdp.data + VDATA, (u8 *)rsp_vdp.data_end - rsp_vdp.data - VDATA, VDATA); rsp_load_data((void *)second, VPARAMS, VDATA);
    second = 0; running = 1; rsp_run_async();
}
static void rdp_start(void) {
    u32 a = PhysicalAddr(rdp_list), b = PhysicalAddr(rdp_end); rdp_busy = 1; rdp_t0 = TICKS_READ(); MEMORY_BARRIER();
    DP(3) = 0x15;                       // from RDRAM, not frozen, not flushing
    MEMORY_BARRIER(); DP(0) = a; MEMORY_BARRIER(); DP(1) = b; rdp_list = 0;
}
void sp_done(void) {                    // (this and the next also straight from irq.S)
    if (!(*SP_STATUS & SP_STATUS_HALTED) || !running) return;
    if (running == 1 && second) { draw_on(); return; }
    int was = running; running = 0; u32 t = rcp_ticks[was - 1] = TICKS_READ() - rcp_t0; if (t > rcp_ticks[was + 2]) rcp_ticks[was + 2] = t;
    if (was == 1 && rdp_list) rdp_start();
    // a frame's drawing comes before its sound, and that before the next frame's drawing
    if (draw_waits) draw_start(); else if (fm_waits) fm_start();
    if (was == 2 && rcp_fm_done) rcp_fm_done();
}
void dp_done(void) { rcp_ticks[2] = TICKS_READ() - rdp_t0; rdp_busy = 0; }
void rcp_init(void) {
    rsp_init(); memset(fm_state, 0, sizeof fm_state); data_cache_hit_writeback_invalidate(fm_state, sizeof fm_state);
    register_SP_handler(sp_done); register_DP_handler(dp_done); set_SP_interrupt(1); set_DP_interrupt(1);
}
int rcp_running(void) { return running | (draw_waits ? 1 : 0) | (fm_waits ? 2 : 0) | (rdp_busy || rdp_list ? 4 : 0); }
void rcp_wait(void) { SLEEP_WHILE(running || fm_waits || draw_waits); }
void rcp_wait_draw(void) { SLEEP_WHILE(running == 1 || draw_waits); }
void rcp_wait_rdp(void) { SLEEP_WHILE(rcp_running()); }
// the frame's FM samples, after whatever is drawn at the moment
static void lists_out(void) { data_cache_hit_writeback(snd_lists.edge, snd_lists.nedge * 4); data_cache_hit_writeback(snd_lists.word, snd_lists.nword * 4); }
static void lists_job(void) { fm_job.edges = PhysicalAddr(snd_lists.edge); fm_job.words = PhysicalAddr(snd_lists.word); fm_job.start = snd_lists.start; }
void rcp_fm(s16 *out, int n) {
    data_cache_hit_writeback(fm_cmd, fm_ncmd * 4); lists_out();
    data_cache_hit_invalidate(out, ((n + 63) & ~31) * 4);
    rcp_wait(); fm_job.cmds = PhysicalAddr(fm_cmd); fm_job.out = PhysicalAddr(out); fm_job.stream = PhysicalAddr(fm_stream); fm_job.n = n; lists_job();
    fm_start();
}
// the same, but it may wait its turn: returns at once. (Only the RSP writes there, and only the sound hardware reads it.)
void rcp_fm_queue(s16 *out, int n) {
    data_cache_hit_writeback(fm_cmd, fm_ncmd * 4); lists_out();
    // The one before has to be done, not only started: the next picture's commands are written over its own. (When pictures
    // were made faster than shown after a late one, the RSP missed the end of its list and wrote on behind the sound.)
    SLEEP_WHILE(fm_waits || running == 2);
    disable_interrupts(); fm_job.cmds = PhysicalAddr(fm_cmd); fm_job.out = PhysicalAddr(out); fm_job.stream = PhysicalAddr(fm_stream); fm_job.n = n; lists_job(); fm_waits = 1;
    if (!running) fm_start(); enable_interrupts();
}
void rcp_draw_start(const u32 *more) { disable_interrupts(); second = more; if (running) draw_waits = 1; else draw_start(); enable_interrupts(); }

// ---- the picture ----
// Commands are 64-bit words. The colour numbers go through TMEM in pieces of 6 lines (its lower half holds 2 KB), the
// palette lies in the upper half; between lines only what has changed of it is loaded.
// There is room for all 64 colours in normal, shadow and highlight on each of 240 lines, and for the commands of that: a
// picture that needs more than its half of the palettes (none of 947 games had one) goes on in the other half, once the
// picture before is done with it.
_Static_assert(2 * (24 * 1024 - 200) >= 240 * 3 * 64 && 3300 - 40 >= 240 * 12 + 40 * 5 + 6, "room for a picture");
#define LIST 3300
static u64 lists[2][LIST] __attribute__((aligned(16))); static u16 tluts[2][24 * 1024] __attribute__((aligned(16))); static int which, both;
u16 md_rgb[3][512];                     // colours for the screen by the Mega Drive's 9 bits: normal, shadow, highlight
void rcp_colors(void) { for (int s = 0; s < 3; s++) for (int i = 0; i < 512; i++) md_rgb[s][i] = vdp_rgb555((i & 7) << 1 | (i & 0x38) << 2 | (i & 0x1c0) << 3, s); }
#define IDX(c) (((c) >> 1 & 7) | ((c) >> 2 & 0x38) | ((c) >> 3 & 0x1c0))
// the next so many 64-bit words are written, all of them: the cache needn't read them first
static inline void claim(u64 **done, const void *p, int n) {
    u64 *d = *done, *e = (u64 *)p + n; if (d < (u64 *)p) d = (u64 *)(((u32)p + 15) & ~15);
    for (; d + 2 <= e; d += 2) asm volatile("cache 0x0d, 0(%0)" :: "r"(d) : "memory");
    *done = d;
}
void rcp_picture(const frame_t *f, const u8 *pix, u16 *fb, int fbw) {
    u16 rgb[3][64] __attribute__((aligned(8))); int sh = f->any_sh ? 3 : 1, at = 0; const u16 *k = f->change, *n = k + f->nchanges;
    if (both) { rcp_wait_rdp(); both = 0; }
    which ^= 1;
    // Most pictures have the colours of the one before last, and nothing changes on the way down: then its list does it again, but for
    // where the picture goes.
    static struct { u16 pal[64]; u32 what; const u8 *pix; u64 *end; } kept[2]; typeof(kept[0]) *was = &kept[which];
    u32 what = f->one_bg && !f->nchanges ? 1u << 31 | fbw << 16 | f->height << 7 | f->line[0].bg << 1 | f->h40 : 0;
    if (what && was->what == what && was->pix == pix && sh == 1) {
        typedef u32 __attribute__((may_alias)) two; const two *a = (const two *)f->pal0, *b = (const two *)was->pal; int n = 32; while (n && *a == *b) a++, b++, n--;
        if (!n) { ((u64 *)UncachedAddr(lists[which]))[1] = 0x3full << 56 | 2ull << 51 | (u64)(fbw - 1) << 32 | PhysicalAddr(fb); MEMORY_BARRIER(); rdp_end = was->end; rdp_list = lists[which]; return; }
    }
    was->what = sh == 1 ? what : 0; was->pix = pix; if (was->what) memcpy(was->pal, f->pal0, sizeof was->pal);
    u64 *q = lists[which], *end = q + LIST - 40; u16 *tl = tluts[which], *tl_end = tl + sizeof tluts[0] / 2 - 200;
    int H = f->height, W = f->h40 ? 320 : 256, y0 = (240 - H) / 2, pal = -1, bg = 0; u32 back = ~0u, top = 0;
    u64 *qc = q, *tc = (u64 *)tl;                                               // how far they are claimed
    int next = 0; const u8 *more = f->more;                                     // the next stretch of lines (md.h)
    #define C(x) (*q++ = (x))
    #define SYNC() C(0x27ull << 56)
    for (int s = 0; s < sh; s++) for (int i = 0; i < 64; i++) rgb[s][i] = md_rgb[s][IDX(f->pal0[i])];
    SYNC();
    C(0x3full << 56 | 2ull << 51 | (u64)(fbw - 1) << 32 | PhysicalAddr(fb));
    C(0x2dull << 56 | (u64)(W << 2) << 12 | (240 << 2));
    C(0x2full << 56 | 2ull << 52 | 1ull << 47);     // copy, through the palette
    C(0x35ull << 56 | 2ull << 53 | 1ull << 51 | 40ull << 41);                   // tile 0: the pixels
    u16 cram[64]; for (int i = 0; i < 64; i++) cram[i] = IDX(f->pal0[i]);
    for (int l = 0; l < H && q < end;) {
        int stop = l + 6 < H ? l + 6 : H; claim(&qc, q, 48); SYNC();
        C(0x3dull << 56 | 2ull << 53 | 1ull << 51 | 319ull << 32 | PhysicalAddr(pix));
        C(0x34ull << 56 | (u64)(l << 2) << 32 | (u64)((W - 1) << 2) << 12 | (stop - 1) << 2);
        for (int first = 1; l < stop; first = 0) {
            const line_t *t = &f->line[l]; int from = l++;
            if (t->pal != pal || t->bg != bg) {
                int lo = pal < 0 ? 0 : 64, hi = pal < 0 ? 63 : -1; pal = t->pal; bg = t->bg;
                for (; k < n; k++) {
                    u32 c = *k; if (c & CHANGE_NEW) { if (at == pal) break; at++; }
                    int i = CHANGE_I(c); u32 x = c & 511; cram[i] = x;
                    if (!(i & 47)) continue;                                // 0 and 16 show the backdrop's colour
                    for (int s = 0; s < sh; s++) rgb[s][i] = md_rgb[s][x];
                    if (i < lo) lo = i; if (i > hi) hi = i;
                }
                if (cram[bg] != back) {
                    back = cram[bg]; for (int s = 0; s < sh; s++) rgb[s][0] = rgb[s][16] = md_rgb[s][back];     // 16: empty with priority, see draw.c
                    lo = 0; if (hi < 16) hi = 16; if (from == 0) top = rgb[0][0];
                }
                if (hi >= lo && tl >= tl_end && !both) {
                    rcp_wait_rdp(); both = 1; kept[!which].what = 0; data_cache_hit_writeback(tluts[which], sizeof tluts[0]);
                    tl = tluts[!which]; tl_end = tl + sizeof tluts[0] / 2 - 200; tc = (u64 *)tl;
                }
                if (hi >= lo && tl < tl_end) {
                    if (!first) SYNC();
                    lo &= ~3; hi |= 3;                          // in words of 64 bits
                    claim(&tc, tl, (hi - lo + 4) * sh / 4);
                    for (int s = 0; s < sh; s++) {
                        C(0x3dull << 56 | 2ull << 51 | PhysicalAddr(tl));
                        C(0x35ull << 56 | (u64)(256 + s * 64 + lo) << 32 | 7ull << 24);     // tile 7: this part of the palette
                        C(0x30ull << 56 | 7ull << 24 | (u64)((hi - lo) << 2) << 12);
                        typedef u64 __attribute__((may_alias)) four; const four *p = (const four *)&rgb[s][lo], *e = (const four *)&rgb[s][hi + 1]; four *to = (four *)tl;
                        do { u64 v = *p++; asm("" : "+r"(v)); *to++ = v; } while (p < e);      // (not memcpy(): that would push this function out of the cache)
                        tl = (u16 *)to;
                    }
                }
            }
            for (;;) { while (next < l) next += more[next] + 1; if (next > l) l = next; if (l >= stop) { l = stop; break; } if (f->line[l].pal != pal || f->line[l].bg != bg) break; l++; }
            C(0x24ull << 56 | (u64)((W - 1) << 2) << 44 | (u64)((y0 + l - 1) << 2) << 32 | (y0 + from) << 2);
            C((u64)(from << 5) << 32 | (4 << 10) << 16 | 1 << 10);
        }
    }
    // the borders have the backdrop's colour
    if (y0) {
        u32 c = top; SYNC(); C(0x2full << 56 | 3ull << 52); C(0x37ull << 56 | c << 16 | c); C(0x36ull << 56 | (u64)((W - 1) << 2) << 44 | (u64)((y0 - 1) << 2) << 32);
        c = rgb[0][0]; SYNC(); C(0x37ull << 56 | c << 16 | c); C(0x36ull << 56 | (u64)((W - 1) << 2) << 44 | (u64)(239 << 2) << 32 | (239 - y0 + 1) << 2);
    }
    C(0x29ull << 56);
    data_cache_hit_writeback(lists[which], (u8 *)q - (u8 *)lists[which]); u16 *half = tluts[which ^ both]; data_cache_hit_writeback(half, (u8 *)tl - (u8 *)half);
    was->end = rdp_end = q; MEMORY_BARRIER(); rdp_list = lists[which];
}

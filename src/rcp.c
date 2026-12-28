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
static volatile int fm_waits, draw_waits; void (*rcp_fm_done)(void); DEFINE_RSP_UCODE(rsp_vdp); static struct { u32 cmds, out, stream; } fm_job;
static u64 *volatile rdp_list, *volatile rdp_end; static volatile int rdp_busy;
u32 rcp_t0, rcp_ticks[5];               // time the pieces took: drawing, FM, RDP; the longest of the first two
static u32 rdp_t0;
#define DP(r) (((volatile u32 *)0xA4100000)[r])

static void fm_start(void) {
    rsp_load_code(rsp_fm.code, (u8 *)rsp_fm.code_end - rsp_fm.code, 0);
    u32 *p = UncachedAddr(rsp_fm.data + FM_STATE_SIZE); p[0] = fm_job.cmds; p[1] = fm_job.out; p[2] = fm_job.stream; p[3] = PhysicalAddr(fm_state);
    rsp_load_data(rsp_fm.data, (u8 *)rsp_fm.data_end - rsp_fm.data, 0);
    fm_waits = 0; running = 2; rcp_t0 = TICKS_READ(); rsp_run_async();
}
static void draw_start(void) {
    rsp_load_code(rsp_vdp.code, (u8 *)rsp_vdp.code_end - rsp_vdp.code, 0);
    rsp_load_data(rsp_vdp.data + VDATA, (u8 *)rsp_vdp.data_end - rsp_vdp.data - VDATA, VDATA);
    draw_waits = 0; running = 1; rcp_t0 = TICKS_READ(); rsp_run_async();
}
static void rdp_start(void) {
    u32 a = PhysicalAddr(rdp_list), b = PhysicalAddr(rdp_end); rdp_busy = 1; rdp_t0 = TICKS_READ(); MEMORY_BARRIER();
    DP(3) = 0x15;                       // from RDRAM, not frozen, not flushing
    MEMORY_BARRIER(); DP(0) = a; MEMORY_BARRIER(); DP(1) = b; rdp_list = 0;
}
static void sp_done(void) {
    if (!(*SP_STATUS & SP_STATUS_HALTED) || !running) return;
    int was = running; running = 0; u32 t = rcp_ticks[was - 1] = TICKS_READ() - rcp_t0; if (t > rcp_ticks[was + 2]) rcp_ticks[was + 2] = t;
    if (was == 1 && rdp_list) rdp_start();
    // a frame's drawing comes before its sound, and that before the next frame's drawing
    if (draw_waits) draw_start(); else if (fm_waits) fm_start();
    if (was == 2 && rcp_fm_done) rcp_fm_done();
}
static void dp_done(void) { rcp_ticks[2] = TICKS_READ() - rdp_t0; rdp_busy = 0; }
void rcp_init(void) {
    rsp_init(); memset(fm_state, 0, sizeof fm_state); data_cache_hit_writeback_invalidate(fm_state, sizeof fm_state);
    register_SP_handler(sp_done); register_DP_handler(dp_done); set_SP_interrupt(1); set_DP_interrupt(1);
}
int rcp_running(void) { return running | (draw_waits ? 1 : 0) | (fm_waits ? 2 : 0) | (rdp_busy || rdp_list ? 4 : 0); }
void rcp_wait(void) { while (running || fm_waits || draw_waits) ; }
void rcp_wait_draw(void) { while (running == 1 || draw_waits) ; }
void rcp_wait_rdp(void) { while (rcp_running()) ; }
// the frame's FM samples, after whatever is drawn at the moment
void rcp_fm(s16 *out, int n) {
    data_cache_hit_writeback(fm_cmd, fm_ncmd * 4); data_cache_hit_writeback(fm_stream, (n + 32) * 4);
    data_cache_hit_invalidate(out, ((n + 63) & ~31) * 4);
    rcp_wait(); fm_job.cmds = PhysicalAddr(fm_cmd); fm_job.out = PhysicalAddr(out); fm_job.stream = PhysicalAddr(fm_stream);
    fm_start();
}
// the same, but it may wait its turn: returns at once
void rcp_fm_queue(s16 *out, int n) {
    data_cache_hit_writeback(fm_cmd, fm_ncmd * 4); data_cache_hit_writeback(fm_stream, (n + 32) * 4);
    data_cache_hit_invalidate(out, ((n + 63) & ~31) * 4);
    while (fm_waits) ;
    disable_interrupts(); fm_job.cmds = PhysicalAddr(fm_cmd); fm_job.out = PhysicalAddr(out); fm_job.stream = PhysicalAddr(fm_stream); fm_waits = 1;
    if (!running) fm_start(); enable_interrupts();
}
void rcp_draw_start(void) { disable_interrupts(); if (running) draw_waits = 1; else draw_start(); enable_interrupts(); }

// ---- the picture ----
// Commands are 64-bit words. The colour numbers go through TMEM in pieces of 6 lines (its lower
// half holds 2 KB), the palette lies in the upper half.
static u64 lists[2][1200] __attribute__((aligned(16))); static u16 tluts[2][32 * 1024] __attribute__((aligned(16))); static int which;
u16 md_rgb[3][512];                     // colours for the screen by the Mega Drive's 9 bits: normal, shadow, highlight
void rcp_colors(void) { for (int s = 0; s < 3; s++) for (int i = 0; i < 512; i++) md_rgb[s][i] = vdp_rgb555((i & 7) << 1 | (i & 0x38) << 2 | (i & 0x1c0) << 3, s); }
#define IDX(c) (((c) >> 1 & 7) | ((c) >> 2 & 0x38) | ((c) >> 3 & 0x1c0))
static u32 color_at(const frame_t *f, const line_t *t) {        // a line's backdrop
    u32 c = f->pal0[t->bg]; for (int k = 0; k < f->nchanges && f->change[k].pal <= t->pal; k++) if (f->change[k].i == t->bg) c = f->change[k].v; return c;
}
void rcp_picture(const frame_t *f, const u8 *pix, u16 *fb, int fbw) {
    u16 cram[64]; memcpy(cram, f->pal0, 128); int k = 0;
    which ^= 1; u64 *q = lists[which]; u16 *tl = tluts[which]; int W = f->h40 ? 320 : 256, y0 = (240 - f->height) / 2, tused = 0;
    #define C(x) (*q++ = (x))
    C(0x27ull << 56);
    C(0x3full << 56 | 2ull << 51 | (u64)(fbw - 1) << 32 | PhysicalAddr(fb));
    C(0x2dull << 56 | (u64)(W << 2) << 12 | (240 << 2));
    // the borders have the backdrop's colour
    if (y0) {
        const line_t *t = &f->line[0]; u32 c = md_rgb[0][IDX(color_at(f, t))]; C(0x2full << 56 | 3ull << 52); C(0x37ull << 56 | c << 16 | c); C(0x36ull << 56 | (u64)((W - 1) << 2) << 44 | (u64)((y0 - 1) << 2) << 32);
        t = &f->line[f->height - 1]; c = md_rgb[0][IDX(color_at(f, t))]; C(0x27ull << 56); C(0x37ull << 56 | c << 16 | c); C(0x36ull << 56 | (u64)((W - 1) << 2) << 44 | (u64)(239 << 2) << 32 | (239 - y0 + 1) << 2);
        C(0x27ull << 56);
    }
    C(0x2full << 56 | 2ull << 52 | 1ull << 47);     // copy, through the palette
    C(0x35ull << 56 | 2ull << 53 | 1ull << 51 | 40ull << 41);                   // tile 0: the pixels
    C(0x35ull << 56 | 256ull << 32 | 7ull << 24);                              // tile 7: the palette
    for (int l = 0; l < f->height;) {
        const line_t *t = &f->line[l]; int e = l + 1, sh = f->any_sh ? 3 : 1; while (e < f->height && f->line[e].pal == t->pal && f->line[e].bg == t->bg) e++;
        if (tused + sh * 64 <= (int)(sizeof tluts[0] / 2)) {
            // the palette before with what has changed since
            u16 *o = tl + tused;
            if (!l) for (int s = 0; s < sh; s++) { const u16 *m = md_rgb[s]; for (int i = 0; i < 64; i++) o[s * 64 + i] = m[IDX(cram[i])]; }
            else for (u64 *d = (u64 *)o, *e = d + sh * 16, *p = d - sh * 16; d < e; d += 4, p += 4) { u64 a = p[0], b = p[1], c = p[2], g = p[3]; d[0] = a; d[1] = b; d[2] = c; d[3] = g; }
            for (; k < f->nchanges && f->change[k].pal <= t->pal; k++) { int i = f->change[k].i; u32 c = f->change[k].v; cram[i] = c; for (int s = 0; s < sh; s++) o[s * 64 + i] = md_rgb[s][IDX(c)]; }
            for (int s = 0; s < sh; s++) o[s * 64] = o[s * 64 + 16] = md_rgb[s][IDX(cram[t->bg])];   // 16: empty with priority, see draw.c
            C(0x3dull << 56 | 2ull << 51 | PhysicalAddr(tl + tused));
            C(0x30ull << 56 | 7ull << 24 | (u64)((sh * 64 - 1) << 2) << 12); tused += sh * 64;
        }
        C(0x3dull << 56 | 2ull << 53 | 1ull << 51 | 319ull << 32 | PhysicalAddr(pix));
        while (l < e) {
            int n = e - l; if (n > 6) n = 6;
            C(0x34ull << 56 | (u64)(l << 2) << 32 | (u64)((W - 1) << 2) << 12 | (l + n - 1) << 2);
            C(0x24ull << 56 | (u64)((W - 1) << 2) << 44 | (u64)((y0 + l + n - 1) << 2) << 32 | (y0 + l) << 2);
            C(0ull << 48 | (u64)(l << 5) << 32 | (4 << 10) << 16 | 1 << 10);
            C(0x27ull << 56);
            l += n;
        }
        if (q - lists[which] > 1180) break;
    }
    C(0x29ull << 56);
    data_cache_hit_writeback(lists[which], (u8 *)q - (u8 *)lists[which]); data_cache_hit_writeback(tl, tused * 2);
    rdp_end = q; MEMORY_BARRIER(); rdp_list = lists[which];
}

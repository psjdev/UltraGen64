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
DEFINE_RSP_UCODE(rsp_colors); DEFINE_RSP_UCODE(rsp_sprites); DEFINE_RSP_UCODE(rsp_gather); static volatile int fm_waits, draw_waits; void (*rcp_fm_done)(void); DEFINE_RSP_UCODE(rsp_vdp); DEFINE_RSP_UCODE(rsp_plan); static struct { u32 cmds, out, stream, edges, words, start, n; } fm_job;
static u64 *volatile rdp_list; static volatile int rdp_busy;     // the commands; the address of their end is behind them
#define LIST 3300
#define END (LIST - 2)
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
DEFINE_RSP_UCODE(rsp_cols); static int cols;
static const u32 *volatile first, *volatile second;       // what the drawing gets, and its second part if there is one
// (rsp_plan.S, which brings in rsp_vdp.S itself. All its data are these numbers.)
static void draw_go(const u32 *plan, int with_cols) {
    if (with_cols) rsp_load_code(rsp_cols.code, 4096, 0); else rsp_load_code(rsp_plan.code, 4096, 0);
    rsp_load_data((void *)plan, PPARAMS, PDATA);
    running = 1; rsp_run_async();
}
static void draw_start(void) { draw_waits = 0; rcp_t0 = TICKS_READ(); draw_go(first, cols); }
static void draw_on(void) { const u32 *p = second; second = 0; draw_go(p, 0); }
static void rdp_start(void) {
    u32 a = PhysicalAddr(rdp_list), b = *(volatile u32 *)UncachedAddr(&rdp_list[END]); rdp_busy = 1; rdp_t0 = TICKS_READ(); MEMORY_BARRIER();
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
static void picture_init(void);
void rcp_init(void) {
    rsp_init(); memset(fm_state, 0, sizeof fm_state); data_cache_hit_writeback_invalidate(fm_state, sizeof fm_state);
    picture_init();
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
void rcp_draw_start(const u32 *plan, const u32 *more, int with_cols) { disable_interrupts(); cols = with_cols; first = plan; second = more; if (running) draw_waits = 1; else draw_start(); enable_interrupts(); }

// ---- the picture ----
// rsp_colors.S makes the RDP's commands and the palettes, once the drawing is done.
// There is room for all 64 colours in normal, shadow and highlight on each of 240 lines, and for the commands of that: a
// picture that may need more than its half of the palettes goes on in the other half, once the picture before is done with it.
_Static_assert(2 * (24 * 1024 - 200) >= 240 * 3 * 64 && LIST - 40 >= 240 * 12 + 40 * 5 + 6, "room for a picture");
static u64 lists[2][LIST] __attribute__((aligned(16))); static u16 tluts[2][24 * 1024] __attribute__((aligned(16))); static int which, both;
static u32 jobs[2][PCOLORS / 4] __attribute__((aligned(16))), *job;
static void picture_init(void) {
    data_cache_hit_writeback_invalidate(lists, sizeof lists); data_cache_hit_writeback_invalidate(tluts, sizeof tluts);      // (only the RSP writes them)
    for (int i = 0; i < 2; i++) {       // what stays the same of what rsp_colors.S gets
        memcpy((u8 *)jobs[i] + PC_K, rsp_colors.data + PC_K, PCOLORS - PC_K); jobs[i][PC_CODE / 4] = PhysicalAddr(rsp_colors.code); jobs[i][PC_END / 4] = PhysicalAddr(&lists[i][END]);
    }
}
void rcp_picture(const frame_t *f, const u8 *pix, u16 *fb, int fbw) {
    int sh = f->any_sh ? 3 : 1, H = f->height, W = f->h40 ? 320 : 256;
    if (both) { rcp_wait_rdp(); both = 0; }
    which ^= 1; u64 *l = lists[which], image = 0x3full << 56 | 2ull << 51 | (u64)(fbw - 1) << 32 | PhysicalAddr(fb);
    // Most pictures have the colours of the one before last, and nothing changes on the way down: then its list does it again, but for
    // where the picture goes.
    static struct { u32 what; const u8 *pix; } kept[2]; typeof(kept[0]) *was = &kept[which]; u32 *p = jobs[which]; job = 0;
    u32 what = f->one_bg && !f->nchanges && sh == 1 ? 1u << 31 | fbw << 16 | H << 7 | f->line[0].bg << 1 | f->h40 : 0;
    typedef u32 __attribute__((may_alias)) two; const two *a = (const two *)f->pal0; two *b = (two *)&p[PC_PAL0 / 4]; int n = 32;
    if (what && was->what == what && was->pix == pix) {
        while (n && *a == *b) a++, b++, n--;
        if (!n) { ((u64 *)UncachedAddr(l))[1] = image; MEMORY_BARRIER(); rdp_list = l; return; }
    }
    was->what = what; was->pix = pix; while (n) *b++ = *a++, n--;
    // (more than half of the palettes: only with shadow and highlight)
    u16 *tl = tluts[which]; if ((f->one_bg ? f->npals : H) * 64 * sh > sizeof tluts[0] / 2) { rcp_wait_rdp(); both = 1; kept[!which].what = 0; tl = tluts[0]; }
    #define P(x) p[(x) / 4]
    P(PC_N) = f->nchanges; P(PC_HEIGHT) = H; P(PC_WIDE) = (W - 1) * 4; P(PC_Y0) = (240 - H) / 2; P(PC_SHADES) = sh; P(PC_LIST) = PhysicalAddr(l); P(PC_TLUT) = PhysicalAddr(tl); P(PC_PIX) = PhysicalAddr(pix);
    u64 *c = (u64 *)&P(PC_HEAD);
    c[0] = 0x27ull << 56; c[1] = image;
    c[2] = 0x2dull << 56 | (u64)(W << 2) << 12 | (240 << 2);
    c[3] = 0x2full << 56 | 2ull << 52 | 1ull << 47;         // copy, through the palette
    c[4] = 0x35ull << 56 | 2ull << 53 | 1ull << 51 | 40ull << 41;               // tile 0: the pixels
    job = p; rdp_list = l;
}
u32 rcp_colors_job(const u8 *lines, const u8 *changes) {
    u32 *p = job; if (!p) return 0;
    job = 0; P(PC_LINES) = PhysicalAddr(lines); P(PC_CHANGES) = PhysicalAddr(changes); data_cache_hit_writeback(p, PCOLORS); return PhysicalAddr(p);
}

// The meters of debug.z64: how busy the processor, the RSP and the RDP are, what the slowest picture spent its time on, and
// what could be seen or heard of it. Z goes from the meters to the table of the slowest pictures, to nothing and back; held for
// a second it counts from zero. docs/content/meters.md tells what the fields mean.
// It looks on from outside: the linker puts functions of this file around the ones that it times (WRAPPED in the Makefile),
// main.c calls debug_picture() between two pictures, lines.c and jit_entry.S count line interrupts, and SPIKE lets the translators keep their
// time. The RDP draws the meters with a list of its own when it is done with a picture, so its time is shown without them.
#include <libdragon.h>
#include <string.h>
#include "jit.h"
#include "z80.h"
#include "md.h"
#include "rcp.h"
#define DP(r) (((volatile u32 *)0xA4100000)[r])
extern u32 jit_t, z_t, z_blocks, draw_t; u32 jit_code_left(void);
u32 debug_ints;                         // line interrupts that the game has taken

// ---- what a picture took ----
typedef struct {
    u32 no, cpu, z80, lists, sound, made, rsp, rdp;     // its number; times in ticks: made is new translated code
    u16 pieces, faults, ints, colours; u8 flushed, packed, drawn, counts;
} pic_t;
typedef struct { pic_t slow; u32 n, cpu, rsp, rdp, repeated, late, out, gaps, flushes, packs; int nr, store; } span_t;      // of several: the slowest one, the longest times, and what went wrong
enum { ROWS = 17 };
static pic_t pics[2]; static int odd; static u32 budget = 1;
#define now pics[odd]
// Only one is kept up to date with each picture, that of a part of GENBENCH60 or of ten seconds of another game. It is added to
// the others when it ends: the rows of the table, all since the start, and what the meters show.
static span_t span, all, before, row[ROWS]; static int at;
static struct { u32 z80, lists, sound; } t; static u32 base[8], rcp_was[3], packs, own_ticks, own_most, z80_runs;
static void counters(u32 *c) { c[0] = t.z80 - z_t; c[1] = t.lists + draw_t; c[2] = t.sound; c[3] = jit_t + z_t; c[4] = jit_blocks + z_blocks; c[5] = jit_faults; }

void __real_z80_sync(u32 n); void __wrap_z80_sync(u32 n) { u32 t0 = TICKS_READ(); __real_z80_sync(n); t.z80 += TICKS_READ() - t0; z80_runs++; }
void __real_bus_irq_ack(int l); void __wrap_bus_irq_ack(int l) { if (l == 4) debug_ints++; __real_bus_irq_ack(l); }
int __real_jit_pack(int); int __wrap_jit_pack(int full) { int r = __real_jit_pack(full); if (r > 0) packs++; return r; }
static volatile int over_on, over_busy, over_wide; static volatile u32 over_fb, rdp_ticks, over_ticks;
void __real_rcp_picture(const frame_t *f, const u8 *pix, u16 *fb, int fbw);
void __wrap_rcp_picture(const frame_t *f, const u8 *pix, u16 *fb, int fbw) {
    u32 t0 = TICKS_READ(); rcp_was[0] = rcp_ticks[0]; rcp_was[2] = rcp_ticks[2];        // the picture before is done
    now.drawn = 1; now.colours = f->nchanges; over_fb = PhysicalAddr(fb); over_wide = f->h40;
    __real_rcp_picture(f, pix, fb, fbw); t.lists += TICKS_READ() - t0;
}
// the last thing that counts as the picture's work
int __real_snd_frame_end(void); int __wrap_snd_frame_end(void) {
    rcp_was[1] = rcp_ticks[1]; u32 t0 = TICKS_READ(); int k = __real_snd_frame_end(); t.sound += TICKS_READ() - t0;
    u32 c[6]; counters(c); now.z80 = c[0] - base[0]; now.lists = c[1] - base[1]; now.sound = c[2] - base[2]; now.made = c[3] - base[3]; now.pieces = c[4] - base[4]; now.faults = c[5] - base[5];
    return k;
}

// ---- the picture of the meters: 240 pixels wide, 16 colours, which the processor changes where something changes ----
enum { BACK, WHITE, YELLOW, RED, GREEN, LABEL, LABEL2, LINE, CYAN, MAGENTA, BLUE, DARK };
#define RGB(r, g, b) ((r) << 11 | (g) << 6 | (b) << 1 | 1)
static u16 tlut[16] __attribute__((aligned(16))) = { RGB(1, 1, 5), RGB(31, 31, 31), RGB(31, 27, 6), RGB(31, 9, 7), RGB(9, 27, 10), RGB(15, 19, 25), RGB(22, 22, 24), RGB(10, 11, 17), RGB(6, 27, 30), RGB(31, 10, 30), RGB(12, 17, 31), RGB(13, 2, 4) };
enum { OFF, METERS, TABLE, PITCH = 120, COLS = 37, LINES_ = 20, HIGH = LINES_ * 8 + 4, GRAPH = 51, LEVELS = 14 };
static u8 tex[PITCH * HIGH] __attribute__((aligned(16))); static u16 have[LINES_][COLS], text[COLS]; static u32 spread[32]; static int page, hidden;
static u64 list[2][16 + (HIGH / 16 + 1) * 8] __attribute__((aligned(16))), *list_end[2];
static const u64 font[] = {     // 5 x 7 dots: %-/ 0 to 9 A to Z
    0x672222273, 0x0000f8000, 0x042222210, 0x3a33ae62e, 0x11842108e, 0x3a213221f, 0x3a213062e, 0x08ca97c42, 0x7e1e0862e, 0x1910f462e, 0x7c2222108, 0x3a317462e, 0x3a317844c,
    0x11518fe31, 0x7a31f463e, 0x3a308422e, 0x7a318c63e, 0x7e10f421f, 0x7e10f4210, 0x3a30bc62f, 0x4631fc631, 0x38842108e, 0x1c4210a4c, 0x4654c5251, 0x42108421f, 0x4775ac631,
    0x47359c631, 0x3a318c62e, 0x7a31f4210, 0x3a318d64d, 0x7a31f5251, 0x3e107043e, 0x7c8421084, 0x46318c62e, 0x46318c544, 0x4631ad6aa, 0x462a22a31, 0x462a21084, 0x7c222221f };
static void put(int x, const char *s, int c) { for (; *s && x < COLS; x++, s++) if (*s != ' ') text[x] = c << 8 | *s; }
static void heads(const u8 *end, const char *s) { for (int c = LABEL2; *s; c ^= LABEL ^ LABEL2, end++) for (int i = 0; i < 3; i++) text[*end - 2 + i] = c << 8 | *s++; }        // of columns, by where they end
static void num(int x, u32 v, int c) { do { text[x--] = c << 8 | ('0' + v % 10); v /= 10; } while (v && x >= 0); }      // x: where it ends
static int field(int x, const char *s, u32 v, int c) {        // name and number; returns where the next goes
    int e = (x += strlen(s) + 1); for (u32 q = v; q >= 10; q /= 10) e++; put(x - strlen(s) - 1, s, LABEL); if (e < COLS) num(e, v, c); return e + 2;
}
static void show_line(int l) {          // what has changed of a line of text
    u8 *a = (u8 *)UncachedAddr(tex) + (2 + l * 8) * PITCH + 4;
    for (int x = 0; x < COLS; x++, a += 3) {
        u32 c = text[x]; if (c == have[l][x]) continue; have[l][x] = c; int ch = c & 255, i = ch >= 'A' ? ch - 'A' + 13 : ch >= '0' ? ch - '0' + 3 : ch == '/' ? 2 : ch == '-' ? 1 : 0; u64 f = ch ? font[i] : 0; c >>= 8;
        for (int y = 6; y >= 0; y--, f >>= 5) { u32 v = spread[f & 31] * c; u8 *p = a + y * PITCH; p[0] = v >> 16; p[1] = v >> 8; p[2] = v; }
    }
    memset(text, 0, sizeof text);
}
static void show_page(int p) {
    over_on = 0; for (u32 t0 = TICKS_READ(); over_busy && TICKS_READ() - t0 < TICKS_PER_SECOND / 100; ) ;
    page = p; hidden = 0; if (p == OFF) return;
    memset(tex, 0, sizeof tex); data_cache_hit_writeback_invalidate(tex, sizeof tex); memset(have, 0, sizeof have); data_cache_hit_writeback(tlut, sizeof tlut);
    for (int i = 0; i < 32; i++) spread[i] = (i >> 4) << 20 | (i >> 3 & 1) << 16 | (i >> 2 & 1) << 12 | (i >> 1 & 1) << 8 | (i & 1) << 4;
    data_cache_hit_writeback_invalidate(list, sizeof list);
    int high = p == METERS ? 66 : HIGH, top = p == METERS ? 162 : (240 - HIGH) / 2;
    for (int w = 0; w < 2; w++) {
        u64 *q = UncachedAddr(list[w]), *q0 = q; int left = w ? 40 : 8;
        *q++ = 0;                                                               // where to, see after_rdp()
        *q++ = 0x2dull << 56 | (u64)((w ? 320 : 256) << 2) << 12 | (240 << 2);
        *q++ = 0x2full << 56 | 2ull << 52 | 1ull << 47;                         // copy, through the palette
        *q++ = 0x3dull << 56 | 2ull << 51 | PhysicalAddr(tlut); *q++ = 0x35ull << 56 | 256ull << 32 | 7ull << 24; *q++ = 0x30ull << 56 | 7ull << 24 | (15ull << 2) << 12;
        *q++ = 0x35ull << 56 | 2ull << 53 | 1ull << 51 | (u64)(PITCH / 8) << 41 | 6ull << 24;      // tile 6 brings two pixels as one of 8 bits
        *q++ = 0x35ull << 56 | 2ull << 53 | (u64)(PITCH / 8) << 41;
        for (int y = 0; y < high; y += 16) {
            int h = high - y < 16 ? high - y : 16; *q++ = 0x27ull << 56;
            *q++ = 0x3dull << 56 | 2ull << 53 | 1ull << 51 | (u64)(PITCH - 1) << 32 | PhysicalAddr(tex + y * PITCH);
            *q++ = 0x34ull << 56 | 6ull << 24 | (u64)((PITCH - 1) << 2) << 12 | (h - 1) << 2;
            *q++ = 0x32ull << 56 | (u64)((PITCH * 2 - 1) << 2) << 12 | (h - 1) << 2;
            *q++ = 0x24ull << 56 | (u64)((left + PITCH * 2 - 1) << 2) << 44 | (u64)((top + y + h - 1) << 2) << 32 | (left << 2) << 12 | (top + y) << 2;
            *q++ = (4 << 10) << 16 | 1 << 10;
        }
        *q++ = 0x29ull << 56; list_end[w] = list[w] + (q - q0);
    }
    MEMORY_BARRIER(); over_on = 1;
}
// Comes behind dp_done() in rcp.c. Nobody waits for the meters: the next list for the RDP starts several milliseconds later.
static void after_rdp(void) {
    if (over_busy) { over_busy = 0; over_ticks = rcp_ticks[2] - rdp_ticks; rcp_ticks[2] = rdp_ticks; return; }
    if (!over_on) return;
    int w = !!over_wide; *(volatile u64 *)UncachedAddr(list[w]) = 0x3full << 56 | 2ull << 51 | 319ull << 32 | over_fb;
    rdp_ticks = rcp_ticks[2]; over_busy = 1; MEMORY_BARRIER(); DP(3) = 0x15; MEMORY_BARRIER(); DP(0) = PhysicalAddr(list[w]); MEMORY_BARRIER(); DP(1) = PhysicalAddr(list_end[w]);
}
void __real_dp_done(void); void __wrap_dp_done(void) { __real_dp_done(); after_rdp(); }       // (from irq.S)
void __real_rcp_init(void); void __wrap_rcp_init(void) { register_DP_handler(after_rdp); __real_rcp_init(); }       // (the one that is registered first is called last)

// ---- several pictures ----
#define COLD __attribute__((noinline, cold))
static void clear(span_t *s, int nr) { memset(s, 0, sizeof *s); s->nr = nr; s->store = 99; }
static u32 longest(const pic_t *p) { return p->cpu > p->rsp ? p->cpu : p->rsp; }
static COLD void join(span_t *s, const span_t *o) {
    s->n += o->n; if (longest(&o->slow) > longest(&s->slow)) s->slow = o->slow; if (o->cpu > s->cpu) s->cpu = o->cpu; if (o->rsp > s->rsp) s->rsp = o->rsp; if (o->rdp > s->rdp) s->rdp = o->rdp; if (o->store < s->store) s->store = o->store;
    s->repeated += o->repeated; s->late += o->late; s->out += o->out; s->gaps += o->gaps; s->flushes += o->flushes; s->packs += o->packs;
}

// ---- the pages ----
static u32 percent(u32 ticks) { u32 q = ticks > 40000000 ? 999 : (ticks * 100 + budget / 2) / budget; return q > 999 ? 999 : q; }
static u32 cpu68k_time(const pic_t *p) { u32 r = p->z80 + p->lists + p->sound + p->made; return p->cpu > r ? p->cpu - r : 0; }
static const u8 __attribute__((section(".rodata.ends"))) even[8] = { 8, 12, 16, 20, 24, 28, 32, 36 }, tight[8] = { 12, 16, 19, 22, 25, 29, 33, 36 };      // where the columns end: of the meters, of the table
static void times(const pic_t *p, int c) {      // a line of the meters
    const u32 v[8] = { p->cpu, cpu68k_time(p), p->z80, p->lists, p->sound, p->made, p->rsp, p->rdp };
    num(5, p->no % 1000000, c == WHITE ? LABEL2 : c); for (int i = 0; i < 8; i++) { u32 q = percent(v[i]); num(even[i], q, q >= 100 ? RED : c); }
}
static int counts(const pic_t *p, int c) { int x = field(0, "MADE", p->pieces, c); x = field(x, "FLT", p->faults, c); x = field(x, "INT", p->ints, c); return field(x, "COL", p->colours, c); }
static pic_t sum, mean; static int nsum; static span_t live;
static void meters(int k) {             // one line a picture, all of them every sixteenth
    static int mark; static u32 flushes, npacks;
    if (jit_flushes != flushes) flushes = jit_flushes, mark = 120; else if (packs != npacks) npacks = packs, mark = -120; else if (mark) mark += mark < 0 ? 1 : -1;
    switch (k) {
    case 0: live = before; join(&live, &span); mean = sum; if (nsum) { mean.cpu /= nsum; mean.z80 /= nsum; mean.lists /= nsum; mean.sound /= nsum; mean.made /= nsum; mean.rsp /= nsum; mean.rdp /= nsum; } memset(&sum, 0, sizeof sum); nsum = 0; break;
    case 1: put(0, md.pal_tv ? "50HZ" : "60HZ", LABEL); heads(even, "CPU68KZ80DRWSNDNEWRSPRDP"); show_line(0); break;
    case 2: times(&mean, WHITE); show_line(1); break;
    case 3: times(&live.slow, YELLOW); show_line(2); break;
    case 4: if (counts(&mean, WHITE) < 32) { u32 l = jit_code_left() >> 10; if (mark) put(31, mark < 0 ? "PACK" : "FLUSH", mark < 0 ? CYAN : MAGENTA); else num(35, l, l < 128 ? RED : WHITE), put(36, "K", LABEL); } show_line(3); break;
    case 5: if (counts(&live.slow, YELLOW) < 32 && (live.slow.flushed || live.slow.packed)) put(31, live.slow.flushed ? "FLUSH" : "PACK", live.slow.flushed ? MAGENTA : CYAN); show_line(4); break;
    case 6: { int x = field(0, "DROP", live.repeated, live.repeated ? RED : WHITE); x = field(x, "LATE", live.late, live.late ? YELLOW : WHITE); x = field(x, "SKIP", live.out, live.out ? RED : WHITE); x = field(x, "AUDIO", live.gaps, live.gaps ? RED : WHITE); field(x, "BUF", live.store < 0 ? 0 : live.store, live.store < 1 ? RED : WHITE); show_line(5); }
    }
}
static void graph(const pic_t *p, int repeated) {       // a column for each picture, over the oldest: the processor's time; a blue dot: the RSP's
    if (p->counts) { sum.no = p->no; sum.cpu += p->cpu; sum.z80 += p->z80; sum.lists += p->lists; sum.sound += p->sound; sum.made += p->made; sum.rsp += p->rsp; sum.rdp += p->rdp; sum.pieces += p->pieces; sum.faults += p->faults; if (p->ints > sum.ints) sum.ints = p->ints; if (p->colours > sum.colours) sum.colours = p->colours; nsum++; }
    static int x; static u8 before[LEVELS]; u32 k = (11u << 22) / budget; int c = (p->cpu > 40000000 ? 40000000 : p->cpu) * k >> 22, r = (p->rsp > 40000000 ? 40000000 : p->rsp) * k >> 22, colour = p->cpu * 4 < budget * 3 ? GREEN : p->cpu < budget ? YELLOW : RED;
    volatile u8 *a = (u8 *)UncachedAddr(tex) + (GRAPH + LEVELS - 1) * PITCH + 4 + (x >> 1); if (r >= LEVELS) r = LEVELS - 1;
    for (int y = 0; y < LEVELS; y++, a -= PITCH) {      // (11 of the 14 dots are the whole time)
        int v = y == r && p->rsp ? BLUE : y <= c ? colour : y == LEVELS - 1 && p->flushed ? MAGENTA : y == LEVELS - 1 && p->packed ? CYAN : repeated ? DARK : y == 11 ? LINE : BACK;
        if (x & 1) a[0] = before[y] << 4 | v; else { a[0] = v << 4; before[y] = v; if (x < COLS * 6 - 2) a[1] = 0; }
    }
    if (++x == COLS * 6) x = 0;
}
static void table_line(int k) {
    if (!k) put(0, md.pal_tv ? "SLOWEST FRAMES - PERCENT OF 1/50 S" : "SLOWEST FRAMES - PERCENT OF 1/60 S", WHITE);
    else if (k == 1) put(0, "NR", LABEL2), put(6, "FRAME", LABEL), heads(tight, "CPU68KZ80DRWSNDNEWRSPDRP");
    else {
        static span_t whole; const span_t *s = k < ROWS + 2 ? k - 2 == at ? &span : &row[k - 2] : &whole; if (k == ROWS + 2) whole = all, join(&whole, &span); const pic_t *p = &s->slow; if (k == ROWS + 2) put(0, "ALL", LABEL2); else if (s->nr >= 0 && s->n) num(1, s->nr % 100, k - 2 == at ? GREEN : LABEL2);
        if (s->n) {
            u32 v[8] = { percent(p->cpu), percent(cpu68k_time(p)), percent(p->z80), percent(p->lists), percent(p->sound), percent(p->made), percent(p->rsp), s->repeated > 999 ? 999 : s->repeated };
            num(8, p->no % 1000000, LABEL2); for (int i = 0; i < 8; i++) num(tight[i], v[i], i == 7 ? v[7] ? RED : LABEL : v[i] >= 100 ? RED : i ? WHITE : YELLOW);
        }
    }
    show_line(k);
}

// ---- counting ----
static void print(const span_t *s, int part) {
    const pic_t *p = &s->slow; if (!s->n) return; if (part) debugf("slowest of part %d: ", s->nr); else debugf("slowest of ten seconds %d: ", s->nr);
    debugf("picture %ld, cpu %ldk of %ldk = 68000 %ldk, Z80 %ldk, lists %ldk, sound %ldk, new code %ldk; RSP %ldk of %ldk, RDP %ldk; pieces %d faults %d, line interrupts %d, colours %d%s%s; longest: cpu %ldk RSP %ldk RDP %ldk; late %ld, repeated %ld, left out %ld, sound gaps %ld, store %d, flushes %ld, packs %ld\n",
        p->no, p->cpu * 2 / 1000, budget * 2 / 1000, cpu68k_time(p) * 2 / 1000, p->z80 * 2 / 1000, p->lists * 2 / 1000, p->sound * 2 / 1000, p->made * 2 / 1000, p->rsp * 4 / 3000, budget * 4 / 3000, p->rdp * 4 / 3000, p->pieces, p->faults, p->ints, p->colours,
        p->flushed ? ", flush" : "", p->packed ? ", pack" : "", s->cpu * 2 / 1000, s->rsp * 4 / 3000, s->rdp * 4 / 3000, s->late, s->repeated, s->out, s->gaps, s->store, s->flushes, s->packs);
}
// GENBENCH60's tools (bench/tools.c) and the meters talk through a few words of its memory; where they are is told at the start of it.
static u16 *box(u8 *ram) { u32 a = *(u16 *)(ram + 118); u16 *m = (u16 *)(ram + a); return *(u32 *)ram == 0x42454e43 && a && !(a & 1) && a <= 65536 - 34 && *m == 0x4442 ? m : 0; }
static u16 most(u32 v) { return v > 65535 ? 65535 : v; }
static u16 mille(u32 ticks) { return ticks > 4000000 ? 9999 : ticks * 1000 / budget; }

static COLD void talk(u16 *m, const pic_t *p, int store) {
    span_t l = before; join(&l, &span); m[4] = mille(p->cpu); m[5] = mille(p->rsp); m[6] = mille(p->rdp); m[7] = mille(l.cpu); m[8] = mille(l.rsp); m[9] = mille(l.rdp);
    m[10] = most(l.repeated); m[11] = most(l.late); m[12] = most(l.out); m[13] = most(l.gaps); m[14] = store; m[15] = 1; m[16] = l.store; m[3]++;
}
static COLD void from_zero(void) { clear(&before, 0); clear(&all, 0); clear(&span, span.nr); for (int i = 0; i < ROWS; i++) clear(&row[i], -1); }
enum { TENS = 256, TOOL = 1 << 24 };
static COLD void next_span(int k, int was) {       // k: the part, from TENS: ten seconds of another game, from TOOL: one of GENBENCH60's tools
    if (was < 0) { budget = TICKS_PER_SECOND / (md.pal_tv ? 50 : 60); from_zero(); show_page(METERS); }
    else { if (at >= 0 && span.n > 15) print(&span, was < TENS), row[at] = span; join(&all, &span); if (k < TENS || k >= TOOL) clear(&before, 0); else join(&before, &span); }     // (a few pictures are the way from one page to another)
    at = k < ROWS ? k : k >= TENS && k < TOOL ? (k - TENS) % ROWS : -1; clear(&span, k < TENS ? k + 1 : k - TENS);
    hidden = k >= TOOL && k != TOOL + 4; over_on = page != OFF && !hidden;        // GENBENCH60's tools have something to say at that place, but for the tests of the long run; Z brings the meters back
}
static COLD void wrong(const u32 *d, int late, const pic_t *p) { span.repeated += d[0]; span.out += d[1]; span.gaps += d[2]; span.late += late > 0; span.flushes += p->flushed; span.packs += p->packed; }
static COLD void press(int z) {
    static int held; if (z) { if (++held == 15) from_zero(); return; }
    if (held && held < 15) { if (hidden && page) hidden = 0, over_on = 1; else show_page(page == TABLE ? OFF : page + 1); } held = 0;
}

// Between two pictures: the last one is done, but what the RSP and the RDP do for it may not be. So those times are added, and
// it is counted, when the next one has come.
void debug_picture(u32 no, u32 used, int late, int store, const u32 *count, u8 *ram) {
    u32 t0 = TICKS_READ(); static u32 was[3], ints, flushes, npacks; static int key = -1, reset; pic_t *n = &now, *p = &pics[!odd];
    n->no = no; n->cpu = used; n->ints = debug_ints - ints; ints = debug_ints; n->flushed = jit_flushes != flushes; flushes = jit_flushes; n->packed = packs != npacks; npacks = packs;
    p->rsp = rcp_was[1] + (!p->drawn ? 0 : n->drawn ? rcp_was[0] : rcp_ticks[0]); p->rdp = !p->drawn ? 0 : n->drawn ? rcp_was[2] : rcp_ticks[2];
    if (p->counts) { span.n++; if (longest(p) > longest(&span.slow)) span.slow = *p; if (p->cpu > span.cpu) span.cpu = p->cpu; if (p->rsp > span.rsp) span.rsp = p->rsp; if (p->rdp > span.rdp) span.rdp = p->rdp; }
    int bench = *(u32 *)ram == 0x42454e43, k = bench ? ram[5] : TENS + no / (md.pal_tv ? 500 : 600), counts = 1; u16 *m = bench ? box(ram) : 0;
    static u16 frame; u16 f = *(u16 *)(ram + 6); int anew = bench && !m && !k && !key && f < frame; frame = f;      // (the title says 0 like the first part, but begins to count anew with that)
    static int tools; if (m) { if (m[1] >> 8) k = TOOL + (m[1] >> 8) + (m[1] & 2) * 8; if (m[1] & 1) counts = 0; anew = m[2] != reset || (!tools && !at); reset = m[2]; }      // (2: a page, not a test; from the title nothing is kept)
    tools = m != 0;
    if (anew) counts = 0, join(&all, &span), clear(&before, 0), clear(&span, span.nr);
    if (k == 8 && (key == 16 || key == TOOL + 8)) k = TOOL + 8;      // (the results after the last part say 8 too)
    if (k != key) { if (bench | key < 0) counts = 0; next_span(k, key); key = k; }
    u32 d[3]; for (int i = 0; i < 3; i++) d[i] = count[i] >= was[i] ? count[i] - was[i] : count[i], was[i] = !bench && no % 60 == 0 ? 0 : count[i];     // (main.c sets them to zero, then in other games, with the part in this one)
    if (counts) { if (store < span.store) span.store = store; if (d[0] | d[1] | d[2] | late > 0 | n->flushed | n->packed) wrong(d, late, n); }
    n->counts = counts; if (m) talk(m, p, store);
    if (!(no & 3)) press(joypad_get_buttons_held(JOYPAD_PORT_1).z);
    if (over_on) { if (page == METERS) graph(p, d[0]), meters(no & 15); else table_line(no % LINES_); }
    odd ^= 1; now.drawn = 0; now.colours = 0; counters(base);
    u32 o = TICKS_READ() - t0; own_ticks += o; if (o > own_most) own_most = o;
    if (no % 600 == 0) { debugf("the meters: cpu avg %ldk most %ldk, RDP %ldk; page %d; Z80 runs %ld a picture\n", own_ticks / 300 / 1000, own_most * 2 / 1000, over_ticks * 4 / 3000, page, z80_runs / 600); own_ticks = own_most = z80_runs = 0; }
}

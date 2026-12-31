// Speed and picture test game for the Mega Drive: a tour of what games ask of the machine and of the tricks they played on it,
// then a playable level. Parts 1 to 9 ask for the same work in every version; parts 10 to 17 are the tricks.
// Every part shows how much of a frame the 68000 needed for it, and leaves its results at the start of RAM.
#include "art.h"
typedef unsigned char u8; typedef signed char s8; typedef unsigned short u16; typedef short s16; typedef unsigned long u32; typedef long s32;
#define DATA (*(volatile u16 *)0xc00000)
#define DATAL (*(volatile u32 *)0xc00000)
#define CTRL (*(volatile u16 *)0xc00004)
#define CTRLL (*(volatile u32 *)0xc00004)
#define HV (*(volatile u16 *)0xc00008)
#define PAD ((volatile u8 *)0xa10003)
#define SR(v) __asm__ volatile("move.w %0, %%sr" : : "di"((u16)(v)) : "cc")
#define VW(a) (0x40000000ul | (u32)((a) & 0x3fff) << 16 | (a) >> 14)
#define VR(a) ((u32)((a) & 0x3fff) << 16 | (a) >> 14)
enum { T_FONT = 0, T_FG = 0x80, T_BG = 0x100, T_SPR = 0x300, T_CUBE = 0x400, T_HERO = 0x55c, WIN = 0xb000, PA = 0xc000, FREE = 0xd000, PB = 0xe000, SAT = 0xf000, HS = 0xf400 };
enum { P0 = 0, P1 = 0x2000, P2 = 0x4000, P3 = 0x6000, PRIO = 0x8000 };
#define PARTS 17
#define OLD 9        // their results have the first place in RAM
enum { IDLE = 0, RUN = 8, RISE = 20, FLIP = 22, FALL = 30, SKID = 32, HURT = 33, WAVE = 34, BACK = 40, FRONT = 48, PLANE = 56 };        // the hero's pictures
enum { S_BALL = 0, S_LIGHT = 16, S_DARK = 32, S_DRONE = 48, S_MINI = 96, S_COIN = 104, S_SPARK = 120, S_LAMP, S_BUG, S_STAR = 158, S_BLOB = 161, S_MORE = 165 };
enum { DAY, SUNSET, NIGHT, EMBER, ROUND };
#ifndef FRAMES
#define FRAMES 240
#define TITLE 120
#endif
typedef struct { u16 avg, max, lost, score; u32 check; } res_t;
// Compiled three times: as the tour; with TOOLS, for the same tests one by one from the menu that START opens; and, up to the
// first part, as the ground that the tools' own pages stand on (tools.c). In the tour the words in capitals below are nothing:
// what it asks of the machine has to stay the same. HOOK calls a function that leaves all registers alone.
struct results { u32 magic; u16 part, frame; res_t r[OLD]; u16 done, vram; res_t x[PARTS - OLD]; };
#if defined TOOLS || defined PAGES
extern struct results out; extern volatile u16 vints; extern const u16 *hlist; extern u16 hnext, hintram[3], hskip, maxat, pick, shows; extern u8 rows;
#define ROWS rows
#else
struct results out __attribute__((section(".data"))) = { 0 };
volatile u16 vints; const u16 *hlist; u16 hnext, hintram[3], hskip;
#define ROWS 2
#endif
#ifdef PAGES
#define SHOWN if (0)
#else
#define SHOWN
#endif
// the slowdown scenes (slow.c), only in the menu. Their numbers follow the tour's, the level's (17) and the result page's (18)
enum { SLOW = 19, SLOWS = 12 };
#if defined TOOLS || defined PAGES
static const char *const slow_names[SLOWS] = { "IRQ EVERY LINE", "LONG FILL", "IDLE LOOP", "WRITE PER LINE", "STATUS READS", "STREAMING", "UNROLLED CODE", "NEW SCENES", "SELF-MODIFYING", "Z80 BUS", "FM BUSY FLAG", "TAGGED ADDRESS" };
#endif
#ifdef TOOLS
#define main tests
#define HOOK(f) __asm__ volatile("jsr " #f "_" : : : "memory")
#define WORST maxat = tick_
#define SHOWS shows = hbuf
#define RUN(n) if (pick == n)
#define STRAIGHT if (pick != 99) goto parts
#define LEVEL play(0, 0)
#else
#define HOOK(f)
#define WORST
#define SHOWS
#define RUN(n)
#define STRAIGHT
// as long as the call of play() that was here, so that everything behind it stays where it always was: the N64's speed depends on
// places. An odd way to jump, for the reason that boot.s has with its exceptions
#define LEVEL __asm__ volatile("pea (tools + 0x1000000).l\n rts\n nop\n nop" : : : "memory", "d0", "d1", "a0", "a1")
#endif
extern const u8 z80_code[], z80_code_end[], font[], fg[], bg[], spr[], hero[], large[], boss[], fire[], ship[], logo[], lv[], level[], coinrow[], road[], roadspr[], spheres[], hall[], pillar[], city[], chase[], rock[], above[], shoredir[], picture[], arc[], song[]; extern const s8 sine[];
extern const u16 bgmap[], shipmap[], logomap[], blk[], look[], roadmap[], roadz[], hallmap[], pillarmap[], period[], citymap[], chasemap[], chasez[], floor[], groundmap[], pictile[], pals[], fade[], skies[]; extern void hint(void), hint2(void);
static res_t *res; static s16 pose, posed; static union { u16 w[3600]; u32 l[1800]; u8 b[7200]; } buf;      // buf: pictures and maps made by the processor
static u16 satn, sat[80 * 4], hs[448], vs[40], rast[2][512], pad, padold; static u16 part, tick_, over; static u32 lines; static int hbuf;
// 32 bit division, as the compiler calls it
u32 __udivsi3(u32 a, u32 b) { u32 q = 0, r = 0; if (!(b >> 16) && !(a >> 16)) return (u16)a / (u16)b; for (int i = 32; i--; ) { r = r << 1 | a >> 31; a <<= 1; q <<= 1; if (r >= b) { r -= b; q |= 1; } } return q; }
s32 __divsi3(s32 a, s32 b) { u32 q = __udivsi3(a < 0 ? -a : a, b < 0 ? -b : b); return (a ^ b) < 0 ? -q : q; }
u32 __umodsi3(u32 a, u32 b) { return a - __udivsi3(a, b) * b; }
s32 __modsi3(s32 a, s32 b) { return a - __divsi3(a, b) * b; }
static inline s16 divs(s32 a, s16 b) { __asm__("divs.w %1, %0" : "+d"(a) : "d"(b) : "cc"); return a; }
static inline u16 divu(u32 a, u16 b) { __asm__("divu.w %1, %0" : "+d"(a) : "d"(b) : "cc"); return a; }
static inline u32 mulu(u16 a, u16 b) { u32 r; __asm__("mulu.w %2, %0" : "=d"(r) : "0"(a), "d"(b) : "cc"); return r; }
static inline u16 modu(u32 a, u16 b) { __asm__("divu.w %1, %0\n swap %0" : "+d"(a) : "d"(b) : "cc"); return a; }
extern const s16 fine[];      // a turn in 1024 steps, 8 times as exact as sine: what goes round slowly or far out would jump otherwise
#define FINE(n) fine[(n) & 1023]
static u32 seed; static u16 rnd(void) { seed = seed * 0x41c6u + 0x3039 + (seed >> 16); return seed >> 8; }

static void reg(u16 r, u16 v) { CTRL = 0x8000 | r << 8 | v; }
static void busy(void) { while (CTRL & 2) ; }
static void dma(const void *s, u32 to, u16 words) {     // to: the command for the destination
    u32 a = (u32)s >> 1; CTRL = 0x8f02; CTRL = 0x9300 | (words & 255); CTRL = 0x9400 | words >> 8; CTRL = 0x9500 | (a & 255); CTRL = 0x9600 | (a >> 8 & 255); CTRL = 0x9700 | (a >> 16 & 127);
    volatile u16 h[2]; h[0] = to >> 16; h[1] = to | 0x80; CTRL = h[0]; CTRL = h[1];
}
static void fill(u16 a, u16 len, u8 v) { busy(); CTRL = 0x8f01; CTRL = 0x9300 | (len & 255); CTRL = 0x9400 | len >> 8; CTRL = 0x9780; CTRLL = VW(a) | 0x80; DATA = v << 8 | v; }
static void copy(u16 from, u16 to, u16 len) { busy(); CTRL = 0x8f01; CTRL = 0x9300 | (len & 255); CTRL = 0x9400 | len >> 8; CTRL = 0x9500 | (from & 255); CTRL = 0x9600 | from >> 8; CTRL = 0x97c0; CTRLL = (u32)(to & 0x3fff) << 16 | 0xc0 | to >> 14; }
static void text(u16 plane, int x, int y, const char *s, u16 at) { CTRL = 0x8f02; CTRLL = VW((u16)(plane + (y * 64 + x) * 2)); while (*s) DATA = at + *s++ - 32; }
static char nb[12];
static const char *num(u16 v, int d) { nb[d] = 0; while (d--) { nb[d] = '0' + modu(v, 10); v = divu(v, 10); } return nb; }
static const char *hex(u32 v, int d) { nb[d] = 0; while (d--) { nb[d] = "0123456789ABCDEF"[v & 15]; v >>= 4; } return nb; }
static void spr_(int x, int y, u16 size, u16 at) { if (satn >= 80) return; u16 *s = &sat[satn++ * 4]; s[0] = y + 128; s[1] = size << 8 | satn; s[2] = at; s[3] = (x + 128) & 511; }
static u16 rdpad(void) {       // 0 up 1 down 2 left 3 right 4 B 5 C 6 A 7 start
    PAD[0] = 0x40; __asm__ volatile("nop\n nop\n nop"); u16 a = PAD[0]; PAD[0] = 0; __asm__ volatile("nop\n nop\n nop"); u16 b = PAD[0]; PAD[0] = 0x40; return ~((a & 0x3f) | (b & 0x30) << 2) & 0xff;
}
static u16 line(void) { u16 v = HV >> 8; return v >= 0xe0 ? v - 0xe0 : v + 38; }     // lines since the picture's end

// Between two parts the picture is off and all colours are black. The next part's first picture is shown when it is complete: at the
// end of its first next(), by show(). Until then its line interrupts wait too, or their colours would show.
static u16 set_, shown;
static void colors(int set) { dma(pals + set * 64, 0xc0000000, 64); }
static void dark(void) {
    if (!shown) return;
    if (line() > 30) { vints = 0; while (!vints) ; }     // not in the middle of a picture
    SR(0x2700); reg(1, 0x34); CTRL = 0x8f02; CTRLL = 0xc0000000; for (int i = 0; i < 32; i++) DATAL = 0;
    shown = 0;
}

// All but the colours a part may have as its background go ahead in the dark; in the next blank only those are left to do, since
// a part's own copies fill the rest of it.
static __attribute__((noinline)) void show(void) {
    const u32 *p = (const u32 *)(pals + set_ * 64); colors(set_); CTRLL = 0xc0000000; DATAL = 0; CTRLL = 0xc0200000; DATAL = 0;
    vints = 0; while (!vints) ; vints = 0;
    SR(0x2300);     // a line interrupt left waiting comes now, before the list is set
    CTRLL = 0xc0000000; DATAL = p[0]; CTRLL = 0xc0200000; DATAL = p[8]; reg(1, 0x74); hnext = rast[hbuf][0]; hlist = rast[hbuf] + 1; shown = 1;
}

// the end of a frame's work; returns in the next vertical blank, with sprites sent
static void next(void) {
    u16 n = vints, l = n ? 262 : line(); over += n; lines += l; if (l > res->max) { res->max = l; WORST; } HOOK(control);
    vints = 0; while (!vints) ; vints = 0;     // a late one waits for the next blank, or its copies would run into the picture
    if (satn) sat[satn * 4 - 3] &= 0xff00; else sat[0] = sat[1] = sat[2] = sat[3] = 0;
    dma(sat, VW(SAT), satn ? satn * 4 : 4); satn = 0; if (pose != posed) { dma(hero + pose * 1152ul, VW(T_HERO * 32), 576); posed = pose; } hnext = rast[hbuf][0]; hlist = rast[hbuf] + 1; SHOWS;
    if (!(tick_ & 7)) { u16 a = line(); SHOWN { text(WIN, 28, 1, num(l, 3), PRIO); text(WIN, 37, 1, num(over, 3), PRIO); } (void)a; if (!shown) show(); }
    tick_++; out.frame = tick_; padold = pad; pad = rdpad();
}
static void load(const void *s, u16 tile, u16 n) { dma(s, VW((u16)(tile * 32)), n * 16); }
static void handler(void (*h)(void)) { *(u16 *)hintram = 0x4ef9; *(void (**)(void))(hintram + 1) = h; }      // a jump, as many games have it
// the hero, 48 x 48, feet on the lower edge; a new picture is sent in the next blank
static void hero_(int x, int y, u16 n, u16 at) {
    pose = n; at += P2 | T_HERO; if (at & 0x800) { spr_(x + 16, y, 15, at); spr_(x, y, 7, at + 16); spr_(x + 16, y + 32, 13, at + 24); spr_(x, y + 32, 5, at + 32); }
    else { spr_(x, y, 15, at); spr_(x + 32, y, 7, at + 16); spr_(x, y + 32, 13, at + 24); spr_(x + 32, y + 32, 5, at + 32); }
}
static void clear(int set) {
    dark(); SR(0x2700); handler(hint); pose = posed = -1; set_ = set; reg(0, 4); reg(1, 0x34); reg(11, 0); reg(12, 0x81); reg(17, 0); reg(18, ROWS);
    fill(PA, 0x1000, 0); fill(PB, 0x1000, 0); fill(WIN, 0x1000, 0); fill(HS, 0x400, 0); busy(); CTRL = 0x8f02; for (int i = 0; i < 40; i++) vs[i] = 0; CTRLL = 0x40000010; for (int i = 0; i < 20; i++) DATAL = 0;
    for (int i = 0; i < 512; i++) rast[0][i] = rast[1][i] = 0; satn = 0; CTRLL = VW(SAT); DATAL = 0; DATAL = 0; load(font, T_FONT, 96); load(fg, T_FG, 82); load(bg, T_BG, N_BG); load(spr, T_SPR, S_MORE);
}
static void far_(void) { CTRL = 0x8f02; for (int y = 0; y < 32; y++) { CTRLL = VW(PB + y * 128); const u16 *s = bgmap + (y < 28 ? y : y < 30 ? y - 4 : 0) * 64; for (int x = 0; x < 64; x++) DATA = *s++ + (P1 | T_BG); } }
static void map(u16 plane, int x, int y, int w, int h, const u16 *s, u16 at) { CTRL = 0x8f02; for (int j = 0; j < h; j++) { CTRLL = VW((u16)(plane + ((y + j) * 64 + x) * 2)); for (int i = 0; i < w; i++) DATA = *s++ + at; } }
static void sync(void) { vints = 0; while (!vints) ; vints = 0; }       // what was prepared until now doesn't count
static void begin(int n, const char *name) {
    part = n; res = n < OLD ? &out.r[n] : &out.x[n - OLD]; out.part = n; over = 0; lines = 0; tick_ = 0; seed = 1234 + n; res->max = 0;
    text(WIN, 1, 1, num(n + 1, 2), PRIO); text(WIN, 3, 1, "/17", PRIO); text(WIN, 7, 1, name, PRIO); text(WIN, 23, 1, "LINE     DROP", PRIO); HOOK(hud);
    SR(0x2500); sync();
}
static u32 sum(u16 a, u16 words) { u32 c = 0; CTRL = 0x8f02; CTRLL = VR(a); while (words--) c = (c << 1 | c >> 31) + DATA; return c; }
static void end(u16 score, u32 check) { res_t *r = res; r->avg = lines / FRAMES; r->lost = over; r->score = score; r->check = check; }
static void block(u16 *d, const u16 *b) { d[0] = b[0]; d[1] = b[1]; }
static const char *const names[PARTS] = { "PROCESSOR", "COPYING", "80 SPRITES", "LINE SCROLL", "COLUMN SCROLL", "LINE INTERRUPTS", "SHADOW LIGHT", "GAME", "ALL AT ONCE",
    "3D ROAD", "3D HALL", "TILTING", "FIRE AND ARMS", "SEARCHLIGHT", "CHASE", "ROTATION", "MORE COLORS" };
#ifndef PAGES
// 1: sums, turns, sorting; as many rounds a frame as fit
static s16 pts[48][3]; static u16 list[64];
static void p_cpu(void) {
    clear(0); far_(); begin(0, "PROCESSOR"); reg(7, 16); u16 rounds = 0; u32 crc = 0;
    for (int i = 0; i < 48; i++) { u16 a = i * 27, b = i * 5 + 4; pts[i][0] = sine[a & 255] * sine[b & 127] >> 5; pts[i][1] = sine[(a + 64) & 255] * sine[b & 127] >> 5; pts[i][2] = sine[(b + 64) & 255] * 4; }     // in 8ths
    for (int f = 0; f < FRAMES; f++) {
        s16 c = sine[(f + 64) & 255], s = sine[f & 255], c2 = sine[(f * 2 + 64) & 255], s2 = sine[f * 2 & 255];
        for (int i = 0; i < 48; i++) {
            s16 x = ((s32)pts[i][0] * c - (s32)pts[i][2] * s) >> 7, z = ((s32)pts[i][0] * s + (s32)pts[i][2] * c) >> 7, y = ((s32)pts[i][1] * c2 - (s32)z * s2) >> 7; z = ((s32)pts[i][1] * s2 + (s32)z * c2) >> 7;
            s16 d = 1600 + z; spr_(156 + divs((s32)x * 280, d), 116 + divs((s32)y * 280, d), 0, (z < 0 ? PRIO | P2 : P3) | (T_SPR + S_LAMP));
        }
        while (!vints && line() < 233) {
            for (int i = 0; i < 16; i++) list[i] = rnd();
            for (int i = 1; i < 12; i++) { u16 v = list[i]; int k = i; while (k && list[k - 1] > v) { list[k] = list[k - 1]; k--; } list[k] = v; }
            for (int i = 0; i < 16; i++) { crc ^= list[i]; for (int k = 0; k < 2; k++) crc = crc & 1 ? crc >> 1 ^ 0xedb88320ul : crc >> 1; }
            crc += divu(list[3], (list[5] & 255) + 1) + (u32)list[7] * list[9]; rounds++;
        }
        next(); if (!(f & 7)) { text(PA, 13, 24, "ROUNDS ", P0); text(PA, 20, 24, num(rounds, 5), P0); }
    }
    end(rounds, crc);
}
// 2: 7 KB of new picture every frame, and the chip's own fill and copy
static void p_dma(void) {
    clear(1); u16 m = 0; CTRL = 0x8f02;
    for (int y = 0; y < 14; y++) { CTRLL = VW(PA + ((y + 7) * 64 + 12) * 2); for (int x = 0; x < 16; x++) DATA = P3 | (T_CUBE + y * 16 + x); }
    for (int y = 0; y < 28; y++) { CTRLL = VW(PB + y * 128); for (int x = 0; x < 64; x++) DATA = P1 | (T_FG + 56 + (x & 3) + (y & 3) * 4); }
    begin(1, "COPYING");
    for (int f = 0; f < FRAMES; f++) {
        dma(large + (f >> 1 & 15) * 7168, VW(T_CUBE * 32), 3584); u16 l = line(); if (l > m) m = l;
        fill(FREE, 0x200, f); copy(FREE + 0x100, FREE + 0x400, 0x100); copy(T_CUBE * 32 + (f & 63), FREE + 0x800, 0x80); busy(); CTRL = 0x8f02;
        CTRLL = VW(FREE + 0xa00); const u32 *s = (const u32 *)bg + (f & 63); for (int i = 0; i < 128; i++) DATAL = *s++;
        next();
    }
    dark(); end(m, sum(FREE, 0x600));
}
// 3: 80 sprites, more than the chip can show on some lines
static struct { s16 x, y, dx, dy; } o[80];
static void p_spr(void) {
    clear(2); far_(); begin(2, "80 SPRITES"); reg(7, 16);
    static const u8 size[4] = { 15, 11, 5, 5 }, base[4] = { S_BALL, S_DRONE, S_COIN, S_MINI }, step[4] = { 0, 12, 4, 4 }, steps[4] = { 0, 3, 3, 1 }; static const u16 pal[4] = { P2, P3, P2, P3 };
    for (int i = 0; i < 80; i++) { o[i].x = modu(rnd(), 288) << 4; o[i].y = (modu(rnd(), 170) + 16) << 4; u16 r = rnd(); o[i].dx = r & 1 ? 16 : -16; if (r & 2) o[i].dx *= 2; r = rnd(); o[i].dy = r & 1 ? 16 : -16; if (r & 2) o[i].dy *= 2; }      // whole dots a picture
    sync();
    for (int f = 0; f < FRAMES; f++) {
        u16 at[4]; for (u16 k = 0; k < 4; k++) { at[k] = pal[k] | (T_SPR + base[k]); for (u16 n = f >> 3 & steps[k]; n--; ) at[k] += step[k]; }
        u16 *d = sat; s16 *q = &o[0].x;
        for (u16 i = 1; i <= 80; i++, q += 4) {
            s16 x = q[0] += q[2], y = q[1] += q[3]; if (x < -128 || x > 4736) q[2] = -q[2]; if (y < 128 || y > 3200) q[3] = -q[3];
            u16 k = i & 3; *d++ = (y >> 4) + 128; *d++ = size[k] << 8 | i; *d++ = at[k] | (q[2] < 0 ? 0x800 : 0) | (i & 16 ? 0x1000 : 0); *d++ = (x >> 4) + 128;
        }
        satn = 80; next();
    }
    dark(); end(CTRL >> 5 & 3, sum(SAT, 320));
}
static void grid(u16 at) { CTRL = 0x8f02; for (int y = 0; y < 32; y++) { CTRLL = VW(PA + y * 128); for (int x = 0; x < 64; x++) DATA = (x >> 2 ^ y >> 2) & 1 ? at | (T_FG + (x & 3) + (y & 3) * 4) : 0; } }
static void pistons(void) { CTRL = 0x8f02; for (int y = 0; y < 32; y++) { CTRLL = VW(PA + y * 128); for (int x = 0; x < 64; x++) { int k = (y + (x >> 1) * 5) & 31, a = x & 1; DATA = k < 2 ? T_FG + 72 + k * 2 + a : k < 14 ? T_FG + 76 + a : k < 16 ? T_FG + 78 + (k - 14) * 2 + a : 0; } } }
// 4: both planes moved line by line
static void p_lines(void) {
    clear(3); far_(); grid(P0); reg(11, 3); begin(3, "LINE SCROLL"); reg(7, 16);
    for (int f = 0; f < FRAMES; f++) {
        dma(hs, VW(HS), 448); u16 *d = hs; u16 a = f * 2, b = f * 3; for (int y = 0; y < 224; y++) { *d++ = f + (sine[a++ & 255] >> 2); *d++ = (sine[b & 255] >> 3) - f; b += 3; }
        next();
    }
    dark(); end(0, sum(HS, 448));
}
// 5: a plane moved column by column. It stays where it is from left to right, or the edges of the columns would cut its pillars;
// the plane behind has the same height in all columns and goes sideways
static void p_cols(void) {
    clear(4); far_(); pistons(); reg(11, 4); begin(4, "COLUMN SCROLL"); reg(7, 16);
    for (int f = 0; f < FRAMES; f++) {
        dma(vs, 0x40000010, 40); CTRL = 0x8f02; CTRLL = VW(HS); DATA = 0; DATA = -f;
        for (int i = 0; i < 20; i++) { vs[i * 2] = sine[(f * 3 + i * 9) & 255] >> 2; vs[i * 2 + 1] = 0; }
        next();
    }
    dark(); end(0, 0);
}
// 6: an interrupt on every line changes a colour and the scroll
static void sky(u16 *d, int f, int wave, int th) { const u16 *c = skies + th * 261; for (int y = 0; y < 232; y++) { *d++ = *c++; *d++ = wave ? sine[(y * 4 + f * 4) & 255] >> 4 : 0; } }
static void sky8(int th) { for (int k = 0; k < 2; k++) for (int i = 0; i < 29; i++) { rast[k][i * 2] = i == 27 ? skies[th * 261] : skies[th * 261 + 232 + i]; rast[k][i * 2 + 1] = 0; } }       // the 28th comes after the picture: it is for the top of the next
static void p_hint(void) {
    clear(5); far_(); begin(5, "LINE INTERRUPTS"); reg(7, 0); reg(10, 0); reg(0, 0x14);
    for (int f = 0; f < FRAMES; f++) { u16 *d = rast[hbuf ^= 1], *s = d; if (f < 2) sky(d, f, 1, ROUND); else { const u16 *q = rast[hbuf ^ 1]; for (int y = 0; y < 224; y++) { *d++ = q[2]; *d++ = sine[(y * 4 + f * 4) & 255] >> 4; q += 2; } d[0] = s[0]; }
        next(); }
    reg(0, 4); dark(); end(0, 0);
}
// 7: shadow and light
static void p_shadow(void) {
    clear(6); far_(); CTRL = 0x8f02; for (int y = 0; y < 28; y++) { CTRLL = VW(PA + y * 128); for (int x = 0; x < 40; x++) DATA = ((x + (y >> 1)) % 10 < 5 ? PRIO : 0) | (y > 22 ? P0 | (T_FG + 16 + (x & 7) + (y - 23) * 8) : 0); }
    reg(12, 0x89); begin(6, "SHADOW LIGHT"); reg(7, 16);
    for (int f = 0; f < FRAMES; f++) {
        for (int i = 0; i < 5; i++) { spr_(144 + (sine[(f * 2 + i * 51) & 255]), 100 + (sine[(f * 3 + i * 51 + 64) & 255] >> 1), 15, P3 | (T_SPR + 16)); spr_(144 + (sine[(f + i * 51) & 255]), 100 - (sine[(f + i * 51 + 64) & 255] >> 1), 15, P3 | PRIO | (T_SPR + 32)); }
        for (int i = 0; i < 8; i++) spr_(20 + i * 36, 90 + (sine[(f * 4 + i * 20) & 255] >> 2), 15, P2 | (i & 1 ? PRIO : 0) | T_SPR);
        next();
    }
    dark(); end(0, 0);
}
// 8: the level: runner, beetles, coins, sparks; layers at different speeds, a sky of colours by line interrupts
static s32 px, py; static s16 vx, vy, cam, lastcol; static u16 coins, ground; static struct { s16 x, y, dx, dy; u16 n; } sp[24]; static struct { s16 x, y, dx; u16 live; } en[10]; static u8 got[256]; static u16 spn;
static u16 at(s16 x, s16 y) { if (y < 0) return 0; u16 r = y >> 4; return r > 13 ? 0 : level[(x >> 4 & 255) * 14 + r]; }
static int solid(s16 x, s16 y) { u16 b = at(x, y); return b >= 1 && b <= 5; }
static void column(s16 c) {     // of 8 dots
    u16 b[28]; const u16 *l = &look[(c >> 1 & 255) * 14]; const u8 *t = (const u8 *)(blk + (c & 1) * 2); for (int i = 0; i < 14; i++) block(&b[i * 2], (const u16 *)(t + l[i]));
    CTRL = 0x8f80; CTRLL = VW(PA + (c & 63) * 2); for (int i = 0; i < 28; i++) DATA = b[i]; CTRL = 0x8f02;
}
static void burst(s16 x, s16 y) { for (int i = 0; i < 6; i++) { int k = spn++ % 24; sp[k].x = x << 4; sp[k].y = y << 4; sp[k].dx = (rnd() & 63) - 32; sp[k].dy = -(s16)(rnd() & 63); sp[k].n = 24; } }
#define HH 40       // the hero's height; the picture around the 24 x 40 dots that count is 48 x 48
// back on firm ground, close to it: one who falls in from above while running ends in the same gap again
static void reborn(void) {
    s16 x = cam > 40 ? cam + 60 : 40, y = 184; for (int i = 0; i < 12 && !(solid(x, 216) && solid(x + 23, 216)); i++) x += 8;
    while (y > 0 && (solid(x + 4, y + HH - 1) || solid(x + 19, y + HH - 1))) y -= 8;
    px = (s32)x << 8; py = (s32)y << 8; vx = vy = 0;
}
static __attribute__((noipa)) u16 play(int demo, int frames) {
    clear(7); far_(); load(lv, T_CUBE, N_LV < 224 ? N_LV : 224); if (N_LV > 224) load(lv + 224 * 32, T_FG, N_LV - 224); reg(11, 3); cam = 0; coins = 0; px = 40l << 8; py = 100l << 8; vx = vy = 0; spn = 0; for (int i = 0; i < 256; i++) got[i] = 0; for (int i = 0; i < 24; i++) sp[i].n = 0;
    for (int i = 0; i < 10; i++) { en[i].x = 200 + i * 150; en[i].y = 0; en[i].dx = -1; en[i].live = 1; } for (int c = 0; c < 42; c++) column(c); lastcol = 41; sky8(DAY);
    begin(7, demo ? "GAME" : "REDDY"); reg(7, 0); reg(10, 7); reg(0, 0x14); u16 turned = 0, flip = 0, hurt = 0, still = 0;
    for (int f = 0; frames ? f < frames : 1; f++) {
        dma(hs, VW(HS), 448); s16 c = (cam >> 3) + 41; if (c > lastcol) column(++lastcol); if (c > lastcol) column(++lastcol);
        u16 b = pad; if (!demo && (b & ~padold & 0x80)) break;
        s16 X = px >> 8, Y = py >> 8;
        if (demo) { b = 8; if (ground && (!solid(X + 20, Y + HH + 2) || solid(X + 22, Y + HH - 6) || at(X + 26, Y + HH - 8) == 6 || (rnd() & 127) == 0)) b |= 0x20; else if (!ground && vy < 0) b |= 0x20; }
        // runner
        if (b & 8) vx += 24; else if (b & 4) vx -= 24; else vx -= vx >> 3; if (vx > 0x300) vx = 0x300; if (vx < -0x300) vx = -0x300;     // whole dots a picture, or the ground would shake
        if (ground && b & 0x70 && (demo || !(padold & 0x70))) { vy = -0x680; ground = 0; turned = 0; } if (vy < -0x200 && !(b & 0x70)) vy = -0x200; vy += 0x40; if (vy > 0x700) vy = 0x700;
        px += vx; if (px < (s32)cam << 8) px = (s32)cam << 8; X = px >> 8; if (vx > 0 && (solid(X + 19, Y + 8) || solid(X + 19, Y + HH - 6))) { px = (s32)(((X + 19) & ~15) - 20) << 8; vx = 0; } if (vx < 0 && (solid(X + 4, Y + 8) || solid(X + 4, Y + HH - 6))) { px = (s32)(((X + 4) & ~15) + 12) << 8; vx = 0; }
        X = px >> 8; py += vy; Y = py >> 8; ground = 0; if (vy >= 0 && (solid(X + 8, Y + HH) || solid(X + 15, Y + HH))) { py = (s32)(((Y + HH) & ~15) - HH) << 8; vy = 0; ground = 1; } if (vy < 0 && (solid(X + 8, Y) || solid(X + 15, Y))) vy = 0;
        Y = py >> 8; if (Y > 230) reborn(); if (at(X + 12, Y + HH - 4) == 6) { burst(X, Y + 20); vy = -0x500; hurt = 24; }
        if (b & 8) flip = 0; else if (b & 4) flip = 0x800; if (hurt) hurt--; turned++; still = ground && vx > -64 && vx < 64 ? still + 1 : 0;
        if (X - cam > 130) { cam = X - 130; if (cam > 3700) cam = 3700; }     // before anything is drawn: sprites and ground have to agree
        hero_(X - cam - 12, Y - 8, hurt ? HURT : !ground ? (vy < -0x380 ? RISE + (turned >> 2 & 1) : vy < 0x280 ? FLIP + (turned >> 1 & 7) : FALL + (turned >> 3 & 1)) : still ? (still < 300 ? IDLE + (f >> 3 & 7) : WAVE + modu(f >> 3, 6)) : (vx > 0 && b & 4) || (vx < 0 && b & 8) ? SKID : RUN + modu((u16)X >> 3, 12), flip);
        // bugs on foot, drones in the air
        for (int i = 0; i < 10; i++) if (en[i].live) {
            s16 x = en[i].x += en[i].dx, y = en[i].y; u16 fly = i & 1;
            if (fly) y = 74 + (sine[(f * 2 + i * 32) & 255] >> 2); else { if (!solid(x + 8, y + 16)) y += 3; else y = ((y + 16) & ~15) - 16; if (solid(x + (en[i].dx < 0 ? 0 : 15), y + 8)) en[i].dx = -en[i].dx; } en[i].y = y;
            if (x - cam < -200 || y > 230) { en[i].x = cam + 340 + i * 40 + (rnd() & 31); en[i].y = 0; continue; }
            if (x - cam > -24 && x - cam < 324) { u16 way = en[i].dx < 0 ? 0x800 : 0; if (fly) spr_(x - cam - 4, y - 8, 11, P3 | (T_SPR + S_DRONE + (f >> 1 & 3) * 12) | way); else spr_(x - cam - 4, y - 7, 10, P3 | (T_SPR + S_BUG + (f >> 2 & 3) * 9) | way); }
            if (X + 18 > x && X + 5 < x + 16 && Y + HH > y && Y < y + 16) { burst(x + 4, y); en[i].x = cam + 380 + i * 32; en[i].y = 0; vy = -0x400; ground = 0; turned = 0; coins++; }
        }
        // coins above the islands
        for (s16 k = cam >> 4; k <= (cam >> 4) + 20; k++) if (coinrow[k & 255] && !got[k & 255]) { s16 x = k << 4, y = coinrow[k & 255]; if (X + 18 > x && X + 5 < x + 16 && Y + HH > y && Y < y + 16) { got[k & 255] = 1; coins++; burst(x + 4, y + 4); } else spr_(x - cam, y, 5, P2 | (T_SPR + S_COIN + ((f >> 3) + k & 3) * 4)); }
        if (demo && !(f & 31)) burst(X + 8, Y + 30);
        for (int i = 0; i < 24; i++) if (sp[i].n) { u16 n = sp[i].n--; sp[i].x += sp[i].dx; sp[i].y += sp[i].dy; sp[i].dy += 4; spr_((sp[i].x >> 4) - cam, sp[i].y >> 4, 0, PRIO | P2 | (T_SPR + S_STAR + (n > 16 ? 0 : n > 8 ? 1 : 2))); }
        // clouds, mountains, wood, lake: at full speed 1/4, 1/2 and 1 dot a picture, so that every layer moves in even steps
        u16 third = divu(cam, 3), *d = hs; s32 lake = (s32)cam << 6; for (int y = 0; y < 224; y++) { *d++ = -cam; if (y < 72) *d++ = -((third + f) >> 3); else if (y < 136) *d++ = -(third >> 1); else if (y < 168) *d++ = -third; else { *d++ = -(lake >> 8); lake += cam; } }
        next(); if (!demo && !(f & 15)) text(WIN, 15, 1, num(coins, 3), PRIO);
    }
    reg(0, 4); return coins;
}
// 9: everything at once: a fast scene that needs nearly all of the machine
static void p_all(void) {
    clear(8); far_(); grid(P0);
    for (int y = 0; y < 8; y++) { CTRLL = VW(PA + ((y + 10) * 64 + 12) * 2); for (int x = 0; x < 16; x++) DATA = PRIO | P3 | (T_CUBE + ((y >> 2) * 4 + (x >> 2)) * 16 + (x & 3) * 4 + (y & 3)); }
    reg(11, 7); reg(12, 0x89); begin(8, "ALL AT ONCE"); reg(7, 0); sky(rast[0], 0, 1, EMBER); sky(rast[1], 0, 1, EMBER); reg(10, 3); reg(0, 0x14); sync();
    for (int f = 0; f < FRAMES; f++) {
        dma(hs, VW(HS), 448); dma(boss + (f >> 1 & 7) * 4096ul, VW(T_CUBE * 32), 2048);
        u16 *d = hs; u16 a = f * 2; for (int y = 0; y < 224; y++) { *d++ = sine[a++ & 255] >> 3; *d++ = -f; }
        for (int i = 0; i < 32; i++) { u16 a = f * 2 + i * 24; spr_(148 + (sine[a & 255]), 100 + (sine[(a + f + 64) & 255] >> 1), i & 3 ? 5 : 15, i & 3 ? P2 | (T_SPR + 104 + (i & 3) * 4) : i & 4 ? P3 | (T_SPR + 16) : P2 | T_SPR); }
        next();
    }
    reg(0, 4); dark(); end(0, sum(T_CUBE * 32, 0x800));
}
#define APART __attribute__((noinline))        // in one piece with the rest, the compiler runs out of registers
// 10: a road. Its picture is in the chip twice, with the stripes swapped; for each line of the screen an interrupt picks the line
// of the picture, which makes the hills and the speed, and the line scroll bends it
static u8 rowof[96];      // where a line of the road is on the screen
// the lines of the road from the near end up, each with its place in the picture; the steps get longer or shorter by hill/32 a line
static APART s16 slope(u16 *d, u16 pos, s16 hill) {
    s32 step = (128l << 16) + ((s32)hill << 13), less = (s32)((hill >> 1) - 95) << 8; s16 at = 95 << 7, y = 222; const u16 *zt = roadz; u8 *rows = rowof;
    for (; at >= 0; y--) { s16 s = at >> 7; rows[s] = y; u16 v = zt[s] + pos; s -= y; if (v & 0x100) s += 96; *--d = s; d--; at -= (u16)((u32)step >> 16); step -= less; }
    return y;
}
// and how far each one is moved to the side
static APART u16 *bend(u16 *h, s16 n, s16 curve, s16 far) {
    s32 x = -96l << 16, dx = 0, more = curve * 8l; for (; n; n--) { *--h = (u32)x >> 16; *--h = far; x += dx; dx += more; }
    return h;
}
static APART void p_road(void) {
    clear(9); load(road, T_BG, N_ROAD); load(bg, T_CUBE, N_BGTOP); load(roadspr, T_BG + 160, 150); map(PB, 0, 0, 64, 24, roadmap, PRIO | P3 | T_BG); map(PA, 0, 0, 64, 21, bgmap, P1 | T_CUBE); s16 top[2] = { -1, -1 };
    reg(11, 3); sky(rast[0], 0, 0, DAY); sky(rast[1], 0, 0, DAY); begin(9, "3D ROAD"); reg(7, 0); reg(10, 0); reg(0, 0x14); u16 pos = 0; s16 shift = 0;
    for (int f = 0; f < FRAMES; f++) {
        dma(hs, VW(HS), 448); CTRLL = 0x40020010; DATA = 200; hbuf ^= 1; pos += 40; s16 hill = FINE(f * 8 + 160) * 3 >> 4, curve = FINE(f * 6) * 7 >> 5; shift += curve;
        // from the near end to the horizon: step through the picture, faster or slower on a slope
        s16 far = -(shift >> 6); u16 *d = rast[hbuf] + 448, *h = hs + 448; s16 y = slope(d, pos, hill); d -= (222 - y) * 2; h = bend(h, 222 - y, curve, far);
        s16 upto = top[hbuf]; top[hbuf] = y; for (s16 q = y; q >= upto; q--) { *--d = 200 - q; d--; } for (u32 *g = (u32 *)h, *e = (u32 *)hs, w = (u32)(u16)far << 16; g > e; ) *--g = w;
        for (int s = 1; s < 96; s++) if (rowof[s] < rowof[s - 1]) rowof[s] = rowof[s - 1];
        hero_(136, 168, BACK + (f >> 2 & 7), 0); spr_(144, 212, 12, P0 | (T_SPR + S_BLOB));
        // coins and trees, the near ones first
        u16 off = pos >> 2 & 127; static const u16 one[4] = { 0, 1, 5, 14 };
        for (int i = 0; i < 6; i++) {
            u16 z = (i + 1) * 128 - off; if (z < 16) continue; s16 e = divu(43200, z + 8) - 56, s = e >> 3; if (s < 1 || s > 94) continue;      // 8ths of a line, so that nothing hops
            if (rowof[s] > 221) continue; s16 w = 5 + (e * 45u >> 8), gy = rowof[s] + ((rowof[s + 1] - rowof[s]) * (e & 7) >> 3) + 1, gx = 160 + 96 + (s16)hs[gy * 2 - 1]; u16 k = s > 62 ? 3 : s > 38 ? 2 : s > 16 ? 1 : 0, n = pos + z + 64 >> 7;
            { static const u8 sz[4] = { 0, 5, 10, 15 }; s16 x = gx + (n & 2 ? w >> 1 : -(w >> 1)) - 4 - k * 4; spr_(x, gy - 10 - k * 9, sz[k], P2 | (T_BG + 160 + one[k])); }
            for (int side = -1; side < 2; side += 2) { s16 x = side < 0 ? gx - 7 - (e * 17 >> 6) : gx + 7 + (e * 17 >> 6); if (x < -40 || x > 360) continue;
                if (k == 0) spr_(x - 8, gy - 16, 5, P0 | PRIO | (T_BG + 160 + 30)); else if (k == 1) spr_(x - 16, gy - 32, 15, P0 | PRIO | (T_BG + 160 + 34));
                else if (k == 3) for (int q = 0; q < 4; q++) spr_(x - 32 + (q & 1) * 32, gy - 64 + (q >> 1) * 32, 15, P0 | PRIO | (T_BG + 160 + 86 + q * 16));
                else { u16 a = P0 | PRIO | (T_BG + 160 + 50); spr_(x - 24, gy - 48, 15, a); spr_(x + 8, gy - 48, 7, a + 16); spr_(x - 24, gy - 16, 13, a + 24); spr_(x + 8, gy - 16, 5, a + 32); } }
        }
        next();
    }
    reg(0, 4); dark(); end(0, sum(HS, 448));
}
// 11: a hall in 3D. Each line of the floor moves at its own speed and starts again when its pattern repeats; the ceiling is the
// same floor read backwards; the interrupt stretches both as the eye goes up and down
static APART void p_hall(void) {
    clear(10); load(hall, T_BG, N_HALL); load(pillar, T_CUBE, N_PILLAR); map(PB, 0, 0, 64, 16, hallmap, P1 | T_BG); for (int i = 0; i < 2; i++) map(PA, i * 32 + 4, 0, 6, 28, pillarmap, PRIO | P1 | T_CUBE);
    reg(11, 3); begin(10, "3D HALL"); reg(10, 0); reg(0, 0x14); static s16 off[64]; static u16 inc[64], wrap[64]; for (int s = 0; s < 64; s++) { off[s] = 0; inc[s] = period[s] * 6; wrap[s] = period[s] << 7; } u16 wall = 0;
    for (int f = 0; f < FRAMES; f++) {
        dma(hs, VW(HS), 448); hbuf ^= 1; for (int s = 0; s < 64; s++) { s16 o = off[s] + (s16)inc[s]; if (o >= (s16)wrap[s]) o -= wrap[s] * 2; off[s] = o; } wall += inc[0];
        s16 low = 76 + (sine[(f * 2 + 64) & 255] >> 2), high = 160 - low; u16 *d = rast[hbuf], *h = hs; s16 front = -(f * 9), y = 0; u16 at = 63 << 8, step = divu(64 << 8, high);
        for (; y < high; y++) { u16 s = at >> 8; at -= step; *d++ = 0; *d++ = s - y - 1; *h++ = front; *h++ = -96 - (off[s] >> 8); }
        s16 w = -(s16)(wall >> 8 & 127), v = 63 - high; for (int i = 0; i < 64; i++, y++) { *d++ = 0; *d++ = v; *h++ = front; *h++ = w; }
        at = 0; step = divu(64 << 8, low); for (; y < 224; y++) { u16 s = at >> 8; at += step; *d++ = 0; *d++ = s - y - 1; *h++ = front; *h++ = -96 - (off[s] >> 8); }
        s16 gy = 224 - (low * 3 >> 3); hero_(100, gy - 48, RUN + modu(f >> 1, 12), 0); 
        for (int i = 0; i < 5; i++) { s16 x = 340 - ((f * 5 + i * 80) & 511) ; if (x > -16) spr_(x + 40, gy - 34, 5, P2 | (T_SPR + S_COIN + ((f >> 2) + i & 3) * 4)); }
        for (int i = 0; i < 4; i++) { s16 x = ((f * -3 + i * 128) & 511) - 60; if (x < 320) spr_(x, high + 8 + (sine[(f * 4 + i * 60) & 255] >> 3), 11, P3 | (T_SPR + S_DRONE + (f >> 1 & 3) * 12) | 0x800); }
        spr_(108, gy - 4, 12, P0 | (T_SPR + S_BLOB)); next();
    }
    reg(0, 4); dark(); end(0, sum(HS, 448));
}
// 12: a ship that tilts, and a sky that tilts the other way: columns moved up and down, lines moved left and right
static APART void p_tilt(void) {
    clear(11); far_(); load(ship, T_CUBE, N_SHIP); map(PA, 4, 8, 32, 12, shipmap, P3 | T_CUBE); reg(11, 7); begin(11, "TILTING"); reg(7, 16);
    for (int f = 0; f < FRAMES; f++) {
        dma(vs, 0x40000010, 40); dma(hs, VW(HS), 448); s16 a = FINE(f * 8) >> 1, b = -(a >> 1), up = sine[(f * 3) & 255] >> 4; s16 x = FINE(f * 6) >> 4;
        s16 p = -(a * 19 >> 1), q = -(b * 19 >> 1); for (int i = 0; i < 40; i += 2) { vs[i] = (p >> 7) + up; vs[i + 1] = q >> 7; p += a; q += b; }      // a, b: 2048ths of a dot for each dot
        vs[38] = 0;      // the cut column at the left edge gets the last two values ANDed, and would show the sky under the water
        a >>= 1; b >>= 1; s16 g = -(a * 112), k = -(b * 112); u16 *d = hs; for (int y = 0; y < 224; y++) { *d++ = (g >> 10); *d++ = (k >> 10) - f; g += a; k += b; }
        // the hero runs to and fro on deck; his place follows the tilt
        s16 dir = FINE(f * 6 + 256) < 0 ? 0x800 : 0, deck = -6 - (x * x >> 11), sx = 160 + x + ((s32)a * deck >> 10), sy = 112 + deck - ((s32)a * x >> 10) - up; hero_(sx - 24, sy - 47, RUN + modu(f >> 1, 12), dir);
        for (int i = 0; i < 6; i++) { s16 cx = -90 + i * 36, cy = -44; spr_(152 + cx + ((s32)a * cy >> 10), 104 + cy - ((s32)a * cx >> 10) - up, 5, P2 | (T_SPR + S_COIN + ((f >> 2) + i & 3) * 4)); }
        for (int i = 0; i < 3; i++) { s16 cx = ((f * 3 + i * 170) & 511) - 60; if (cx < 320) spr_(cx, 34 + i * 60 + (sine[(f * 3 + i * 80) & 255] >> 3), 5, P2 | (T_SPR + S_COIN + (f >> 2 & 3) * 4)); }
        next();
    }
    dark(); end(0, sum(HS, 448));
}
// 13: two arms of balls that swing towards the eye and away, in front of a fire: few pictures, bent by the line scroll
static struct { s16 x, y, z; u16 k; } joint[20];
static APART void p_arms(void) {
    clear(12); far_(); CTRL = 0x8f02; for (int y = 0; y < 8; y++) { CTRLL = VW(PA + (y + 20) * 128); for (int x = 0; x < 64; x++) DATA = PRIO | (T_CUBE + y * 16 + (x & 15)); }
    load(fire, T_CUBE, 128); load(boss, T_CUBE + 128, 128); load(spheres, T_FG, 118); reg(11, 3); sky8(EMBER); begin(12, "FIRE AND ARMS"); reg(7, 0); reg(10, 7); reg(0, 0x14); u16 flame = 0;
    static const u8 size[7] = { 0, 5, 5, 10, 10, 15, 15 }, tile[7] = { 0, 1, 5, 9, 18, 27, 43 }, half[7] = { 4, 8, 8, 12, 12, 16, 16 };
    for (int f = 0; f < FRAMES; f++) {
        dma(hs, VW(HS), 448); if ((f & 3) == 0) { dma(fire + flame * 4096ul, VW(T_CUBE * 32), 2048); if (++flame == 6) flame = 0; } if ((f & 3) == 2) dma(boss + (f >> 2 & 7) * 4096ul, VW((T_CUBE + 128) * 32), 2048);
        s16 near = sine[(f * 2) & 255]; dma(fade + (((near + 128) >> 5) & 7) * 16, 0xc0400000, 16);     // the golden arm gets darker as it swings back
        u16 *d = hs + 320; s16 wind = 40 + (sine[f * 2 & 255] >> 2); for (int y = 0; y < 64; y++) { s16 m = 64 - y; *d++ = (sine[(y * 5 + f * 9) & 255] * m >> 11) - (wind * m >> 6) - f; *d++ = 0; }
        // ten balls an arm: each one leans on the one before, a little later
        s16 by = 68 + (sine[(f * 2) & 255] >> 4), n = 0;
        for (int arm = 0; arm < 2; arm++) {
            s32 x = (arm ? 56l : -56l) << 7, y = (s32)(by - 100) << 7, z = 0; s16 lead = FINE(f * 8 + arm * 512) >> 1;
            for (int i = 0; i < 10; i++) {
                u16 u = lead + (FINE(f * 12 - i * 36) >> 2), v = (FINE(f * 8 - i * 44 + arm * 360) >> 2) + 144; s16 cv = FINE(v + 256), cu = FINE(u + 256), su = FINE(u);
                s16 stepx = cv * cu >> 10; x += (arm ? stepx : -stepx) * 2; y += FINE(v) * 2; z += (cv * su >> 10) * 2; joint[n].x = x >> 7; joint[n].y = y >> 7; joint[n].z = z >> 7; joint[n].k = arm << 8 | (i == 9 ? 3 : i & 1); n++;
            }
        }
        static u8 order[20]; if (!f) for (int i = 0; i < 20; i++) order[i] = i; for (int i = 1; i < 20; i++) { u8 o = order[i]; s16 z = joint[o].z; int k = i; while (k && joint[order[k - 1]].z < z) { order[k] = order[k - 1]; k--; } order[k] = o; }    // near ones first; nearly sorted from the picture before
        int body = 0; for (int i = 0; i <= 20; i++) {
            if (!body && (i == 20 || joint[order[i]].z <= 0)) { body = 1; for (int q = 0; q < 8; q++) spr_(96 + (q & 3) * 32, by - 32 + (q >> 2) * 32, 15, P3 | (T_CUBE + 128 + q * 16)); } if (i == 20) break;
            s16 z = joint[order[i]].z, k = joint[order[i]].k, s = 3 + (z >> 5) + (k & 3); if (s < 0) s = 0; if (s > 6) s = 6; s16 p = divs(256l << 8, 300 - z); if (z > 200) p = 640; s16 x = 160 + ((s32)joint[order[i]].x * p >> 8), y = 100 + ((s32)joint[order[i]].y * p >> 8);
            if (x > -16 && x < 336 && y > -16 && y < 240) spr_(x - half[s], y - half[s], size[s], (k >> 8 ? P3 | (T_FG + 59) : P2 | T_FG) + tile[s]);
        }
        next();
    }
    reg(0, 4); dark(); end(0, sum(HS, 448));
}
// 14: a searchlight, drawn by the processor into RAM in every picture and sent whole; each of its lines is shown twice, and
// upright stripes become a see-through pattern because every other line is moved by a dot
enum { LC = 18, LR = 64 };
static u8 lit[LR][2];       // first and last column in use on each line
static inline void rowfill(u32 *d, s16 n, u32 v) { __asm__ volatile("1: move.l %2, (%0)\n lea 256(%0), %0\n dbf %1, 1b" : "+a"(d), "+d"(n) : "d"(v) : "memory", "cc"); }     // 256: a column of tiles
static u16 colat[LC * 8 + 8]; static u8 width[32];      // where the column of a dot is
static const u32 from[9] = { 0xffffffff, 0x0fffffff, 0x00ffffff, 0x000fffff, 0x0000ffff, 0x00000fff, 0x000000ff, 0x0000000f, 0 };
#define COL(x) ((u32 *)((u8 *)row + colat[x]))
// one line from dot a to dot b in the see-through pattern; what the last picture had outside of it goes
static APART void ray(u32 *row, u8 *old, s16 l, s16 dl, s16 rr, s16 dr, s16 n) {
    for (; n; n--, row++) {
        s16 a = l >> 7, b = rr >> 7, a0 = a >> 3, b0 = b >> 3, k = old[0], z = old[1]; l += dl; rr += dr; *old++ = a0; *old++ = b0;
        if (k < a0) rowfill(COL(k * 8), (z < a0 ? z : a0 - 1) - k, 0);
        if (z > b0) { if (k <= b0) k = b0 + 1; rowfill(COL(k * 8), z - k, 0); }
        u32 *p = COL(a), v = 0x10101010, w = v & from[a & 7]; a0 -= b0; b = (b & 7) + 1; if (!a0) { *p = w & ~from[b]; continue; }
        *p = w; p += LR; for (a0++; a0; a0++) { *p = v; p += LR; } *p = v & ~from[b];
    }
}
static APART void disc(u32 *row, u8 *old, s16 cx, s16 h, s16 half, s16 l, s16 dl, s16 rr, s16 dr) {
    for (; h < half; h++, row++, old += 2) {
        s16 w = width[h < 0 ? -h : h], c = cx - w, e = cx + w, a = c, b = e; if (h >= 0) { s16 q = l >> 7; if (q < a) a = q; q = rr >> 7; if (q > b) b = q; l += dl; rr += dr; }
        s16 a0 = a >> 3, b0 = b >> 3, k = old[0], z = old[1]; old[0] = a0; old[1] = b0; if (k < LC) rowfill(COL(k * 8), z - k, 0);
        u32 *p = COL(a), v = 0x10101010; if (a < c || b > e) { rowfill(p, b0 - a0, v); *p &= from[a & 7]; *COL(b) &= ~from[(b & 7) + 1]; }
        s16 c0 = c >> 3, n = (e >> 3) - c0; u32 m = from[c & 7], g = ~from[(e & 7) + 1]; v = 0x22222222; p = COL(c); if (!n) m &= g; *p = *p & ~m | v & m; if (!n) continue;
        p += LR; if (--n) { rowfill(p, n - 1, v); p = COL(e); } *p = *p & ~g | v & g;
    }
}
static APART void beam(s16 cx, s16 cy, s16 r, s16 foot) {
    s16 l = (cx - r) << 7, rr = (cx + r) << 7, n = LR - cy, dl = divs(((s32)foot << 7) - l, n), dr = divs(((s32)foot << 7) - rr, n), half = r >> 1; u16 sq = divu(64 << 8, r); for (s16 h = 0; h < half; h++) width[h] = mulu(arc[mulu(h, sq) >> 8], r) >> 8;
    u32 *row = buf.l; u8 *old = lit[0]; for (s16 h = cy - half + 1; h; h--, row++, old += 2) if (old[0] < LC) { rowfill(COL(old[0] * 8), old[1] - old[0], 0); old[0] = LC; }
    disc(row, old, cx, 1 - half, half, l, dl, rr, dr); ray(buf.l + cy + half, lit[cy + half], l + dl * half, dl, rr + dr * half, dr, n - half);
}
static APART void p_light(void) {
    clear(13); load(city, T_BG, N_CITY); map(PA, 0, 16, 32, 12, citymap, T_BG); map(PA, 32, 16, 32, 12, citymap, T_BG); CTRL = 0x8f02; for (int y = 0; y < LR / 8; y++) { CTRLL = VW(PB + (y * 64 + 11) * 2); for (int x = 0; x < LC; x++) DATA = P1 | (T_CUBE + x * (LR / 8) + y); }
    for (int k = 0; k < 2; k++) { sky(rast[k], 0, 0, NIGHT); u16 *d = rast[k]; for (int y = 2; y < 226; y += 2) { *d++ = skies[NIGHT * 261 + (y < 224 ? y : 0)]; *d++ = (y >= 26 && y < 26 + LR * 2 ? (y - 26) >> 1 : 200) - y; } }
    for (int y = 0; y < 224; y++) { hs[y * 2] = 0; hs[y * 2 + 1] = y & 1; } dma(hs, VW(HS), 448); for (int i = 0; i < LC * LR; i++) buf.l[i] = 0; static s16 star[16][2]; for (int i = 0; i < 16; i++) { star[i][0] = i * 83 + 20 & 319; star[i][1] = 20 + (i * 37 & 95); } for (int y = 0; y < LR; y++) lit[y][0] = LC, lit[y][1] = 0; for (int k = 0; k < LC * 8 + 8; k++) colat[k] = (k >> 3) * LR * 4;
    dma(hero + IDLE * 1152ul, VW(T_HERO * 32), 576); posed = IDLE; reg(11, 3); begin(13, "SEARCHLIGHT"); reg(7, 0); reg(10, 1); reg(0, 0x14);
    for (int f = 0; f < FRAMES; f++) {
        // a new pose every 8 pictures, sent to a place of its own in eight pieces: whole, it would not fit into the blank next to the light.
        dma(hero + (IDLE + ((f >> 3) + 1 & 7)) * 1152ul + (f & 7) * 144, VW((f & 8 ? T_HERO : T_CUBE + LC * (LR / 8)) * 32 + (f & 7) * 144), 72);
        dma(buf.l, VW(T_CUBE * 32), LC * LR * 2); s16 cx = LC * 4 + (FINE(f * 6) * 11 >> 8), cy = 26 + (sine[(f * 3 + 50) & 255] >> 3), r = 20 + (sine[f * 2 & 255] >> 5);
        beam(cx, cy, r, LC * 4 - 2); hero_(136, 124, posed, f & 8 ? T_CUBE + LC * (LR / 8) - T_HERO : 0);
        for (int i = 0; i < 5; i++) { s16 a = f * (i & 1 ? 2 : -2) + i * 110, x = (a & 511) - 80; spr_(x, 30 + i * 13 + (sine[(f * 3 + i * 50) & 255] >> 4), 11, P3 | (T_SPR + S_DRONE + (f >> 1 & 3) * 12) | (i & 1 ? 0 : 0x800)); }
        spr_(88 + cx - 12, 26 + cy * 2 - 16, 11, P3 | (T_SPR + S_DRONE + (f >> 1 & 3) * 12) | (FINE(f * 6 + 256) < 0 ? 0x800 : 0));
        for (int i = 0; i < 16; i++) spr_(star[i][0], star[i][1], 0, P2 | (T_SPR + S_STAR + 1 + ((f >> 3) + i & 3 ? 1 : 0)));
        next();
    }
    reg(0, 4); dark(); end(0, sum(T_CUBE * 32, LC * LR * 2));
}
// 15: a chase towards the eye. The floor is a still picture of stripes; what it shows is all in the colours, 15 new ones for every
// line. Two palettes take turns, so that one is filled while the other is shown
static u32 clist[2][102 * 3];
static APART void p_chase(void) {
    clear(14); load(bg, T_CUBE, N_BGTOP); load(chase, T_BG, N_CHASE); load(roadspr + 30 * 32, T_SPR + 229, 20); load(roadspr + 50 * 32, T_CUBE + N_BGTOP, 36); map(PA, 0, 0, 64, 16, bgmap, P1 | T_CUBE); map(PB, 0, 0, 40, 12, chasemap, P3 | T_BG); map(PB, 0, 12, 40, 12, chasemap, P1 | T_BG);
    begin(14, "CHASE"); reg(7, 0); SR(0x2700); handler(hint2); SR(0x2500); reg(10, 0); static const s8 hop[32] = { 0, 1, 2, 3, 4, 5, 5, 6, 6, 6, 6, 5, 5, 4, 3, 2, 1, 0, 1, 1, 2, 2, 3, 3, 3, 3, 2, 2, 1, 1, 0, 0 };
    for (int f = 0; f < FRAMES; f++) {
        hskip = 54; if (f == 1) reg(0, 0x14); if (f) { dma(pals + 14 * 64 + 17, 0xc0220000, 15); CTRLL = 0xc0000000; DATA = pals[14 * 64 + 16]; } CTRLL = 0x40020010; DATA = 198; if (!(f & 1)) dma(rock + (f >> 1 & 7) * 2048ul, VW((T_SPR + S_MORE) * 32), 1024);
        // entry n is for the blank after line 126 + n: it shows row n - 1 of the floor and fills the colours of row n
        // the plane has 64 blank rows for the sky: they are moved down twice on the way, with a few rows to spare on both sides
        const u16 *z = chasez; u32 *l = clist[f & 1]; *l++ = 140ul << 16 | 55; *l++ = 0xc0620000; *l++ = (u32)floor; *l++ = 85ul << 16 | 15; *l++ = 0xc0620000; *l++ = (u32)floor; u16 pos = f * 4, v = 85;
        for (int s = 0; s < 96; s++) { *l++ = (u32)v << 16; *l++ = s & 1 ? 0xc0220000 : 0xc0620000; *l++ = (u32)(floor + (*z++ - pos & 63) * 16); v = s & 1 ? 96 - 128 : -128; }
        for (int i = 0; i < 3; i++) { *l++ = (u32)v << 16; *l++ = 0xc0220000; *l++ = (u32)floor; }
        hero_(136 + (sine[f * 2 & 255] >> 3), 174, FRONT + (f >> 2 & 7), 0); spr_(144 + (sine[f * 2 & 255] >> 3), 217, 12, P0 | (T_SPR + S_BLOB));
        s16 bx = 128 + (sine[(f * 2 - 20) & 255] >> 3), by = 98 - hop[f & 31]; for (int q = 0; q < 4; q++) spr_(bx + (q & 1) * 32, by + (q >> 1) * 32, 15, P0 | (T_SPR + S_MORE + q * 16));
        for (int i = 6; i >= 0; i--) { s16 far = 8 + (6 - i) * 32 + (f & 31), q = divu(9600, far + 14) - 40, s = q >> 2; if (s < 1) s = 1, q = 4; s16 w = 40 + (q * 5 >> 3), gy = 130 + s;     // trees on both sides, near ones first
            for (int side = -1; side < 2; side += 2) { s16 x = 160 + side * w; if (x < -24 || x > 344) continue;
                if (s < 12) spr_(x - 8, gy - 16, 5, P0 | (T_SPR + 229)); else if (s < 34) spr_(x - 16, gy - 32, 15, P0 | (T_SPR + 233));
                else { u16 a = P0 | (T_CUBE + N_BGTOP); spr_(x - 24, gy - 48, 15, a); spr_(x + 8, gy - 48, 7, a + 16); spr_(x - 24, gy - 16, 13, a + 24); spr_(x + 8, gy - 16, 5, a + 32); } } }
        next(); hlist = (const u16 *)clist[f & 1];
    }
    reg(0, 4); dark(); handler(hint); end(0, 0);
}
// 16: the whole ground turns. Its map is made anew in every picture, one place at a time, at any angle; the water's edge is put
// together from tiles cut at nine directions and eight distances; huts have eight pictures and mirror images for the rest
enum { LAKE = 44, LW = 13 };      // the water's edge from the middle, in dots; places across
static u16 lakes[32][LW * LW];  // the lake's map for every place of its middle in an 8 x 8 square, up and down by 2 dots
static APART void makelake(u16 *d, s16 cx, s16 cy, s16 r) {
    s16 in = (r - 6) * (r - 6), rim = 24 * r; u16 scale = divu(15 << 8, r + 8), slope = divu(11 << 11, r);
    for (s16 y = 0; y < LW; y++) {
        s16 dy = y * 8 + 4 - cy, dx = 4 - cx, n = LW, q = dx * dx + dy * dy - in, e = 16 * dx + 64; u16 way = P1 | (T_BG + 33); if (dy < 0) { dy = -dy; way |= 0x1000; } const u8 *dir = shoredir + (mulu(dy, scale) >> 8) * 16;
        for (; n > 0 && q >= rim; n--) { *d++ = 0; q += e; e += 128; }
        for (; n > 0 && q >= 0 && q < rim; n--) { s16 a = e >> 4; a -= 4; u16 w = way; if (a < 0) { a = -a; w |= 0x800; } s16 k = mulu(q, slope) >> 16; if (k > 7) k = 7; *d++ = w + dir[mulu(a, scale) >> 8] * 8 + k; q += e; e += 128; }
        for (; n > 0 && q < 0; n--) { *d++ = P1 | (T_BG + 32); q += e; e += 128; }     // deep water
        for (; n > 0 && q < rim; n--) { s16 a = e >> 4; a -= 4; u16 w = way; if (a < 0) { a = -a; w |= 0x800; } s16 k = mulu(q, slope) >> 16; if (k > 7) k = 7; *d++ = w + dir[mulu(a, scale) >> 8] * 8 + k; q += e; e += 128; }
        for (; n > 0; n--) *d++ = 0;
    }
}
static APART void lake(s16 x, s16 y) {
    x -= LAKE + 4; y -= LAKE + 4; if (x <= -LW * 8 || x >= 320 || y <= -LW * 8 || y >= 224) return;
    const u16 *s = lakes[(y >> 1 & 3) * 8 + (x & 7)]; x >>= 3; y >>= 3; s16 w = LW, h = LW, skip; if (y < 0) { s -= y * LW; h += y; y = 0; } if (y + h > 28) h = 28 - y; if (x < 0) { s -= x; w += x; x = 0; } if (x + w > 40) w = 40 - x;
    u16 *d = buf.w + 1792 + y * 64 + x; skip = LW - w; for (; h > 0; h--) { u16 *e = d; for (s16 n = w; n > 0; n--) *e++ = *s++; s += skip; d += 64; }
}
static u16 wide[128 * 128];     // the ground, four times next to itself, so that no step needs a check
static APART void p_turn(void) {
    clear(15); load(above, T_BG, 105 + 128 + 45); dma(hero + PLANE * 1152ul, VW(T_HERO * 32), 576); dma(hero + (PLANE + 1) * 1152ul, VW((T_BG + 278) * 32), 576); posed = PLANE; static const s16 water[4][2] = { { 80, 40 }, { -150, 140 }, { 90, -170 }, { -130, -90 } }, huts[5][2] = { { -40, -60 }, { 20, 110 }, { 150, 60 }, { -70, 30 }, { 40, -120 } }, trees[5][2] = { { 0, -70 }, { -90, -40 }, { 130, -40 }, { -30, 90 }, { 90, 130 } };
    for (int i = 0; i < 32; i++) makelake(lakes[i], LAKE + 4 + (i & 7), LAKE + 4 + (i >> 3) * 2, LAKE);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) wide[y * 128 + x] = groundmap[(y & 63) * 64 + (x & 63)] + (P1 | T_BG);
    s32 ox = 0, oy = 0; begin(15, "ROTATION"); reg(7, 17);
    for (int f = 0; f < FRAMES; f++) {
        dma(buf.w, VW(PB), 1792 - 24); dma(buf.w + 1792 + 128, VW(PA + 256), 1664 - 24); u16 t = f * 4 + (FINE(f * 4) >> 3); s16 c = FINE(t + 256), s = FINE(t); ox += s * 2; oy -= c * 2;       // always flying up the screen
        // ground: a step to the right is (c, s) in the big map, a step down is (-s, c); the 40 steps to the right are the same on every line
        static s16 step[40]; static const u16 *from[28]; s16 cg = c >> 3, sg = s >> 3, ux = -cg * 20, uy = -sg * 20; for (s16 *k = step; k < step + 40; k++) { *k = (uy & -128) * 2 + (ux >> 7 << 1); ux += cg; uy += sg; }
        ux = ((ox >> 6) & 0x1fff) + 0x1000 + sg * 14; uy = ((oy >> 6) & 0x1fff) + 0x1000 - cg * 14; for (const u16 **k = from; k < from + 28; k++) { *k = (const u16 *)((const u8 *)wide + (uy & -128) * 2 + (ux >> 7 << 1)); ux -= sg; uy += cg; }
        { // eight places of every line, then the next eight: the eight steps stay in registers
        u32 arg[2]; arg[0] = (u32)step; arg[1] = (u32)from; register u16 *d __asm__("a1") = buf.w; register u32 *g __asm__("a0") = arg; __asm__ volatile("movem.l %%d2-%%d7/%%a2-%%a4, -(%%sp)\n move.l (%%a0)+, %%a2\n move.l (%%a0), %%a4\n moveq #4, %%d0\n move.w %%d0, -(%%sp)\n"
            "1: movem.w (%%a2)+, %%d0-%%d7\n move.l %%a4, %%a3\n .rept 28\n move.l (%%a3)+, %%a0\n move.w (%%a0,%%d0.w), (%%a1)+\n move.w (%%a0,%%d1.w), (%%a1)+\n move.w (%%a0,%%d2.w), (%%a1)+\n move.w (%%a0,%%d3.w), (%%a1)+\n move.w (%%a0,%%d4.w), (%%a1)+\n move.w (%%a0,%%d5.w), (%%a1)+\n move.w (%%a0,%%d6.w), (%%a1)+\n move.w (%%a0,%%d7.w), (%%a1)+\n lea 112(%%a1), %%a1\n .endr\n"
            "lea -3568(%%a1), %%a1\n subq.w #1, (%%sp)\n bpl 1b\n addq.l #2, %%sp\n movem.l (%%sp)+, %%d2-%%d7/%%a2-%%a4" : "+a"(d), "+a"(g) : : "d0", "d1", "memory", "cc"); }
        u16 *d = buf.w + 1792 + 40; __asm__ volatile("movem.l %%d2-%%d7/%%a2-%%a5, -(%%sp)\n moveq #0, %%d2\n move.l %%d2, %%d3\n move.l %%d2, %%d4\n move.l %%d2, %%d5\n move.l %%d2, %%d6\n move.l %%d2, %%d7\n move.l %%d2, %%a2\n move.l %%d2, %%a3\n move.l %%d2, %%a4\n move.l %%d2, %%a5\n moveq #27, %%d0\n 1: movem.l %%d2-%%d7/%%a2-%%a5, -(%0)\n movem.l %%d2-%%d7/%%a2-%%a5, -(%0)\n lea 208(%0), %0\n dbf %%d0, 1b\n movem.l (%%sp)+, %%d2-%%d7/%%a2-%%a5" : "+a"(d) : : "d0", "memory", "cc");      // 28 lines of 40 places
        s16 X = ox >> 7, Y = oy >> 7;      // 8ths of a dot
#define TURNED(wx, wy) s16 rx = (((wx) * 8 - X + 2048) & 4095) - 2048, ry = (((wy) * 8 - Y + 2048) & 4095) - 2048, qx = 160 + (((s32)rx * c + (s32)ry * s) >> 13), qy = 112 + (((s32)ry * c - (s32)rx * s) >> 13);
        for (int i = 0; i < 4; i++) { TURNED(water[i][0], water[i][1]) lake(qx, qy); }
        hero_(136, 88, PLANE, f & 2 ? T_BG + 278 - T_HERO : 0);     // both pictures stay in video memory
        spr_(150, 128, 15, P0 | (T_BG + 105 + 128 + 29));
        for (int i = 0; i < 8; i++) { TURNED(-150 + (sine[(i * 32 + 64) & 255] * 3 >> 3), 140 + (sine[i * 32 & 255] * 3 >> 3)) if (qx > -16 && qx < 336 && qy > -16 && qy < 240) spr_(qx - 8, qy - 8, 5, P2 | (T_SPR + S_COIN + ((f >> 2) + i & 3) * 4)); }
        for (int i = 0; i < 5; i++) { TURNED(trees[i][0], trees[i][1]) if (qx < -30 || qx > 350 || qy < -30 || qy > 254) continue; s16 hx = qx - 160, hy = qy - 112;     // three crowns; the higher, the further from the middle
            spr_(qx + (hx * 3 >> 4) - 8, qy + (hy * 3 >> 4) - 8, 5, P0 | (T_BG + 105 + 128 + 25)); spr_(qx + (hx >> 3) - 12, qy + (hy >> 3) - 12, 10, P0 | (T_BG + 105 + 128 + 16)); spr_(qx + (hx >> 4) - 16, qy + (hy >> 4) - 16, 15, P0 | (T_BG + 105 + 128)); }
        u16 turn = (u16)(-t & 255) >> 5; for (int i = 0; i < 5; i++) { TURNED(huts[i][0], huts[i][1]) if (qx > -16 && qx < 336 && qy > -16 && qy < 240) spr_(qx - 16, qy - 16, 15, P0 | (T_BG + 105 + turn * 16)); }
        next();
    }
    dark(); end(0, sum(PB, 1792) + sum(PA, 1792));
}
// 17: more colours than the chip has places for: a layer of sprites makes each dot of the picture darker or lighter
static APART void p_many(void) {
    clear(16); load(picture, 0x60, 1280); for (int y = 0; y < 20; y++) { CTRLL = VW(PA + ((y + 4) * 64 + 4) * 2); for (int x = 0; x < 32; x++) DATA = (PRIO | 0x60) + pictile[y * 32 + x] + y * 32 + x; }
    reg(12, 0x89); begin(16, "MORE COLORS"); reg(7, 1);
    for (int f = 0; f < FRAMES; f++) {
        CTRL = 0x8f02; CTRLL = VW(HS); s16 x = f < 28 ? (28 - f) * 8 : sine[(f - 28) * 2 & 255] >> 4, y = f < 28 ? 0 : sine[(f - 28) * 3 & 255] >> 4; DATA = hs[0]; CTRLL = 0x40000010; DATA = vs[0]; hs[0] = x; vs[0] = -y;
        for (int i = 0; i < 40; i++) { s16 q = 32 + (i & 7) * 32 + x; if (q < 320) spr_(q, 32 + (i >> 3) * 32 + y, 15, PRIO | P3 | (0x60 + 640 + i * 16)); }
        next();
    }
    dark(); end(0, 0);
}
#ifdef TOOLS
#include "slow.c"
#endif
static void results(void) {
    clear(18); far_(); text(PA, 2, 3, "PART            AVG MAX DROP SCORE", P0);
    for (int i = 0; i < PARTS; i++) { res_t *r = i < OLD ? &out.r[i] : &out.x[i - OLD]; int y = 5 + i; text(PA, 2, y, names[i], P0); text(PA, 18, y, num(r->avg, 3), P0); text(PA, 22, y, num(r->max, 3), P0); text(PA, 27, y, num(r->lost, 3), P0); text(PA, 31, y, num(r->score, 5), P0); }
    u32 c = 0; for (int i = 0; i < PARTS; i++) c = (c << 3 | c >> 29) ^ (i < OLD ? out.r[i].check : out.x[i - OLD].check); text(PA, 2, 23, "CHECK", P0); text(PA, 8, 23, hex(c, 8), P0); text(PA, 2, 24, "LINES OF 262 A FRAME", P0); text(PA, 2, 26, "START: PLAY", P0);
    out.done = 1; res_t keep = out.r[8]; begin(8, "RESULTS"); reg(7, 16); text(WIN, 1, 1, "      ", PRIO); out.r[8] = keep; for (int f = 0; f < 1200 && !(pad & 0x80); f++) { u16 m = out.r[8].max; hero_(262, 176, WAVE + modu(f >> 3, 6), 0); next(); out.r[8].max = m; }
}
int main(void) {
    STRAIGHT;
    out.magic = 0x42454e43; PAD[6] = 0x40;
    static const u8 r[] = { 4, 0x34, PA >> 10, WIN >> 10, PB >> 13, SAT >> 9, 0, 0, 0, 0, 255, 0, 0x81, HS >> 10, 0, 2, 1, 0, 2 }; for (int i = 0; i < (int)sizeof r; i++) reg(i, r[i]);
    fill(0, 0xffff, 0); busy(); reg(15, 2);
    handler(hint);
    // the sound processor's program, and where its list is
    volatile u16 *br = (volatile u16 *)0xa11100, *rs = (volatile u16 *)0xa11200; volatile u8 *z = (volatile u8 *)0xa00000; *rs = 0x100; *br = 0x100; while (*br & 0x100) ;
    for (const u8 *p = z80_code; p < z80_code_end; ) *z++ = *p++; u16 bank = (u32)song >> 15; ((volatile u8 *)0xa01ff0)[0] = bank; ((volatile u8 *)0xa01ff0)[1] = bank >> 8; ((volatile u8 *)0xa01ff4)[0] = 0;
    *(volatile u8 *)0xc00011 = 0x9f; *(volatile u8 *)0xc00011 = 0xbf; *(volatile u8 *)0xc00011 = 0xdf; *(volatile u8 *)0xc00011 = 0xff;
    *rs = 0; for (int i = 0; i < 50; i++) __asm__ volatile("nop"); *rs = 0x100; *br = 0;
    // battery memory: how often it has been started
    volatile u8 *sv = (volatile u8 *)0x200001; *(volatile u8 *)0xa130f1 = 1; u16 runs = sv[0] == 'B' && sv[2] == '6' ? sv[4] << 8 | sv[6] : 0; runs++; sv[0] = 'B'; sv[2] = '6'; sv[4] = runs >> 8; sv[6] = runs; runs = sv[4] << 8 | sv[6]; *(volatile u8 *)0xa130f1 = 0;
#ifdef AUTO
    LEVEL;
#endif
    for (;;) {
        clear(19); far_(); load(logo, T_CUBE, N_LOGO); map(PA, 2, 5, 36, 5, logomap, P0 | T_CUBE); text(PA, 6, 11, " SPEED + GRAPHICS TEST TOUR", P0); text(PA, 10, 23, "START: PLAY + TOOLS", P0); text(PA, 9, 25, "OR WAIT FOR THE TESTS", P0); text(PA, 32, 1, "RUN", P0); text(PA, 36, 1, num(runs, 3), P0);
        begin(0, "TITLE"); reg(7, 16); text(WIN, 0, 1, "                                        ", PRIO); int go = 0; for (int f = 0; f < TITLE && !go; f++) { hero_(136, 122, f < 48 ? RUN + modu(f >> 2, 12) : f < 60 ? SKID : WAVE + modu(f >> 3, 6), 0); next(); go = pad & 0x80; }
        if (go) { while (pad & 0x80) next(); LEVEL; continue; }
#ifdef ONLY      // one part again and again, to measure it
        for (;;) { static void (*const f[])(void) = { p_cpu, p_dma, p_spr, p_lines, p_cols, p_hint, p_shadow, 0, p_all, p_road, p_hall, p_tilt, p_arms, p_light, p_chase, p_turn, p_many }; if (f[ONLY - 1]) f[ONLY - 1](); else play(1, FRAMES * 2); }
#endif
        parts: __attribute__((unused));
        RUN(0) p_cpu(); RUN(1) p_dma(); RUN(2) p_spr(); RUN(3) p_lines(); RUN(4) p_cols(); RUN(5) p_hint(); RUN(6) p_shadow(); RUN(7) { u16 c = play(1, FRAMES * 2); lines >>= 1; end(c, (u32)px + py); } RUN(8) p_all(); RUN(9) p_road(); RUN(10) p_hall(); RUN(11) p_tilt(); RUN(12) p_arms(); RUN(13) p_light(); RUN(14) p_chase(); RUN(15) p_turn(); RUN(16) p_many();
#ifdef TOOLS
        if (pick < PARTS) return 0;
        if (pick >= SLOW && pick < SLOW + SLOWS) { slow_f[pick - SLOW](); return 0; }
#endif
        RUN(18) results(); RUN(17) if (pad & 0x80) { while (pad & 0x80) next(); LEVEL; }
#ifdef TOOLS
        if (pick < 99) return 0;
#endif
    }
}
#endif

// Speed and picture test game for the Mega Drive: a tour of what games ask of the machine, then a playable level.
// Every part shows how much of a frame the 68000 needed for it, and leaves its results at the start of RAM.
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
enum { T_FONT = 0, T_FG = 0x80, T_BG = 0x100, T_SPR = 0x300, T_CUBE = 0x400, WIN = 0xb000, PA = 0xc000, FREE = 0xd000, PB = 0xe000, SAT = 0xf000, HS = 0xf400 };
enum { P0 = 0, P1 = 0x2000, P2 = 0x4000, P3 = 0x6000, PRIO = 0x8000 };
#define PARTS 9
#ifndef FRAMES
#define FRAMES 240
#define TITLE 120
#endif
typedef struct { u16 avg, max, lost, score; u32 check; } res_t;
struct { u32 magic; u16 part, frame; res_t r[PARTS]; u16 done, vram; } out __attribute__((section(".data"))) = { 0 };
volatile u16 vints; const u16 *hlist; u16 hnext;
extern const u8 z80_code[], z80_code_end[], font[], fg[], bg[], spr[], cube[], level[], song[]; extern const s8 sine[]; extern const u16 bgmap[], pals[];
static u16 satn, sat[80 * 4], hs[448], vs[40], rast[2][512], pad, padold; static u16 part, tick_, over; static u32 lines; static int hbuf;
// 32 bit division, as the compiler calls it
u32 __udivsi3(u32 a, u32 b) { u32 q = 0, r = 0; if (!(b >> 16) && !(a >> 16)) return (u16)a / (u16)b; for (int i = 32; i--; ) { r = r << 1 | a >> 31; a <<= 1; q <<= 1; if (r >= b) { r -= b; q |= 1; } } return q; }
s32 __divsi3(s32 a, s32 b) { u32 q = __udivsi3(a < 0 ? -a : a, b < 0 ? -b : b); return (a ^ b) < 0 ? -q : q; }
u32 __umodsi3(u32 a, u32 b) { return a - __udivsi3(a, b) * b; }
s32 __modsi3(s32 a, s32 b) { return a - __divsi3(a, b) * b; }
static inline s16 divs(s32 a, s16 b) { __asm__("divs.w %1, %0" : "+d"(a) : "d"(b) : "cc"); return a; }
static inline u16 divu(u32 a, u16 b) { __asm__("divu.w %1, %0" : "+d"(a) : "d"(b) : "cc"); return a; }
static inline u16 modu(u32 a, u16 b) { __asm__("divu.w %1, %0\n swap %0" : "+d"(a) : "d"(b) : "cc"); return a; }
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

// the end of a frame's work; returns in the next vertical blank, with sprites sent
static void next(void) {
    u16 n = vints, l = n ? 262 : line(); over += n; lines += l; if (l > out.r[part].max) out.r[part].max = l;
    vints = 0; while (!vints) ; vints = 0;     // a late one waits for the next blank, or its copies would run into the picture
    if (satn) sat[satn * 4 - 3] &= 0xff00; else sat[0] = sat[1] = sat[2] = sat[3] = 0;
    dma(sat, VW(SAT), satn ? satn * 4 : 4); satn = 0; hnext = rast[hbuf][0]; hlist = rast[hbuf] + 1;
    if (!(tick_ & 7)) { u16 a = line(); text(WIN, 26, 1, num(l, 3), PRIO); text(WIN, 36, 1, num(over, 3), PRIO); (void)a; }
    tick_++; out.frame = tick_; padold = pad; pad = rdpad();
}
static void colors(void) { dma(pals, 0xc0000000, 64); }
static void clear(void) {
    SR(0x2700); reg(0, 4); reg(1, 0x34); reg(11, 0); reg(12, 0x81); reg(17, 0); reg(18, 2);
    fill(PA, 0x1000, 0); fill(PB, 0x1000, 0); fill(WIN, 0x1000, 0); fill(HS, 0x400, 0); busy(); CTRL = 0x8f02; for (int i = 0; i < 40; i++) vs[i] = 0; CTRLL = 0x40000010; for (int i = 0; i < 20; i++) DATAL = 0;
    for (int i = 0; i < 512; i++) rast[0][i] = rast[1][i] = 0; satn = 0; colors();
}
static void far_(void) { CTRL = 0x8f02; CTRLL = VW(PB); for (int y = 0; y < 28; y++) for (int k = 0; k < 2; k++) for (int x = 0; x < 32; x++) DATA = bgmap[y * 32 + x] + (P1 | T_BG); }
static void begin(int n, const char *name) {
    part = n; out.part = n; over = 0; lines = 0; tick_ = 0; seed = 1234 + n; out.r[n].max = 0;
    text(WIN, 1, 1, num(n + 1, 1), PRIO); text(WIN, 2, 1, "/9", PRIO); text(WIN, 5, 1, name, PRIO); text(WIN, 21, 1, "LINE     LOST", PRIO);
    reg(1, 0x74); SR(0x2300); vints = 0; while (!vints) ; vints = 0;
}
static u32 sum(u16 a, u16 words) { u32 c = 0; CTRL = 0x8f02; CTRLL = VR(a); while (words--) c = (c << 1 | c >> 31) + DATA; return c; }
static void end(u16 score, u32 check) { res_t *r = &out.r[part]; r->avg = lines / FRAMES; r->lost = over; r->score = score; r->check = check; }
static void block(u16 *d, u16 b, int col) { d[0] = b ? P0 | (T_FG + b * 4 + col) : 0; d[1] = b ? P0 | (T_FG + b * 4 + 2 + col) : 0; }

// 1: sums, turns, sorting; as many rounds a frame as fit
static s16 pts[48][3]; static u16 list[64];
static void p_cpu(void) {
    clear(); begin(0, "PROCESSOR"); u16 rounds = 0; u32 crc = 0;
    for (int i = 0; i < 48; i++) { u16 a = i * 27, b = i * 5 + 4; pts[i][0] = sine[a & 255] * sine[b & 127] >> 8; pts[i][1] = sine[(a + 64) & 255] * sine[b & 127] >> 8; pts[i][2] = sine[(b + 64) & 255] >> 1; }
    for (int f = 0; f < FRAMES; f++) {
        s16 c = sine[(f + 64) & 255], s = sine[f & 255], c2 = sine[(f * 2 + 64) & 255], s2 = sine[f * 2 & 255];
        for (int i = 0; i < 48; i++) {
            s16 x = ((s32)pts[i][0] * c - (s32)pts[i][2] * s) >> 7, z = ((s32)pts[i][0] * s + (s32)pts[i][2] * c) >> 7, y = ((s32)pts[i][1] * c2 - (s32)z * s2) >> 7; z = ((s32)pts[i][1] * s2 + (s32)z * c2) >> 7;
            s16 d = 200 + z; spr_(156 + divs((s32)x * 280, d), 116 + divs((s32)y * 280, d), 0, (z < 0 ? PRIO | P2 : P3) | (T_SPR + 121));
        }
        while (!vints && line() < 236) {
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
    clear(); u16 m = 0; CTRL = 0x8f02;
    for (int y = 0; y < 14; y++) { CTRLL = VW(PA + ((y + 7) * 64 + 12) * 2); for (int x = 0; x < 16; x++) DATA = P3 | (T_CUBE + y * 16 + x); }
    for (int y = 0; y < 28; y++) { CTRLL = VW(PB + y * 128); for (int x = 0; x < 64; x++) DATA = P1 | (T_BG + 0x1f0 + ((x ^ y) & 1)); }
    begin(1, "COPYING");
    for (int f = 0; f < FRAMES; f++) {
        dma(cube + (f >> 1 & 7) * 7168, VW(T_CUBE * 32), 3584); u16 l = line(); if (l > m) m = l;
        fill(FREE, 0x200, f); copy(FREE + 0x100, FREE + 0x400, 0x100); copy(T_CUBE * 32 + (f & 63), FREE + 0x800, 0x80); busy(); CTRL = 0x8f02;
        CTRLL = VW(FREE + 0xa00); const u32 *s = (const u32 *)bg + (f & 63); for (int i = 0; i < 128; i++) DATAL = *s++;
        next();
    }
    SR(0x2700); end(m, sum(FREE, 0x600)); SR(0x2300);
}
// 3: 80 sprites, more than the chip can show on some lines
static struct { s16 x, y, dx, dy; } o[80];
static void p_spr(void) {
    clear(); far_(); begin(2, "80 SPRITES"); reg(7, 16);
    static const u8 size[4] = { 15, 11, 5, 5 }, base[4] = { 0, 48, 104, 96 }, step[4] = { 0, 12, 4, 4 }, steps[4] = { 0, 3, 3, 1 };
    for (int i = 0; i < 80; i++) { o[i].x = modu(rnd(), 288) << 4; o[i].y = (modu(rnd(), 170) + 16) << 4; o[i].dx = (rnd() & 63) - 32; o[i].dy = (rnd() & 63) - 32; }
    for (int f = 0; f < FRAMES; f++) {
        u16 at[4]; for (u16 k = 0; k < 4; k++) { at[k] = P2 | (T_SPR + base[k]); for (u16 n = f >> 3 & steps[k]; n--; ) at[k] += step[k]; }
        u16 *d = sat; s16 *q = &o[0].x;
        for (u16 i = 1; i <= 80; i++, q += 4) {
            s16 x = q[0] += q[2], y = q[1] += q[3]; if (x < -128 || x > 4736) q[2] = -q[2]; if (y < 128 || y > 3200) q[3] = -q[3];
            u16 k = i & 3; *d++ = (y >> 4) + 128; *d++ = size[k] << 8 | i; *d++ = at[k] | (q[2] < 0 ? 0x800 : 0) | (i & 16 ? 0x1000 : 0); *d++ = (x >> 4) + 128;
        }
        satn = 80; next();
    }
    SR(0x2700); end(CTRL >> 5 & 3, sum(SAT, 320)); SR(0x2300);
}
static void grid(u16 at) { CTRL = 0x8f02; for (int y = 0; y < 32; y++) { CTRLL = VW(PA + y * 128); for (int x = 0; x < 64; x++) DATA = (x >> 2 ^ y >> 2) & 1 ? at | (T_FG + 12 + (x & 1) + (y & 1) * 2) : 0; } }
// 4: both planes moved line by line
static void p_lines(void) {
    clear(); far_(); grid(P0); reg(11, 3); begin(3, "LINE SCROLL"); reg(7, 16);
    for (int f = 0; f < FRAMES; f++) {
        dma(hs, VW(HS), 448); u16 *d = hs; u16 a = f * 2, b = f * 3; for (int y = 0; y < 224; y++) { *d++ = f + (sine[a++ & 255] >> 2); *d++ = (sine[b & 255] >> 3) - f; b += 3; }
        next();
    }
    end(0, sum(HS, 448));
}
// 5: both planes moved column by column
static void p_cols(void) {
    clear(); far_(); grid(P0); reg(11, 4); begin(4, "COLUMN SCROLL"); reg(7, 16);
    for (int f = 0; f < FRAMES; f++) {
        dma(vs, 0x40000010, 40); CTRL = 0x8f02; CTRLL = VW(HS); DATA = -f; DATA = f >> 1;
        for (int i = 0; i < 20; i++) { vs[i * 2] = sine[(f * 3 + i * 9) & 255] >> 2; vs[i * 2 + 1] = sine[(f * 2 - i * 13) & 255] >> 4; }
        next();
    }
    end(0, 0);
}
// 6: an interrupt on every line changes a colour and the scroll
static void sky(u16 *d, int f, int wave) {
    for (int y = 0; y < 232; y++) { u16 v = y + (y & 1) * 12, r = v >> 5, g = 2 + (v >> 6), b = 7 - (v >> 6); *d++ = b << 9 | g << 5 | r << 1; *d++ = wave ? sine[(y * 4 + f * 4) & 255] >> 4 : 0; }
}
static void p_hint(void) {
    clear(); far_(); begin(5, "LINE INTERRUPTS"); reg(7, 0); reg(10, 0); reg(0, 0x14);
    for (int f = 0; f < FRAMES; f++) { u16 *d = rast[hbuf ^= 1], *s = d; if (f < 2) sky(d, f, 1); else { const u16 *q = rast[hbuf ^ 1]; for (int y = 0; y < 224; y++) { *d++ = q[2]; *d++ = sine[(y * 4 + f * 4) & 255] >> 4; q += 2; } d[0] = s[0]; }
        next(); }
    reg(0, 4); end(0, 0);
}
// 7: shadow and light
static void p_shadow(void) {
    clear(); far_(); CTRL = 0x8f02; for (int y = 0; y < 28; y++) { CTRLL = VW(PA + y * 128); for (int x = 0; x < 40; x++) DATA = (x % 10 < 5 ? PRIO : 0) | (y > 22 ? P0 | (T_FG + 4 + (x & 1) + (y & 1) * 2) : 0); }
    reg(12, 0x89); begin(6, "SHADOW LIGHT"); reg(7, 16);
    for (int f = 0; f < FRAMES; f++) {
        for (int i = 0; i < 5; i++) { spr_(144 + (sine[(f * 2 + i * 51) & 255]), 100 + (sine[(f * 3 + i * 51 + 64) & 255] >> 1), 15, P3 | (T_SPR + 16)); spr_(144 + (sine[(f + i * 51) & 255]), 100 - (sine[(f + i * 51 + 64) & 255] >> 1), 15, P3 | PRIO | (T_SPR + 32)); }
        for (int i = 0; i < 8; i++) spr_(20 + i * 36, 90 + (sine[(f * 4 + i * 20) & 255] >> 2), 15, P2 | (i & 1 ? PRIO : 0) | T_SPR);
        next();
    }
    end(0, 0);
}
// 8: the level: runner, beetles, coins, sparks; layers at different speeds, a sky of colours by line interrupts
static s32 px, py; static s16 vx, vy, cam, lastcol; static u16 coins, ground; static struct { s16 x, y, dx, dy; u16 n; } sp[24]; static struct { s16 x, y, dx; u16 live; } en[10]; static u8 got[256]; static u16 spn;
static u16 at(s16 x, s16 y) { if (y < 0) return 0; u16 r = y >> 4; return r > 13 ? 0 : level[(x >> 4 & 255) * 14 + r]; }
static int solid(s16 x, s16 y) { u16 b = at(x, y); return b >= 1 && b <= 5; }
static void column(s16 c) {     // of 8 dots
    u16 b[28]; const u8 *l = &level[(c >> 1 & 255) * 14]; for (int i = 0; i < 14; i++) block(&b[i * 2], l[i], c & 1);
    CTRL = 0x8f80; CTRLL = VW(PA + (c & 63) * 2); for (int i = 0; i < 28; i++) DATA = b[i]; CTRL = 0x8f02;
}
static void burst(s16 x, s16 y) { for (int i = 0; i < 6; i++) { int k = spn++ % 24; sp[k].x = x << 4; sp[k].y = y << 4; sp[k].dx = (rnd() & 63) - 32; sp[k].dy = -(s16)(rnd() & 63); sp[k].n = 24; } }
static void reborn(void) { px = 40l << 8; if (cam > 40) px = (s32)(cam + 60) << 8; py = 0; vx = vy = 0; }
static u16 play(int demo, int frames) {
    clear(); far_(); reg(11, 3); cam = 0; coins = 0; px = 40l << 8; py = 100l << 8; vx = vy = 0; spn = 0; for (int i = 0; i < 256; i++) got[i] = 0; for (int i = 0; i < 24; i++) sp[i].n = 0;
    for (int i = 0; i < 10; i++) { en[i].x = 200 + i * 150; en[i].y = 0; en[i].dx = -1; en[i].live = 1; } for (int c = 0; c < 42; c++) column(c); lastcol = 41; sky(rast[0], 0, 0); sky(rast[1], 0, 0);
    begin(7, demo ? "GAME" : "GAME  "); reg(7, 0); reg(10, 7); reg(0, 0x14);
    for (int i = 0; i < 224 / 8 + 1; i++) for (int k = 0; k < 2; k++) { rast[k][i * 2] = rast[k][i * 16]; rast[k][i * 2 + 1] = 0; }
    for (int f = 0; frames ? f < frames : 1; f++) {
        dma(hs, VW(HS), 448); s16 c = (cam >> 3) + 41; if (c > lastcol) column(++lastcol); if (c > lastcol) column(++lastcol);
        u16 b = pad; if (!demo && (b & ~padold & 0x80)) break;
        s16 X = px >> 8, Y = py >> 8;
        if (demo) { b = 8; if (ground && (!solid(X + 20, Y + 34) || solid(X + 22, Y + 26) || at(X + 22, Y + 24) == 6 || (rnd() & 127) == 0)) b |= 0x20; else if (!ground && vy < 0) b |= 0x20; }
        // runner
        if (b & 8) vx += 24; else if (b & 4) vx -= 24; else vx -= vx >> 3; if (vx > 0x280) vx = 0x280; if (vx < -0x280) vx = -0x280;
        if (ground && b & 0x70 && (demo || !(padold & 0x70))) { vy = -0x680; ground = 0; } if (vy < -0x200 && !(b & 0x70)) vy = -0x200; vy += 0x40; if (vy > 0x700) vy = 0x700;
        px += vx; if (px < (s32)cam << 8) px = (s32)cam << 8; X = px >> 8; if (vx > 0 && (solid(X + 19, Y + 8) || solid(X + 19, Y + 26))) { px = (s32)(((X + 19) & ~15) - 20) << 8; vx = 0; } if (vx < 0 && (solid(X + 4, Y + 8) || solid(X + 4, Y + 26))) { px = (s32)(((X + 4) & ~15) + 12) << 8; vx = 0; }
        X = px >> 8; py += vy; Y = py >> 8; ground = 0; if (vy >= 0 && (solid(X + 8, Y + 32) || solid(X + 15, Y + 32))) { py = (s32)(((Y + 32) & ~15) - 32) << 8; vy = 0; ground = 1; } if (vy < 0 && (solid(X + 8, Y) || solid(X + 15, Y))) vy = 0;
        Y = py >> 8; if (Y > 230) reborn(); if (at(X + 12, Y + 28) == 6) { burst(X, Y); vy = -0x500; }
        spr_(X - cam, Y, 11, P2 | (T_SPR + 48 + (ground ? (X >> 3 & 3) * 12 : 0)) | (vx < 0 ? 0x800 : 0));
        // beetles
        for (int i = 0; i < 10; i++) if (en[i].live) {
            s16 x = en[i].x += en[i].dx, y = en[i].y; if (!solid(x + 8, y + 16)) y += 3; else y = ((y + 16) & ~15) - 16; en[i].y = y; if (solid(x + (en[i].dx < 0 ? 0 : 15), y + 8)) en[i].dx = -en[i].dx;
            if (x - cam < -200 || y > 230) { en[i].x = cam + 340 + (rnd() & 127); en[i].y = 0; continue; } if (x - cam > -16 && x - cam < 320) spr_(x - cam, y, 5, P2 | (T_SPR + 96 + (f >> 3 & 1) * 4) | (en[i].dx < 0 ? 0x800 : 0));
            if (X + 18 > x && X + 5 < x + 16 && Y + 32 > y && Y < y + 16) { burst(x + 4, y); en[i].x = cam + 380; en[i].y = 0; vy = -0x400; coins++; }
        }
        // coins above the bricks and along the way
        for (s16 k = cam >> 4; k <= (cam >> 4) + 20; k++) if (modu(k, 23) > 4 && modu(k, 23) < 9 && !got[k & 255]) { s16 x = k << 4, y = 84; if (X + 18 > x && X + 5 < x + 16 && Y + 32 > y && Y < y + 16) { got[k & 255] = 1; coins++; burst(x + 4, y + 4); } else spr_(x - cam, y, 5, P2 | (T_SPR + 104 + ((f >> 3) + k & 3) * 4)); }
        if (demo && !(f & 31)) burst(X + 8, Y + 10);
        for (int i = 0; i < 24; i++) if (sp[i].n) { sp[i].n--; sp[i].x += sp[i].dx; sp[i].y += sp[i].dy; sp[i].dy += 4; spr_((sp[i].x >> 4) - cam, sp[i].y >> 4, 0, PRIO | P2 | (T_SPR + 120)); }
        if (X - cam > 130) { cam = X - 130; if (cam > 3700) { for (int i = 0; i < 10; i++) en[i].x -= 0; cam = 3700; } }
        // four layers
        u16 *d = hs; for (int y = 0; y < 224; y++) { *d++ = -cam; *d++ = y < 100 ? -(cam >> 4) - (f >> 3) : y < 150 ? -(cam >> 3) : y < 196 ? -(cam >> 2) : -((s32)cam * (y - 130) >> 8); }
        next(); if (!demo && !(f & 15)) text(WIN, 15, 1, num(coins, 3), PRIO);
    }
    reg(0, 4); return coins;
}
// 9: everything at once: a fast scene that needs nearly all of the machine
static void p_all(void) {
    clear(); far_(); grid(P0);
    for (int y = 0; y < 8; y++) { CTRLL = VW(PA + ((y + 10) * 64 + 12) * 2); for (int x = 0; x < 16; x++) DATA = PRIO | P3 | (T_CUBE + (y + 3) * 16 + x); }
    reg(11, 7); reg(12, 0x89); begin(8, "ALL AT ONCE"); reg(7, 0); sky(rast[0], 0, 1); sky(rast[1], 0, 1); reg(10, 3); reg(0, 0x14);
    for (int f = 0; f < FRAMES; f++) {
        dma(hs, VW(HS), 448); dma(cube + (f >> 1 & 7) * 7168 + 1536, VW(T_CUBE * 32 + 1536), 2048);
        u16 *d = hs; u16 a = f * 2; for (int y = 0; y < 224; y++) { *d++ = sine[a++ & 255] >> 3; *d++ = -f; }
        for (int i = 0; i < 32; i++) { u16 a = f * 2 + i * 24; spr_(148 + (sine[a & 255]), 100 + (sine[(a + (f >> 1) + 64) & 255] >> 1), i & 3 ? 5 : 15, i & 3 ? P2 | (T_SPR + 104 + (i & 3) * 4) : i & 4 ? P3 | (T_SPR + 16) : P2 | T_SPR); }
        next();
    }
    reg(0, 4); end(0, sum(T_CUBE * 32, 0x800));
}
static const char *const names[PARTS] = { "PROCESSOR", "COPYING", "80 SPRITES", "LINE SCROLL", "COLUMN SCROLL", "LINE INTERRUPTS", "SHADOW LIGHT", "GAME", "ALL AT ONCE" };
static void results(void) {
    clear(); reg(7, 28); text(PA, 13, 3, "TEST FINISHED", P0); text(PA, 2, 6, "PART            AVG MAX LOST SCORE", P0);
    for (int i = 0; i < PARTS; i++) { res_t *r = &out.r[i]; int y = 8 + i; text(PA, 2, y, names[i], P0); text(PA, 18, y, num(r->avg, 3), P0); text(PA, 22, y, num(r->max, 3), P0); text(PA, 27, y, num(r->lost, 3), P0); text(PA, 31, y, num(r->score, 5), P0); }
    u32 c = 0; for (int i = 0; i < PARTS; i++) c = (c << 3 | c >> 29) ^ out.r[i].check; text(PA, 2, 19, "CHECK", P0); text(PA, 18, 19, hex(c, 8), P0); text(PA, 2, 22, "AVG AND MAX: LINES OF 262 A FRAME", P0); text(PA, 8, 25, "START: PLAY THE GAME", P0);
    out.done = 1; res_t keep = out.r[8]; begin(8, "RESULTS"); out.r[8] = keep; for (int f = 0; f < 1200 && !(pad & 0x80); f++) { u16 m = out.r[8].max; next(); out.r[8].max = m; }
}
int main(void) {
    out.magic = 0x42454e43; PAD[6] = 0x40;
    static const u8 r[] = { 4, 0x34, PA >> 10, WIN >> 10, PB >> 13, SAT >> 9, 0, 0, 0, 0, 255, 0, 0x81, HS >> 10, 0, 2, 1, 0, 2 }; for (int i = 0; i < (int)sizeof r; i++) reg(i, r[i]);
    fill(0, 0xffff, 0); busy(); reg(15, 2);
    dma(font, VW(T_FONT * 32), 96 * 16); dma(fg, VW(T_FG * 32), 32 * 16); dma(bg, VW(T_BG * 32), 8192); dma(spr, VW(T_SPR * 32), 122 * 16);
    // the sound processor's program, and where its list is
    volatile u16 *br = (volatile u16 *)0xa11100, *rs = (volatile u16 *)0xa11200; volatile u8 *z = (volatile u8 *)0xa00000; *rs = 0x100; *br = 0x100; while (*br & 0x100) ;
    for (const u8 *p = z80_code; p < z80_code_end; ) *z++ = *p++; u16 bank = (u32)song >> 15; ((volatile u8 *)0xa01ff0)[0] = bank; ((volatile u8 *)0xa01ff0)[1] = bank >> 8; ((volatile u8 *)0xa01ff4)[0] = 0;
    *(volatile u8 *)0xc00011 = 0x9f; *(volatile u8 *)0xc00011 = 0xbf; *(volatile u8 *)0xc00011 = 0xdf; *(volatile u8 *)0xc00011 = 0xff;
    *rs = 0; for (int i = 0; i < 50; i++) __asm__ volatile("nop"); *rs = 0x100; *br = 0;
    // battery memory: how often it has been started
    volatile u8 *sv = (volatile u8 *)0x200001; *(volatile u8 *)0xa130f1 = 1; u16 runs = sv[0] == 'B' && sv[2] == '6' ? sv[4] << 8 | sv[6] : 0; runs++; sv[0] = 'B'; sv[2] = '6'; sv[4] = runs >> 8; sv[6] = runs; runs = sv[4] << 8 | sv[6]; *(volatile u8 *)0xa130f1 = 0;
    for (;;) {
        clear(); far_(); reg(7, 16); text(PA, 15, 8, "GENBENCH60", P0); text(PA, 13, 25, "SAVED RUNS", P0); text(PA, 24, 25, num(runs, 3), P0); text(PA, 7, 11, "A TEST OF SPEED AND PICTURE", P0); text(PA, 9, 20, "START: PLAY THE GAME", P0); text(PA, 6, 22, "WAIT: NINE TESTS, 40 SECONDS", P0);
        begin(0, "TITLE"); int go = 0; for (int f = 0; f < TITLE && !go; f++) { spr_(144, 110, 11, P2 | (T_SPR + 48 + (f >> 2 & 3) * 12)); next(); go = pad & 0x80; }
        if (go) { while (pad & 0x80) next(); play(0, 0); continue; }
#ifdef ONLY      // one part again and again, to measure it
        for (;;) { static void (*const f[])(void) = { p_cpu, p_dma, p_spr, p_lines, p_cols, p_hint, p_shadow, 0, p_all }; if (f[ONLY - 1]) f[ONLY - 1](); else play(1, FRAMES * 2); }
#endif
        p_cpu(); p_dma(); p_spr(); p_lines(); p_cols(); p_hint(); p_shadow(); u16 c = play(1, FRAMES * 2); lines >>= 1; end(c, (u32)px + py); p_all(); results(); if (pad & 0x80) { while (pad & 0x80) next(); play(0, 0); }
    }
}

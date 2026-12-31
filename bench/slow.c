// The slowdown scenes: what real games do in the places where UltraGen64 dropped frames. Each one does a single thing that is slow for an
// emulator and easy for a Genesis, and was written from scratch. Part of main.c with TOOLS; tools.c shows them. README.md names the games.
extern res_t slow_res[];
extern void run_(const u32 *table, u32 n, u16 *record), hwork(void), fill_(u32 to, const u16 *from, u32 words), waitloop_(void), race_(const u16 *list, u32 lines), buses_(const u8 *bytes, u32 n), own_(void), own_end(void), chip_(const u8 *list, u32 n), copies_(const u8 *code, const u16 *a0, const u16 *a1, void *a2, u16 *a3);
extern void asks_(u16 *record, u32 lines); enum { OWN_FROM1 = 6, OWN_FROM2 = 15 };      // where its two addresses stand, in words
extern const u32 work_[], worlds_[], rows_[]; extern const u8 z80_mix[], z80_mix_end[];
#define RECORD (buf.w + 3400)       // 64 words that the made-up routines work on
static u32 record(void) { u32 c = 0; for (int i = 0; i < 64; i++) c = (c << 1 | c >> 31) + RECORD[i]; return c; }
static void slow_begin(int i) {
    part = SLOW + i; res = &slow_res[i]; out.part = SLOW + i; over = 0; lines = 0; tick_ = 0; seed = 777 + i; res->max = 0; for (int k = 0; k < 64; k++) RECORD[k] = rnd();
    text(WIN, 1, 1, num(i + 1, 2), PRIO); text(WIN, 3, 1, "/", PRIO); text(WIN, 4, 1, num(SLOWS, 2), PRIO); text(WIN, 7, 1, slow_names[i], PRIO); text(WIN, 23, 1, "LINE     DROP", PRIO); HOOK(hud); SR(0x2500); sync(); reg(7, 17);
}
static void slow_end(u32 check) { reg(0, 4); handler(hint); dark(); SR(0x2300); end(0, check); }
// something that moves in each frame: Reddy runs, coins turn
static void coins_(int f, int y) { for (int i = 0; i < 8; i++) spr_(((i * 40 - f * 2) & 319) + 2, y + (sine[(f * 4 + i * 32) & 255] >> 4), 5, P2 | (T_SPR + S_COIN + ((f >> 2) + i & 3) * 4)); }
static void runner(int f) { hero_(136, 164, RUN + modu(f >> 2, 12), 0); coins_(f, 60); }

// In the cartridge the routines' addresses have a mark in the top byte (slowcode.py), in RAM they don't
#define TABLE ((u32 *)wide)
static void table_(const u32 *from, u16 n) { u32 *d = TABLE; while (n--) *d++ = *from++ & 0xffffff; }

// 1: an interrupt on every line while the 68000 runs code without loops, so it is interrupted at a different place each time
static void s_lines(void) {
    clear(8); far_(); table_(work_, 60); for (int y = 0; y < 232; y++) rast[0][y * 2] = skies[SUNSET * 261 + y];
    slow_begin(0); reg(7, 0); SR(0x2700); handler(hwork); SR(0x2500); reg(10, 0);
    for (int f = 0; f < FRAMES; f++) { if (f == 1) reg(0, 0x14); for (int y = f & 7; y < 224; y += 8) rast[0][y * 2 + 1] = sine[(f * 2 + y) & 255] >> 5; runner(f); run_(TABLE, 60, RECORD); next(); hlist = rast[0]; }
    slow_end(record());
}
// 2: one long loop writes to video memory word by word, from the blank until far into the frame. Line interrupts are on, but masked
static void s_fill(void) {
    clear(12); far_(); CTRL = 0x8f02; for (int y = 0; y < 8; y++) { CTRLL = VW(PA + ((y + 9) * 64 + 4) * 2); for (int x = 0; x < 32; x++) DATA = P3 | (T_CUBE + (y >> 2) * 64 + (x >> 2 & 3) * 16 + (x & 3) * 4 + (y & 3)); }
    load(boss, T_CUBE, 128); slow_begin(1); reg(10, 0);
    for (int f = 0; f < FRAMES; f++) { if (f) { SR(0x2500); reg(0, 0x14); fill_(VW(T_CUBE * 32), (const u16 *)(boss + (f >> 3 & 7) * 4096ul), 2048); } runner(f); next(); }
    slow_end(sum(T_CUBE * 32, 2048));
}
// 3: line interrupts are on but masked, and the 68000 waits for the end of the frame in an idle loop
static void s_wait(void) {
    clear(3); far_(); table_(work_, 60); slow_begin(2); reg(10, 0);
    for (int f = 0; f < FRAMES; f++) {
        runner(f); run_(TABLE, 24, RECORD); if (!f) { next(); reg(0, 0x14); SR(0x2500); continue; }
        u16 n = vints, l = n ? 262 : line(); over += n; lines += l; if (l > res->max) { res->max = l; WORST; } HOOK(control); vints = 0; waitloop_(); vints = 0;      // next(), but for the loop
        sat[satn * 4 - 3] &= 0xff00; dma(sat, VW(SAT), satn * 4); satn = 0; if (pose != posed) { dma(hero + pose * 1152ul, VW(T_HERO * 32), 576); posed = pose; }
        if (!(tick_ & 7)) { text(WIN, 28, 1, num(l, 3), PRIO); text(WIN, 37, 1, num(over, 3), PRIO); } tick_++; out.frame = tick_; padold = pad; pad = rdpad();
    }
    slow_end(record());
}
// 4: the 68000 waits for each line and writes a colour and both vertical scroll values, most of them unchanged
static void s_race(void) {
    clear(3); far_(); map(PA, 0, 0, 64, 21, bgmap, P1 | T_BG); u16 *d = buf.w; for (int y = 0; y < 170; y++) { *d++ = skies[SUNSET * 261 + (y & -16)]; *d++ = 0; *d++ = 0; }
    slow_begin(3); reg(7, 0);
    for (int f = 0; f < FRAMES; f++) { for (int y = 0; y < 5; y++) buf.w[(150 + y) * 3 + 2] = sine[(f * 4 + y * 8) & 255] >> 5; runner(f); race_(buf.w, 170); CTRLL = 0x40000010; DATAL = 0; next(); }
    slow_end(0);
}
// 5: the 68000 waits for the end of each line by reading the video chip's status, thousands of times a frame
static void s_status(void) {
    clear(3); far_(); slow_begin(4);
    for (int f = 0; f < FRAMES; f++) { runner(f); asks_(RECORD, 190); next(); }
    slow_end(record());
}
// 6: tile graphics are sent to video memory while the frame is being drawn, a few bytes a line, in every other frame
static void s_stream(void) {
    clear(12); far_(); CTRL = 0x8f02; for (int y = 0; y < 24; y++) { CTRLL = VW(PA + (y + 4) * 128); for (int x = 0; x < 64; x++) DATA = PRIO | (T_CUBE + modu(y, 6) * 16 + (x & 15)); }
    load(fire, T_CUBE, 128); slow_begin(5); u16 flame = 0;
    for (int f = 0; f < FRAMES; f++) { spr_(136, 90, 15, P2 | (T_SPR + S_BALL)); coins_(f, 40); if (f & 1) { while (CTRL & 8) ; fill_(VW(T_CUBE * 32), (const u16 *)(fire + flame * 4096ul), 1536); if (++flame == 6) flame = 0; } next(); }
    slow_end(sum(T_CUBE * 32, 1536));
}
// 7: unrolled code: hundreds of copy instructions in a row instead of a loop. Every half second it is a different routine
static void s_rows(void) {
    clear(3); far_(); u16 *m = wide + 4096; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) *m++ = (x + y & 15) < 4 ? P2 | (T_FG + 1) : 0; slow_begin(6);
    for (int f = 0; f < FRAMES; f++) {
        const u8 *code = (const u8 *)(rows_[modu(divu(f, 30), 8)] & 0xffffff); CTRLL = VW(PA + 5 * 128);
        for (u16 k = 0; k < 4; k++) { u16 skip = (f * 5 + k * 11 & 63) * 2; copies_(code + skip, wide + 4096 + (f & 15) * 2, wide + 4096 + k * 64, k ? (void *)(wide + 9000) : (void *)&DATA, wide + 9100); }      // (only the first one goes to the video chip)
        runner(f); next();
    }
    u32 c = sum(PA + 5 * 128, 600); for (int i = 0; i < 600; i++) c = (c << 1 | c >> 31) + wide[9100 + i]; slow_end(c);
}
// 8: a new scene every 48 frames, each with 150 routines that have not run before
static void s_scenes(void) {
    clear(3); far_(); slow_begin(7); u16 s = 0, n = 0; table_(worlds_, 150); static const u8 look_[5] = { 3, 8, 12, 5, 2 };
    for (int f = 0; f < FRAMES; f++) { if (n == 48) { n = 0; s++; table_(worlds_ + s * 150, 150); colors(look_[s]); } n++; runner(f); run_(TABLE, 150, RECORD); next(); }
    slow_end(record());
}
// 9: the line interrupt's code is in RAM and changes the addresses in its own instructions on every line
static void s_own(void) {
    clear(8); far_(); table_(work_, 60); for (int i = 23; i >= 0; i--) TABLE[64 + i] = TABLE[i]; u16 *code = wide; for (const u16 *p = (const u16 *)own_; p < (const u16 *)own_end; ) *code++ = *p++; *(u32 *)(wide + 19) = (u32)&wide[OWN_FROM1]; *(u32 *)(wide + 22) = (u32)&wide[OWN_FROM2];
    for (int y = 0; y < 232; y++) rast[0][y] = skies[SUNSET * 261 + y], rast[1][y] = 0;
    slow_begin(8); reg(7, 0); SR(0x2700); handler((void (*)(void))wide); SR(0x2500); reg(10, 0);
    for (int f = 0; f < FRAMES; f++) {
        wide[OWN_FROM1] = (u16)(u32)rast[0]; wide[OWN_FROM2] = (u16)(u32)rast[1]; if (f == 1) reg(0, 0x14);     // back to the top
        for (int y = 168; y < 224; y++) rast[1][y] = sine[(y * 6 + f * 4) & 255] >> 5; runner(f); run_(TABLE + 64, 24, RECORD); next();
    }
    slow_end(record());
}
// 10: the Z80 is never idle, and the 68000 takes its bus 150 times a frame to write one byte
#define ZBUS (*(volatile u16 *)0xa11100)
#define ZRESET (*(volatile u16 *)0xa11200)
static void s_z80(void) {
    clear(3); far_(); volatile u8 *z = (volatile u8 *)0xa00000; ZRESET = 0x100; ZBUS = 0x100; while (ZBUS & 0x100) ; for (const u8 *p = z80_mix; p < z80_mix_end; ) *z++ = *p++;
    for (int i = 0; i < 256; i++) ((volatile u8 *)0xa01000)[i] = 64 + (sine[i] >> 3); ZRESET = 0; for (int i = 0; i < 50; i++) __asm__ volatile("nop"); ZRESET = 0x100; ZBUS = 0;
    slow_begin(9); for (int f = 0; f < FRAMES; f++) { runner(f); buses_(buf.b, 150); for (int i = 0; i < 150; i += 8) buf.b[i] = (f >> 5) + (i >> 5); next(); }
    slow_end(0);
}
// 11: the FM chip's busy flag is read before each write, as more than half of all games do
static void s_chip(void) {
    clear(3); far_(); while (ZBUS = 0x100, ZBUS & 0x100) ; u8 *p = buf.b;
    for (int c = 0; c < 3; c++) { for (int o = 0; o < 16; o += 4) { *p++ = 0x30 + o + c; *p++ = 1; *p++ = 0x40 + o + c; *p++ = 127; *p++ = 0x50 + o + c; *p++ = 31; *p++ = 0x60 + o + c; *p++ = 0; *p++ = 0x70 + o + c; *p++ = 0; *p++ = 0x80 + o + c; *p++ = 15; } *p++ = 0xb0 + c; *p++ = 7; *p++ = 0xb4 + c; *p++ = 0xc0; }
    static const u16 tone[3] = { 0x1a84, 0x1b2b, 0x1bc5 }; for (int c = 0; c < 3; c++) { *p++ = 0xa4 + c; *p++ = tone[c] >> 8; *p++ = 0xa0 + c; *p++ = tone[c]; } *p++ = 0x2b; *p++ = 0; for (int c = 0; c < 7; c++) if (c != 3) { *p++ = 0x28; *p++ = c < 3 ? 0xf0 + c : c; }
    chip_(buf.b, p - buf.b >> 1); slow_begin(10);
    for (int f = 0; f < FRAMES; f++) { runner(f); p = buf.b; for (int i = 0; i < 40; i++) for (int c = 0; c < 3; c++) { *p++ = 0x4c + c; *p++ = 46 + (sine[(f * 2 + c * 80) & 255] >> 4); } chip_(buf.b, 120); next(); }
    for (int c = 0; c < 3; c++) buf.b[c * 2] = 0x28, buf.b[c * 2 + 1] = c; chip_(buf.b, 3); ZBUS = 0; slow_end(0);
}
// 12: an address register holds a flag in its top byte, which the 68000 ignores. It starts in the middle of the scene, as in games where
// a level or a race brings it: whatever an emulator assumed about these registers is wrong from then on
static void s_flags(void) {
    clear(3); far_(); table_(worlds_, 150); slow_begin(11);
    for (int f = 0; f < FRAMES; f++) { runner(f); run_(TABLE, 120, RECORD); run_(TABLE + 120, 30, f < 60 ? RECORD : (u16 *)(((u32)RECORD & 0xffffff) | 0x80000000 | (u32)(f & 3) << 28)); next(); }
    slow_end(record());
}
static void (*const slow_f[SLOWS])(void) = { s_lines, s_fill, s_wait, s_race, s_status, s_stream, s_rows, s_scenes, s_own, s_z80, s_chip, s_flags };

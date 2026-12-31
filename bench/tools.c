// What START on the title opens: every test by itself, with pause and single pictures, loads to turn up until pictures are lost,
// sound against picture, a check against a real Genesis, and a run for hours that keeps the first error.
// The tests in here are a second copy of the tour's (main.c with TOOLS), which looks in here at the end of every picture. All of
// it has its own place in the cartridge and takes over the tour's RAM, so nothing changes what the tour asks of the machine.
// This file starts with main.c's helpers. Its variables lie where a test has its largest table (link.ld), so whatever has to
// outlive a test is marked KEEP.
#define PAGES
#include "main.c"
#define KEEP __attribute__((section(".bss.keep")))
extern u16 t_rast[2][512], t_pad, t_padold, t_tick_; extern u32 t_buf[1800]; extern u32 t_clist[2][102 * 3]; extern u16 t_hs[448], t_vs[40]; extern int tests(void);
enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, B_ = 16, C_ = 32, A_ = 64, START = 128 };
enum { WHITE = P0 | PRIO, RED = P1 | PRIO, GREEN = P3 | PRIO };        // on the tools' own pages
extern void hcount(void), hplace(void), hsome(void), leave_(void), start(void);
extern const u8 z80_count[], z80_count_end[], z80_irq[], z80_irq_end[], z80_rom[], z80_rom_end[], tone_code[], tone_code_end[];
KEEP res_t slow_res[SLOWS]; KEEP static u8 slow_n64[SLOWS]; KEEP volatile u16 hits, left; KEEP u16 trap_got, maxat, pick, shows; KEEP u32 crash_regs[16]; KEEP void *trap_to, *trap_sp; KEEP u8 rows;

// A letter box for the N64's meters (debug.z64), found through out.vram. The first three words are the game's, the rest the N64's:
// loads in thousandths of a picture's time, counts since `reset` last changed.
struct mail { u16 magic, state, reset, beat, load[3], most[3], repeated, late, left, gaps, store, version, low; };
KEEP volatile struct mail mail;
KEEP static u16 beat_; KEEP static u8 n64;       // is it there? it counts pictures
static void listen(void) { u16 b = mail.beat; n64 = mail.version && b != beat_ ? 60 : n64 ? n64 - 1 : 0; beat_ = b; }
static u16 n64_lost(void) { return mail.repeated + mail.left + mail.gaps; }

KEEP static u8 tool, can, again, tuned; KEEP static u16 stopped, loop_, cur, verdict_; KEEP static const char *doing;
static const char *const kinds[] = { "PASS", "LATE", "RESULT", "TIME", "REPEATED", "LEFT OUT", "SOUND GAP", "CHECK", "STOPPED", "50HZ" };
enum { PASS, LATE, RESULT, TIME, REPEATED, LEFT_OUT, GAP, CHECK, HALTED, FIFTY };
static struct { u16 rounds, minutes, errors, round, test, kind, value; } run_ KEEP;

static void line_(int y, const char *s, u16 at) { char t[41]; int i = 0; while (s[i] && i < 40) t[i] = s[i], i++; while (i < 40) t[i++] = ' '; t[40] = 0; text(WIN, 0, y, t, at); }
static void put(int x, int y, const char *s, u16 at) { text(PA, x, y, s, at); }
static void number(int x, int y, u16 v, int d, u16 at) { put(x, y, num(v, d), at); }

// What the tests call, at their start and when the work for a picture is done. In here only what is kept may be used.
static void win(int x, const char *s) { text(WIN, x, 2, s, PRIO); }
static void win_(int x, u16 v, int d) { CTRL = 0x8f02; CTRLL = VW(WIN + 256 + x * 2); u16 p = 1; while (--d) p *= 10; for (; p; p = divu(p, 10)) DATA = PRIO + 16 + modu(divu(v, p), 10); }
void hud(void) {      // the third row of the window
    if (rows < 3) return;
    win(0, "                                        ");
    if (tool == 4) {
        win(1, "ROUND"); win_(7, run_.rounds, 4); win(12, "ERR"); win_(16, run_.errors, 4);
        if (run_.kind) { win(21, "R"); win_(22, run_.round, 4); win_(27, run_.test, 2); win(30, kinds[run_.kind]); }
    } else if (stopped) { win(1, "PICTURE"); win_(9, t_tick_, 3); win(14, doing ? n64 ? "A:STEP           B:MENU" : "B:STEP           A:MENU" : n64 ? "A:STEP  R:AGAIN  B:MENU" : "B:STEP  C:AGAIN  A:MENU"); }
    else if (doing) win(1, doing);
    else { win(1, "LOOP"); win_(6, loop_, 3); if (loop_ > 1) { win(11, "MAX AT"); win_(18, maxat, 3); win(24, kinds[verdict_]); } }
}
// a picture that stays: its line interrupts need their list again in every blank, and what the part itself sets there
static void hold(void) {
    vints = 0; while (!vints) ; vints = 0; hnext = t_rast[shows][0]; hlist = t_rast[shows] + 1;
    if (out.part == 9) { CTRLL = 0x40020010; DATA = 200; }
    if (out.part == 14) { hlist = (const u16 *)t_clist[(t_tick_ - 1) & 1]; hskip = 54; dma(pals + 14 * 64 + 17, 0xc0220000, 15); CTRLL = 0xc0000000; DATA = pals[14 * 64 + 16]; CTRLL = 0x40020010; DATA = 198; }
}
static void keep(int save);
static void out_of(u16 hit) { again = hit & C_; stopped = 0; if (tool == 4) keep(1); leave_(); }
// Before the wait for the blank, when it costs the test nothing: START stops and goes on, B shows one more picture, C starts the test again, A leaves it
void control(void) {
    mail.state = tool << 8 | (stopped != 0); listen(); if (!can) return;
    KEEP static u16 held; const u16 out_ = doing || tool == 4 ? A_ : A_ | C_; u16 hit = t_pad & ~t_padold; if (hit & out_) out_of(hit);
    if (hit & (START | B_)) stopped = 1, held = 0;
    if (!stopped || !t_tick_) return;       // (at the start of a test there is no picture yet)
    mail.state |= 1;
    for (u16 new = 1;; new = 0) {
        hold(); if (new) hud();        // only in the blank: a line interrupt would come in between and take the writes elsewhere
        t_padold = t_pad; t_pad = rdpad(); hit = t_pad & ~t_padold;
        if (hit & out_) out_of(hit);
        if (hit & START) { stopped = 0; hud(); return; }
        held = t_pad & B_ ? held + 1 : 0; if (hit & B_ || (held > 24 && !(held & 3))) return;
    }
}

// ---- sound: the driver of the tour's tune, a driver for steady tones, or none
static volatile u8 *const z80 = (volatile u8 *)0xa00000;
#define BUS (*(volatile u16 *)0xa11100)
#define RESET (*(volatile u16 *)0xa11200)
#define TONES (*(volatile u8 *)0xc00011)
static u8 fmn;
static void bus(void) { BUS = 0x100; while (BUS & 0x100) ; }
static void hush(void) { for (u8 v = 0x9f; ; v += 0x20) { TONES = v; if (v == 0xff) break; } }
static void driver(const u8 *p, const u8 *e) {
    fmn = 0; RESET = 0x100; bus(); volatile u8 *z = z80; while (p < e) *z++ = *p++; hush();
    u16 bank = (u32)song >> 15; z80[0x1ff0] = bank; z80[0x1ff1] = bank >> 8; z80[0x1ff4] = 0; z80[0x1f00] = 0;
    RESET = 0; for (int i = 0; i < 50; i++) __asm__ volatile("nop"); RESET = 0x100; BUS = 0; tuned = p == z80_code_end;
}
static void tune(void) { if (!tuned) driver(z80_code, z80_code_end); tuned = 1; }
static u8 fmlist[240];
static void fm(u8 port, u8 r, u8 v) { fmlist[fmn++] = port; fmlist[fmn++] = r; fmlist[fmn++] = v; }
static void fm_go(void) {       // hands the list to the driver
    if (!fmn) return;
    for (;;) { bus(); if (!z80[0x1f00]) break; BUS = 0; for (int i = 0; i < 50; i++) __asm__ volatile("nop"); }
    for (int i = 0; i < fmn; i++) z80[0x1c00 + i] = fmlist[i];
    z80[0x1f00] = divu(fmn, 3); BUS = 0; fmn = 0;
}
static void sine_(int on) { bus(); z80[0x1f01] = on ? 0x1e : 0x1d; BUS = 0; }
static void fm_tone(int c, u16 f, int block, u8 level, u8 pan) {      // one operator, so a pure sine; level 127 = silent
    u8 p = c > 2 ? 2 : 0, k = p ? c - 3 : c; fm(0, 0x28, p ? k + 4 : k); if (level == 127) return;
    for (int o = 0; o < 16; o += 4) { fm(p, 0x30 + o + k, 1); fm(p, 0x40 + o + k, o ? 127 : level); fm(p, 0x50 + o + k, 31); fm(p, 0x60 + o + k, 0); fm(p, 0x70 + o + k, 0); fm(p, 0x80 + o + k, 15); }
    fm(p, 0xb0 + k, 7); fm(p, 0xb4 + k, pan); fm(p, 0xa4 + k, block << 3 | f >> 8); fm(p, 0xa0 + k, f); fm(0, 0x28, 0xf0 | (p ? k + 4 : k));
}
static void psg(int c, u16 period, u8 quiet) { TONES = 0x80 | c << 5 | (period & 15); if (c < 3) TONES = period >> 4 & 63; TONES = 0x90 | c << 5 | quiet; }

// ---- pages of text: plain ground, PASS in green, FAIL in red
static u16 press(void) { next(); listen(); mail.state = tool << 8 | 2; return pad & ~padold; }        // the buttons that went down
// the N64's pad has other names: its B is the A of the Genesis, its A the B, and R the C (src/main.c)
static void a_menu(int y) { put(1, y, n64 ? "B: MENU" : "A: MENU", WHITE); }
static void curtain(void) {     // takes away whatever was there: results have the free tiles, the scroll table or the table in RAM in them. Interrupts are on again, as after a part of the tour
    reg(0, 4); handler(hint); SR(0x2300); for (int i = 0; i < 448; i++) t_hs[i] = 0; for (int i = 0; i < 40; i++) t_vs[i] = 0; for (int i = 0; i < 1800; i++) t_buf[i] = 0;
    shown = 1; dark(); fill(FREE, 0x1000, 0); busy(); SR(0x2300);
}
static void page(const char *title, int kind) { mail.state = tool << 8 | 2;
    rows = 2; can = 0; stopped = 0; tool = kind; pick = PARTS; pad = 0xff; curtain(); clear(18); res_t first = out.r[0]; static res_t none; begin(0, title); out.r[0] = first; res = &none; none.max = 0; reg(7, 16); line_(1, "", PRIO); text(WIN, 1, 1, "GENBENCH60", PRIO); text(WIN, 13, 1, title, PRIO); press(); press();
    static const u16 tint[4] = { 0x0c0, 0x4e6, 0x22e, 0x88e }; CTRL = 0x8f02;
    for (int i = 0; i < 2; i++) { u32 a = 0xc0000000 + ((i ? 16ul : 48ul) * 2 << 16); CTRLL = a + (12ul * 2 << 16); DATA = tint[i * 2]; CTRLL = a + (15ul * 2 << 16); DATA = tint[i * 2 + 1]; CTRLL = a + (2ul << 16); DATA = 0; }
    CTRLL = 0xc0200000; DATA = 0x400; 
}
static void wait_(u16 n) { while (n--) next(); }
static void rest(u16 n) { while (n--) if (press() & A_) out_of(A_); }

// ---- the 17 tests, by number, and what they come to on a real Genesis
static void one(int n) { if (!tuned) tune(); if (n >= SLOW) tuned = 0; if (n != 17) curtain(); else while (rdpad() & START) ; t_pad = t_padold = 0xff; pick = n; tests(); }       // (the level begins only once START is up, and waits for that with the picture on)
static const res_t refs[PARTS] = {
#include "refs.h"
}, slow_refs[SLOWS] = {
#include "slowrefs.h"
};
static res_t *result(int n) { return n >= SLOW ? &slow_res[n - SLOW] : n < OLD ? &out.r[n] : &out.x[n - OLD]; }
static int near_(u16 a, u16 b, u16 d) { return a - b + d <= d * 2u && a + d >= b && b + d >= a; }
static u16 against(int n, const res_t *w) {
    const res_t *r = result(n); if (r->lost > w->lost) return LATE;
    if (!n) return near_(r->score, w->score, w->score >> 7) ? PASS : TIME;      // as many rounds as fit: the time is the result
    if (r->check != w->check || (r->score != w->score && n != 1)) return RESULT;      // the copying test's score is a time as well
    return near_(r->avg, w->avg, 3) && near_(r->max, w->max, 6) && (n != 1 || near_(r->score, w->score, 3)) ? PASS : TIME;
}
static u16 verdict(int n) { u16 v = against(n, n >= SLOW ? &slow_refs[n - SLOW] : &refs[n]); return v == TIME && CTRL & 1 ? FIFTY : v; }      // (in Europe there is more time for a picture)
static void picker(int n) {
    tune(); rows = 3; can = 1; tool = 0; doing = 0; verdict_ = PASS; mail.reset++;
    for (loop_ = 1;; loop_ = loop_ == 999 ? 2 : loop_ + 1) { one(n); verdict_ = verdict(n); if (loop_ == 1) mail.reset++; }      // (UltraGen64 translates the tools only now, so its first loop is slower)
}
static void table(const char *title, int kind) {
    page(title, kind); put(1, 3, "TEST              AVG MAX LOST SCORE", WHITE);
    for (int i = 0; i < PARTS; i++) {
        res_t *r = result(i); int y = 4 + i; u16 v = verdict(i); number(1, y, i + 1, 2, WHITE); put(4, y, names[i], WHITE);
        number(19, y, r->avg, 3, WHITE); number(23, y, r->max, 3, WHITE); number(28, y, r->lost, 3, WHITE); put(32, y, kinds[v], v == FIFTY ? WHITE : v ? RED : GREEN);
    }
}

// ---- the self-check: what the chips do, in numbers
#include "check.c"
KEEP static u16 failed; KEEP volatile u16 gave[CHECKS]; KEEP static u16 usual[CHECKS]; KEEP static u8 firstbad;
static void checks(const char *title, int kind) {
    page(title, kind); reg(1, 0x74); failed = 0; firstbad = 0; u8 up = 0;       // up: A was up since the page began, which it may have opened
    for (int i = 0; i < CHECKS; i++) {
        if (!(rdpad() & A_)) up = 1; else if (up) out_of(A_);
        int x = 1 + (i & 1) * 20, y = 4 + (i >> 1); put(x, y, check[i].name, WHITE); next(); u16 v = gave[i] = check[i].f(); SR(0x2300); reg(0, 4); reg(15, 2); int pal = CTRL & 1, ok = near_(v, check[i].want, check[i].slack);
        number(x + 9, y, v, 5, WHITE); if (check[i].timed && pal) put(x + 15, y, "50HZ", WHITE); else { put(x + 15, y, ok ? "PASS" : "FAIL", ok ? GREEN : RED); if (!ok) failed++; }
        if (kind == 4) { if (run_.rounds == 1) usual[i] = v; else if (!near_(v, usual[i], check[i].slack) && !firstbad) firstbad = i + 1; }
    }
    tune(); u16 all = CHECKS - failed; number(1, 3 + 2 + (CHECKS + 1) / 2, all, 2, failed ? RED : GREEN); put(4, 5 + (CHECKS + 1) / 2, "OF", WHITE); number(7, 5 + (CHECKS + 1) / 2, CHECKS, 2, WHITE); put(10, 5 + (CHECKS + 1) / 2, "AS ON A REAL GENESIS", WHITE);
}
static void selfcheck(void) {
    checks("SELF-CHECK", 3); put(1, 25, "START: THE 17 TESTS TOO, 80 SECONDS", WHITE); a_menu(26);
    for (;;) { u16 h = press(); if (h & A_) return; if (h & (START | B_ | C_)) break; }
    tune(); doing = n64 ? "SELF-CHECK    B:MENU" : "SELF-CHECK    A:MENU"; for (int i = 0; i < PARTS; i++) { rows = 3; can = 1; tool = 0; one(i); }
    can = 0; doing = 0; table("SELF-CHECK", 3); u16 bad = 0; for (int i = 0; i < PARTS; i++) { u16 v = verdict(i); bad += v && v != FIFTY; }
    number(1, 23, PARTS - bad, 2, bad ? RED : GREEN); put(4, 23, "OF 17 AS ON A REAL GENESIS", WHITE); a_menu(26); while (!press()) ;
}

// ---- for hours: checks and tests, from the second round on in another order each time. The first error stays, in battery memory too.
// What the emulator always does differently is the self-check's business. An error here is what comes out other than in the first
// round, or is late.
static volatile u8 *const batt = (volatile u8 *)0x200001;
static void keep(int save) {
    u16 *w = (u16 *)&run_; *(volatile u8 *)0xa130f1 = 1; volatile u8 *s = batt + 32;
    if (save) { s[0] = 'L'; s[2] = 'R'; for (int i = 0; i < 7; i++) { s[4 + i * 4] = w[i] >> 8; s[6 + i * 4] = w[i]; } }
    else for (int i = 0; i < 7; i++) w[i] = s[0] == 'L' && s[2] == 'R' ? s[4 + i * 4] << 8 | s[6 + i * 4] : 0;
    *(volatile u8 *)0xa130f1 = 0;
}
static void error(u16 test, u16 kind, u16 value) {
    if (run_.errors < 9999) run_.errors++;
    if (!run_.kind) { run_.round = run_.rounds; run_.test = test; run_.kind = kind; run_.value = value; keep(1); }
}
static void first(int y) {
    put(1, y, "ROUNDS", WHITE); number(8, y, run_.rounds, 4, WHITE); put(14, y, "HOURS", WHITE); number(20, y, divu(run_.minutes, 60), 3, WHITE); put(23, y, ":", WHITE); number(24, y, modu(run_.minutes, 60), 2, WHITE); put(28, y, "ERRORS", WHITE); number(35, y, run_.errors, 4, run_.errors ? RED : GREEN);
    if (run_.kind) { put(1, y + 1, "FIRST: ROUND      TEST", WHITE); number(14, y + 1, run_.round, 4, RED); number(24, y + 1, run_.test, 2, RED); put(27, y + 1, kinds[run_.kind], RED); put(37, y + 1, num(run_.value > 999 ? 999 : run_.value, 3), RED); }
}
static void longrun(void) {
    u32 pictures = 0; KEEP static u8 order[PARTS]; KEEP static res_t first_[PARTS]; for (int i = 0; i < 7; i++) ((u16 *)&run_)[i] = 0;
    for (int i = 0; i < PARTS; i++) order[i] = i, first_[i].avg = 0;
    for (;;) {
        run_.rounds++; keep(1); checks("LONG RUN", 4); if (firstbad) error(0, CHECK, firstbad); rest(60);
        for (int i = 0; i < PARTS; i++) {
            int n = order[i]; rows = 3; tool = 4; can = 1; mail.reset++; one(n); const res_t *q = result(n); u16 v = LATE;
            if (!q->lost) { if (!first_[n].avg) first_[n] = *q; v = against(n, &first_[n]); }      // the first time that it wasn't late is the measure
            if (v) error(n + 1, v, v == LATE ? q->lost : maxat);
            if (n64 && run_.rounds > 1) { if (mail.repeated) error(n + 1, REPEATED, mail.repeated); if (mail.left) error(n + 1, LEFT_OUT, mail.left); if (mail.gaps) error(n + 1, GAP, mail.gaps); }      // (in the first round it still translates)
            pictures += n == 7 ? 495 : 255; const u16 minute = CTRL & 1 ? 3000 : 3600; while (pictures >= minute) { pictures -= minute; run_.minutes++; }
        }
        keep(1); table("LONG RUN", 4); first(23); rest(300); pictures += 600;
        seed = run_.rounds * 77; for (int i = PARTS - 1; i > 0; i--) { int k = modu(rnd(), i + 1); u8 t = order[i]; order[i] = order[k]; order[k] = t; }
    }
}

// ---- loads to turn up by hand or by themselves
static const struct { const char *name; u16 step, top; } load_[6] = { { "SPRITES", 4, 80 }, { "THEIR SIZE", 8, 32 }, { "LINE EFFECTS", 16, 224 }, { "SOUND CHANNELS", 1, 10 }, { "PROCESSOR, LINES", 10, 260 }, { "COPIED, BYTES", 512, 7168 } };
KEEP static u16 val[6];
static void work(u16 n) {       // n times 10 lines of sums, shifts, products and memory
    while (n--) __asm__ volatile("lea %0, %%a0\n moveq #32, %%d0\n 1: move.l (%%a0), %%d1\n add.l %%d0, %%d1\n rol.l #3, %%d1\n move.l %%d1, (%%a0)+\n move.w %%d1, %%d2\n mulu.w #181, %%d2\n eor.w %%d2, %%d1\n and.w #255, %%d1\n lsr.w #2, %%d1\n add.w %%d1, (%%a0)\n dbf %%d0, 1b" : : "m"(buf.l[0]) : "d0", "d1", "d2", "a0", "memory", "cc");
}
static void voices(u16 n) {     // as many as wanted: six of the FM chip, then the tone generator's four
    static const u16 f[6] = { 644, 811, 965, 644, 811, 965 };
    for (int c = 0; c < 6; c++) { fm_tone(c, f[c], c < 3 ? 3 : 4, c < n ? 40 : 127, 0xc0); fm_go(); }
    static const u16 p[4] = { 214, 170, 143, 4 }; for (int c = 0; c < 4; c++) psg(c, p[c], c + 6 < n ? 9 : 15);
}
static void bar(int i, int here) {
    int y = 4 + i * 2; put(1, y, here ? ">" : " ", GREEN); put(3, y, load_[i].name, here ? GREEN : WHITE); number(20, y, val[i], 4, here ? GREEN : WHITE);
    char t[15]; u16 n = divu(mulu(val[i], 14), load_[i].top); for (u16 k = 0; k < 14; k++) t[k] = k < n ? '#' : '.'; t[14] = 0; put(25, y, t, here ? GREEN : WHITE);
}
static void sliders(void) {
    KEEP static u8 at, first_; if (!first_) { first_ = 1; val[0] = 16; val[1] = 16; val[2] = 0; val[3] = 0; }
    driver(tone_code, tone_code_end); page("LOAD SLIDERS", 1); wait_(2); fm(0, 0x2b, 0); fm_go(); voices(val[3]);
    CTRLL = VW(0x3f0 * 32); for (int i = 0; i < 8; i++) DATAL = 0x11111111; for (int y = 3; y < 28; y++) if (y < 16 ? !(y & 1) : y != 16 && y != 20 && y != 22 && y != 27) { CTRLL = VW(PB + y * 128); for (int x = 0; x < 64; x++) DATA = PRIO | P3 | 0x3f0; }      // plain ground behind the words, in front of the sprites
    static struct { s16 x, y, dx, dy; } o[80]; for (int i = 0; i < 80; i++) { o[i].x = modu(rnd(), 288) << 4; o[i].y = (modu(rnd(), 170) + 16) << 4; u16 r = rnd(); o[i].dx = r & 1 ? 16 : -16; o[i].dy = r & 2 ? 16 : -16; }
    for (int k = 0; k < 2; k++) for (int y = 0; y < 232; y++) { rast[k][y * 2] = skies[NIGHT * 261 + y]; rast[k][y * 2 + 1] = 0; }
    put(1, 17, "UP DOWN: WHICH  LEFT RIGHT: HOW MUCH", WHITE); put(1, 18, n64 ? "R: UP BY ITSELF UNTIL PICTURES ARE LOST" : "C: UP BY ITSELF UNTIL PICTURES ARE LOST", WHITE); put(1, 19, n64 ? "A: ALL DOWN TO 0   B: MENU" : "B: ALL DOWN TO 0   A: MENU", WHITE);
    static const char *const chip[4] = { "68000", "N64 PROCESSOR", "N64 RSP", "N64 GRAPHICS" }, *const count[4] = { "LATE", "LOST", "GAPS", "" };
    for (int i = 0; i < (n64 ? 4 : 1); i++) { put(1, 23 + i, chip[i], WHITE); put(19, 23 + i, "%  MOST", WHITE); put(30, 23 + i, "%", WHITE); put(33, 23 + i, count[i], WHITE); }
    if (!n64) put(1, 24, "THE N64'S SHARE: PLAY IT WITH DEBUG.Z64", WHITE);
    for (int i = 0; i < 6; i++) bar(i, i == at);
    u16 up = 0, clock = 0, held = 0, fresh = 3, l = 0;        // fresh: pictures until the counts begin anew, after a change
    for (;;) {
        // One of the numbers below in each picture, so that they cost nearly nothing. It is made ready before the blank, where the copy
        // needs all the time that there is
        u16 q = tick_ & 3, y = tick_ >> 2 & 3, v = y == 0 ? divu(mulu(q == 0 ? l : res->max, 100), 262) : divu(q == 0 ? mail.load[y - 1] : mail.most[y - 1], 10);
        if (q == 2) v = y == 0 ? over : y == 1 ? mail.repeated + mail.left : mail.gaps;
        const u16 at_ = (q == 2 && v) || (q == 1 && y && v > 100) ? RED : WHITE; const char *digits = num(v > 999 ? 999 : v, 3); u16 hit = press();
        if (val[5]) dma(large, VW(T_CUBE * 32), val[5] >> 1);
        if (q < 3 && (y == 0 || n64) && !(y == 3 && q == 2)) put(q == 0 ? 16 : q == 1 ? 27 : 37, 23 + y, digits, at_);
        if (hit & A_) { voices(0); return; }
        held = pad & (LEFT | RIGHT) ? held + 1 : 0; int d = hit & RIGHT || (held > 20 && !(held & 3) && pad & RIGHT) ? 1 : hit & LEFT || (held > 20 && !(held & 3) && pad & LEFT) ? -1 : 0;
        if (hit & (UP | DOWN)) { int b = at; at = modu(at + (hit & UP ? 5 : 1), 6); bar(b, 0); bar(at, 1); up = 0; put(1, 21, "                                      ", WHITE); }
        if (d) up = 0;
        if (hit & B_) { up = 0; for (int i = 0; i < 6; i++) { val[i] = i == 1 ? 16 : 0; bar(i, i == at); } voices(0); fresh = 3; }
        if (hit & C_) { up = !up; fresh = 3; put(1, 21, up ? "GOING UP                              " : "                                      ", WHITE); }
        if (fresh && !--fresh) { over = 0; res->max = 0; mail.reset++; clock = 0; }
        if (up && !fresh && ++clock == 60) {       // a second without a loss: one more
            clock = 0; u16 lost = over, far = n64 ? n64_lost() : 0;
            if (lost || far) { put(1, 21, "THE LIMIT IS", GREEN); d = -1; up = 0; put(20, 21, lost ? "THE 68000 IS LATE" : "THE N64 IS LATE  ", RED); }
            else if (val[at] >= load_[at].top) { up = 0; put(1, 21, "NO LIMIT: NOTHING WAS LOST AT ", GREEN); number(31, 21, val[at], 4, GREEN); fresh = 3; }
            else d = 1;
            if (d < 0) number(14, 21, val[at] ? val[at] - load_[at].step : 0, 4, GREEN);
        }
        if (d && (d > 0 ? val[at] < load_[at].top : val[at] >= load_[at].step + (at == 1 ? 8 : 0))) { val[at] += d * load_[at].step; bar(at, 1); if (at == 3) voices(val[3]); fresh = 3; }
        // line interrupts for as many lines as wanted
        if (val[2]) { left = val[2]; reg(10, 0); handler(hsome); reg(0, 0x14); }
        static const u16 size[5] = { 0, 0, 5, 10, 15 }, tile[5] = { T_SPR + S_LAMP, T_SPR + S_LAMP, T_SPR + S_COIN, T_SPR + S_BUG, T_SPR + S_BALL }; u16 k = val[1] >> 3;
        for (u16 i = 0; i < val[0]; i++) { s16 x = o[i].x += o[i].dx, y = o[i].y += o[i].dy; if (x < 0 || x > 4736) o[i].dx = -o[i].dx; if (y < 128 || y > 3200) o[i].dy = -o[i].dy; spr_(x >> 4, y >> 4, size[k], P2 | tile[k]); }
        work(divu(val[4], 10)); l = vints ? 262 : line(); reg(0, 4);
    }
}

// ---- a steady tone, and once a second a flash with a beep
static void sounds(void) {
    static const char *const from[8] = { "FM CHIP       ", "FM, LEFT ONLY ", "FM, RIGHT ONLY", "TONE GENERATOR", "SAMPLES, DAC  ", "ALL THREE     ", "NONE          " };
    KEEP static s8 shift; KEEP static u8 src; u8 flash = 1, new = 1; u16 t = 0, beep = 0;
    driver(tone_code, tone_code_end); page("SOUND AND SYNC", 2); wait_(2); fm(0, 0x2b, 0x80); fm(2, 0xb6, 0xc0); fm_go();
    put(1, 4, "STEADY TONE, 440 HZ:", WHITE); put(1, 5, "NO CRACKLES, NO WOBBLE, AND AN A", WHITE); put(1, 7, "LEFT RIGHT: ANOTHER CHIP", WHITE);
    put(1, 16, "FLASH AND BEEP COME AT ONE MOMENT,", WHITE); put(1, 17, "WHEN THE BALL IS IN THE MIDDLE.", WHITE); put(1, 19, "IF NOT, MOVE THE BEEP UNTIL THEY DO:", WHITE); put(1, 20, "UP DOWN", WHITE); put(1, 23, n64 ? "A: BEEP ONCE     R: FLASH ON, OFF" : "B: BEEP ONCE     C: FLASH ON, OFF", WHITE); a_menu(24);
    for (int x = 0; x < 31; x++) put(5 + x, 13, x == 15 ? "+" : x % 5 ? "-" : "+", x == 15 ? GREEN : WHITE);
    for (;;) {
        // right after the end of a picture: what is set now shows and sounds from here on
        if (t < 3) { CTRLL = 0xc0200000; DATA = flash && t < 2 ? 0xeee : 0x400; }
        if ((s16)t == (shift < 0 ? shift + 60 : shift)) beep = 5;
        if (beep) { if (beep == 5) psg(0, 112, 0); if (!--beep) TONES = 0x9f; }
        s16 u = t == 59 ? 0 : t + 1; spr_(148 + (u < 30 ? u : u - 60) * 4, 72, 15, P2 | (T_SPR + S_BALL));
        if (new) {
            put(24, 4, from[src], GREEN); fm_tone(0, 1083, 4, src == 0 || src == 5 ? 20 : src == 1 || src == 2 ? 20 : 127, src == 1 ? 0x80 : src == 2 ? 0x40 : 0xc0); fm_go(); psg(1, 254, src == 3 || src == 5 ? 6 : 15); sine_(src == 4 || src == 5);
            u16 a = shift < 0 ? -shift : shift; put(10, 20, shift < 0 ? "-" : shift ? "+" : " ", GREEN); number(11, 20, a, 2, GREEN); put(14, 20, "PICTURES,", WHITE); number(24, 20, divu(mulu(a, 1000), CTRL & 1 ? 50 : 60), 3, GREEN); put(28, 20, "MS", WHITE); new = 0;
        }
        u16 hit = press(); if (++t == 60) t = 0;
        if (hit & A_) { hush(); return; }
        if (hit & RIGHT) src = modu(src + 1, 7), new = 1; if (hit & LEFT) src = modu(src + 6, 7), new = 1;
        if (hit & UP && shift < 20) shift++, new = 1; if (hit & DOWN && shift > -20) shift--, new = 1; if (hit & B_) beep = 5; if (hit & C_) flash = !flash;
    }
}

// ---- the slowdown scenes: all of them in a row, then a table, from which each can be opened alone
static void slow_line(int i, int here) {
    const res_t *r = &slow_res[i]; int y = 5 + i; u16 c = here ? GREEN : WHITE; put(0, y, here ? ">" : " ", GREEN); number(1, y, i + 1, 2, c); put(4, y, slow_names[i], c); if (!r->avg) return;
    u16 v = verdict(SLOW + i); number(19, y, r->avg, 3, c); number(23, y, r->max, 3, c); number(28, y, r->lost, 3, r->lost ? RED : c); if (n64) number(32, y, slow_n64[i], 3, slow_n64[i] ? RED : c); put(36, y, v == PASS ? "PASS" : v == FIFTY ? "50HZ" : v == LATE ? "LATE" : v == TIME ? "TIME" : "FAIL", v == FIFTY ? WHITE : v ? RED : GREEN);
}
static void slow_all(void) {       // (frames dropped while UltraGen64 recompiles the scene count too: a player sees them)
    doing = n64 ? "SLOWDOWNS    B:MENU" : "SLOWDOWNS    A:MENU"; for (int i = 0; i < SLOWS; i++) {
#ifdef CASE     // only this one, counted from 1
        if (i != CASE - 1) continue;
#endif
        rows = 3; can = 1; tool = 0; mail.reset++; one(SLOW + i); u16 lost = n64_lost(); slow_n64[i] = lost > 255 ? 255 : lost; } can = 0; doing = 0;
}
static void slow_item(int i, int here) {      // 0: all of them
    if (i) { slow_line(i - 1, here); return; } put(0, 4, here ? ">" : " ", GREEN); put(1, 4, "ALL OF THEM", here ? GREEN : WHITE);
}
KEEP static u8 slow_in;       // a scene was started here, so A comes back to here
static void slowdowns(int redo) {
    KEEP static u8 row;
    for (;; redo = 0) {
        if (!redo) {
            slow_in = 0; page("SLOWDOWNS", 6); put(19, 4, "AVG MAX DROP", WHITE); if (n64) put(32, 4, "N64", WHITE); for (int i = 0; i <= SLOWS; i++) slow_item(i, i == row);
            put(1, 19, "WHAT SLOWED REAL GAMES DOWN ON THE N64.", WHITE); put(1, 20, "A REAL GENESIS DROPS NO FRAMES HERE.", WHITE); put(1, 23, "START: GO", WHITE); a_menu(24);
            for (;;) {
                u16 h = press(), old = row; if (h & A_) return; if (h & (START | B_ | C_)) break;
                if (h & UP) row = row ? row - 1 : SLOWS; if (h & DOWN) row = row == SLOWS ? 0 : row + 1; if (row != old) { slow_item(old, 0); slow_item(row, 1); }
            }
        }
        slow_in = 1; if (row) picker(SLOW + row - 1); slow_all();
    }
}

// ---- the menu
static const char *const items[8] = { "PLAY THE LEVEL", "SELF-CHECK", "LONG RUN", "LOAD SLIDERS", "SOUND AND SYNC", "BACK TO TITLE", "SLOWDOWNS" };
#define TOOLN 7
static void item(int i, int on) {
    u16 c = on ? GREEN : WHITE; if (i < TOOLN) { put(1, 4 + i * 2, on ? ">" : " ", c); put(2, 4 + i * 2, items[i], c); } else { int y = 4 + i - TOOLN; put(19, y, on ? ">" : " ", c); number(20, y, i - TOOLN + 1, 2, c); put(23, y, names[i - TOOLN], c); }
}
static int menu(void) {
    tune(); page("TOOLS", 5); for (int i = 0; i < TOOLN + PARTS; i++) item(i, i == cur);
    put(1, 22, "START: GO    IN A TEST: START STOPS IT,", WHITE); put(1, 23, n64 ? "A ONE PICTURE, R AGAIN, B BACK TO HERE" : "B ONE PICTURE, C AGAIN, A BACK TO HERE", WHITE); keep(0); if (run_.rounds) { put(1, 25, "THE LAST LONG RUN:", WHITE); first(26); }
    for (u16 f = 0;; f++) {
        hero_(100, 124, WAVE + modu(f >> 3, 6), 0); u16 hit = press(), old = cur; static u16 held; held = pad & 15 ? held + 1 : 0; if (held > 20 && !(held & 3)) hit |= pad & 3;
        if (hit & (START | A_ | B_ | C_)) return cur;
        if (hit & UP) cur = cur ? cur - 1 : TOOLN + PARTS - 1; if (hit & DOWN) cur = cur == TOOLN + PARTS - 1 ? 0 : cur + 1;
        if (hit & RIGHT && cur < TOOLN) cur = TOOLN + cur * 2; else if (hit & LEFT && cur >= TOOLN) cur = cur - TOOLN >> 1 < TOOLN ? cur - TOOLN >> 1 : TOOLN - 1;
        if (cur != old) { item(old, 0); item(cur, 1); }
    }
}
void tools_main(void) {
#ifdef AUTO      // straight to this one, without the menu: for tests
    KEEP static u8 begun; if (!begun) { begun = 1; again = 1; cur = AUTO; }
#endif
    rows = 2; SR(0x2700); reg(0, 4); reg(10, 255); handler(hint); out.vram = (u16)(u32)&mail; mail.magic = 0x4442; doing = 0; can = 0; tool = 5; trap_to = 0; vints = 0; SR(0x2300);
    u16 redo = again, n = redo || slow_in ? cur : (u16)menu(); again = 0;
    if (n >= TOOLN) picker(n - TOOLN);
    if (n == 5) { SR(0x2700); start(); }
    rows = 2; if (n == 0) { tool = 0; one(17); } if (n == 1) selfcheck(); if (n == 2) longrun(); if (n == 3) sliders(); if (n == 4) sounds(); if (n == 6) slowdowns(redo);
    leave_();
}

// ---- an exception, in the tour or in here: which one, where and with what. The registers are saved already (tools.s)
void crashed(u32 no, u16 *sp) {
    static const char *const what[12] = { "", "", "BUS ERROR", "ADDRESS ERROR", "ILLEGAL INSTRUCTION", "DIVISION BY ZERO", "CHK", "TRAPV", "PRIVILEGE VIOLATION", "TRACE", "LINE A", "LINE F" };
    static const char *const where[6] = { "", "LOAD SLIDERS", "SOUND AND SYNC", "SELF-CHECK", "LONG RUN", "MENU" };
    u16 f = out.frame, was = tool, inside = out.vram != 0, p = inside ? pick : out.part; u32 regs[16]; for (int i = 0; i < 16; i++) regs[i] = crash_regs[i]; regs[15] = (u32)sp; u16 st[8]; for (int i = 0; i < 8; i++) st[i] = (u32)(sp + i) >= 0xff0000 ? sp[i] : 0; int long_ = no == 2 || no == 3;
    RESET = 0; hush(); CTRL = 0x8f02; reg(0, 4); reg(1, 0x14); reg(2, PA >> 10); reg(3, WIN >> 10); reg(4, PB >> 13); reg(5, SAT >> 9); reg(11, 0); reg(12, 0x81); reg(13, HS >> 10); reg(16, 1); reg(17, 0); reg(18, 0); reg(7, 0);
    fill(PA, 0x1000, 0); fill(PB, 0x1000, 0); fill(HS, 0x400, 0); fill(SAT, 0x280, 0); busy(); CTRL = 0x8f02; CTRLL = 0x40000010; for (int i = 0; i < 20; i++) DATAL = 0; load(font, T_FONT, 96);
    CTRLL = 0xc0000000; for (int i = 0; i < 64; i++) DATA = (i & 15) == 0 ? 0x006 : (i & 15) == 1 ? 0 : 0xeee;
    put(2, 3, "THE 68000 STOPPED", P0); put(2, 5, no < 12 ? what[no] : no >= 32 ? "TRAP" : "INTERRUPT", P0); put(30, 5, "NO", P0); number(33, 5, no, 2, P0);
    if (p < PARTS) { put(2, 7, "TEST", P0); number(7, 7, p + 1, 2, P0); put(10, 7, names[p], P0); } put(27, 7, "PICTURE", P0); number(35, 7, f, 3, P0); if (inside && was < 6) put(2, 8, where[was], P0);
    u16 *q = long_ ? sp + 4 : sp; put(2, 10, "PC", P0); put(5, 10, hex((u32)q[1] << 16 | q[2], 8), P0); put(15, 10, "SR", P0); put(18, 10, hex(q[0], 4), P0); if (long_) { put(24, 10, "AT", P0); put(27, 10, hex((u32)sp[1] << 16 | sp[2], 8), P0); }
    for (int i = 0; i < 8; i++) { put(2, 12 + i, "D", P0); number(3, 12 + i, i, 1, P0); put(5, 12 + i, hex(regs[i], 8), P0); put(17, 12 + i, "A", P0); number(18, 12 + i, i, 1, P0); put(20, 12 + i, hex(regs[8 + i], 8), P0); put(32, 12 + i, hex(st[i], 4), P0); }
    put(2, 22, "ROM", P0); put(6, 22, hex(*(volatile u16 *)0x18e, 4), P0); put(12, 22, "A PHOTO OF THIS HELPS", P0);
    if (inside && was == 4) { error(p < PARTS ? p + 1 : 0, HALTED, no); keep(1); put(2, 24, "THE LONG RUN'S FIRST ERROR IS KEPT", P0); }
    reg(1, 0x54);
}

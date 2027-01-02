// Mega Drive / Genesis emulator for the N64. The game lies 2 MB behind the emulator, where the
// menus of flash carts put it.
#include <rdk.h>
#include <malloc.h>
#include <string.h>
#include "jit.h"
#include "z80.h"
#include "md.h"
#include "rcp.h"
#include "replay.h"
#ifdef PROF
#include "z80.h"
#endif
#ifndef FRAME_HOOK
#define FRAME_HOOK
#endif
#define ROM_AT 0x10200000
#define PAGED_FROM 0x200000      // cartridges above this stay where they are, and this much of them is in memory
#define PAGED (1280 * 1024)
static frame_t fr PLACE(first); static u8 *pix[2]; static u16 *fbs[3]; static int cur;

// ---- sound: finished frames wait in a ring; the AI holds two more ----
#define ABUFS 6
#define FULL 2           // so many of them are enough
static s16 *abuf[ABUFS]; static int alen[ABUFS]; static volatile int ahead, atail; static volatile u32 underruns, overruns;     // (either is a fault that can be heard)
#define AI(r) (((volatile u32 *)0xA4500000)[r])
static void ai_feed(void) {
    static u8 began;
    while (!(AI(3) & 0x80000000) && atail != ahead) {
        if (!(AI(3) & 0x40000000)) { if (began) underruns++; began = 1; }      // it has run dry (its interrupt comes when a piece begins, so that can't tell)
        int k = atail; AI(0) = PhysicalAddr(abuf[k]); MEMORY_BARRIER(); AI(1) = alen[k] * 4 & ~7; MEMORY_BARRIER(); AI(2) = 1; atail = (k + 1) % ABUFS;
    }
}
void ai_irq(void) { ai_feed(); }       // (irq.S)
static int atop; static void sound_done(void) { ahead = (ahead + 1) % ABUFS; if (ahead == atail) atail = (atail + 1) % ABUFS, overruns++; ai_feed(); }
static int aqueued(void) { return (ahead - atail + ABUFS) % ABUFS; }

// ---- time: the N64's picture and its sound are counted by one clock, so one fixed sound rate fits a picture's length ----
// The rate stays as it is while a game runs: a converter that is told a new one clicks (gopher64's does). What the pictures
// are longer or shorter than the Genesis' goes into the number of samples instead, by master clocks (see snd_stretch()).
static int stretch;
static void sound_time(int laced) {
    static const u32 clocks[] = { [TV_PAL] = 49656530, [TV_NTSC] = 48681812, [TV_MPAL] = 48628322 }; int tv = get_tv_type();
    u32 line = md.pal_tv ? tv == TV_PAL ? 3178 : clocks[tv] / 15554 : tv == TV_PAL ? 3156 : tv == TV_MPAL ? 3091 : 3094, mclk = LINES * MCLK_LINE;
    u64 v = (u64)line * (md.pal_tv ? 626 - laced : 526 - laced) / 2 * 1008; u32 per = v / mclk;     // rounded down, so that stretch isn't negative
    stretch = v / per - mclk; AI(4) = per - 1; AI(5) = per / 66 - 1;
}
// European games have 50 pictures a second and the others 60, on every console.
static void picture_time(void) {
    static vi_timing_preset_t p; int tv = get_tv_type();
    if (md.pal_tv && tv != TV_PAL) {
        p = tv == TV_NTSC ? VI_TIMING_NTSC : VI_TIMING_MPAL; u32 line = (tv == TV_NTSC ? 48681812 : 48628322) / 15554;
        p.vi_h_total = line - 1; p.vi_h_total_leap = (line - 1) << 16 | (line - 1); p.vi_v_total = VI_V_TOTAL_SET(626); p.vi_v_burst = VI_V_BURST_SET(14, 616); p.display.y0 += 48; vi_set_timing_preset(&p);
    } else if (!md.pal_tv && tv == TV_PAL) vi_set_timing_preset(&VI_TIMING_PAL60);
    sound_time(0);
}

// ---- picture ----
// Each frame has its place in time, slot, and is shown LAG pictures later, so that one that takes long isn't seen.
#define LAG 2
static volatile int shown = -1, rdp_fb = -1; static volatile u32 vis; static volatile u8 fbh40[3]; static volatile u32 due[3]; static u32 slot;
static volatile int ready[3], nready; static volatile u32 repeats;
// Interlaced pictures: the TV shows field 0 half a line lower than field 1, so that is for the lower lines. The RDK expects
// one picture for both fields and moves it by half a line in field 0, which has to be taken back here: each has its own.
static volatile u8 fbfield[3], beat = 2;    // beat: is field 0 at even times or at odd ones, 2 unknown
u32 vi_wait = ~0u; extern u32 vi_own, pad_own; void int_library(void);      // see pads_start()
static void show(int b) {
    static u8 on; int f = fbfield[b], low = 0;
    if (vi_own) { u32 w = fbh40[b] ? 512 : 410, v = *VI_X_SCALE; *VI_ORIGIN = PhysicalAddr(fbs[b]); if ((v & 0xfff) != w) *VI_X_SCALE = (v & ~0xfff) | w; shown = b; return; }
    if (f && vi_wait != ~0u) vi_wait = 4;
    if (on != !!f) { on = !!f; vi_set_interlaced(on); sound_time(on); beat = 2; }
    else if (on) { int k = *VI_V_CURRENT & 1; beat = (vis ^ k) & 1; low = !k; }
    vi_set_origin((u8 *)fbs[b] - (low ? 640 : 0), 320, 16); vi_write_masked(VI_Y_SCALE, 0x3ff0000, low ? 0x2000000 : 0); vi_write_masked(VI_X_SCALE, 0xfff, fbh40[b] ? 512 : 410); shown = b;   // (no floats: this is an interrupt)
}
// Once all is set up, the picture's interrupt comes straight here (irq.S), and the controllers are read here too, without the RDK's
// many functions for both. They stay in use for interlaced pictures and GameCube controllers. Reading the controllers: what to ask goes into
// the PIF's memory once, after that every look at the memory makes it ask them again.
static u32 pad_ask[16] PLACE(first.pads) __attribute__((aligned(16))), pad_got[16] PLACE(first.pads) __attribute__((aligned(16))); static u8 pads_plain;
#define MI(r) (((volatile u32 *)0xA4300000)[r])
#define SI(r) (((volatile u32 *)0xA4800000)[r])
static void pads_start(void) {
    if (SI(6) & 3) return;
    if (!pad_own) { pad_own = 1; MI(3) = 4; SI(0) = PhysicalAddr(pad_ask); MEMORY_BARRIER(); SI(4) = 0x1fc007c0; return; }
    pad_own = 2; SI(0) = PhysicalAddr(pad_got); MEMORY_BARRIER(); SI(1) = 0x1fc007c0;
}
static void pads_init(void) {
    volatile u32 *a = UncachedAddr(pad_ask); for (int i = 0; i < 4; i++) a[i * 2] = 0xff010401, a[i * 2 + 1] = ~0u; a[8] = 0xfe000000; a[15] = 1;
    data_cache_hit_writeback_invalidate(pad_got, 64); pads_plain = 1; for (int i = 0; i < 4; i++) { int s = joypad_get_style(i); if (s != JOYPAD_STYLE_NONE && s != JOYPAD_STYLE_N64) pads_plain = 0; }
}
void vblank(void *arg) {
#ifdef PROF
    { if (vis - slot > 200 && vis - slot < 206) debugf("STUCK at %08lx ra %08lx: 68000 %06lx left %ld, z80 %04x left %ld\n", C0_EPC(), ((u32 *)__builtin_frame_address(0))[0], cpu68k.pc, cpu68k.cycles, z80.pc.w, z80.cycles); }
#endif
    vis++; ai_feed();
    if (rdp_fb >= 0 && !(rcp_running() & 4)) { ready[nready++] = rdp_fb; rdp_fb = -1; }
    if (nready && (s32)(vis - due[ready[0]] - LAG) >= 0) {
        int b = ready[0]; if (vi_own && fbfield[b]) { int_library(); return; }     // (the next time by the RDK)
        ready[0] = ready[1]; ready[1] = ready[2]; nready--;
        show(b);
    } else if (shown >= 0) { repeats++; if (fbfield[shown]) show(shown); }
    if (vi_own) pads_start(); else if (pads_plain && vi_wait != ~0u && !--vi_wait) vi_own = 1, vi_wait = 4;      // (what the RDK has begun is over by the next time)
}

// When pictures are full, or not empty for a second: where the processor is, 100 times a picture for 12 pictures, and what it's busy
// with moves together (jit_pack; if they aren't full, only code that is in each other's way). Again soon when it gets late, and else less and less often.
static void look_where(u32 used, int late) {
    static int looks, ready, full, busy, was_full, rest = 60, wait = 60, soon = 20;
    if (rest) rest--; if (late > 0 && rest > soon) rest = soon, wait = 60;
    if (looks) { if (--looks) return; jit_look_around(0); ready = 30; }
    // (moving takes up to a quarter of a frame: as soon as one has that much left, but not never)
    if (ready) { if (used > TICKS_PER_SECOND / 60 / 4 * 3 && --ready) return; ready = 0; int k = jit_pack(was_full); wait = k > 0 ? 120 : !k && wait < 1800 ? wait * 2 : wait; rest = k < 0 ? 0 : wait; soon = k > 0 ? 60 : 20; return; }
    if (used > TICKS_PER_SECOND / 60 / 4 * 3) jit_wait_soon();
    full = used > TICKS_PER_SECOND / 60 ? full + 3 : used > TICKS_PER_SECOND / 60 / 4 * 3 ? full + 1 : full ? full - 1 : 0; busy = used > TICKS_PER_SECOND / 60 / 10 * 3 ? busy + 1 : 0; if ((full < 8 && busy < 60) || rest) return;
    was_full = full >= 8; busy = full = 0;
    looks = 12; jit_look_around(166);
}
void md_window(int w, const u8 *at) { jit_window(w, at); }
int md_hide(u32 from, u32 to, int on) { return jit_hide(from, to, on); }
void md_run68k(s32 cycles) { jit_run(cycles); }
// How long the next frame's sound gets: up to 0.8% more or less until two pieces are in store (nobody hears that). When frames take too long
// and the store runs out, 4% and then 15% more: the music slows down with the game, at the same pitch, instead of breaking off at each frame.
// (European games: 2%, their frames are nearly as long as there is room for.)
static void sound_length(void) {
    int q = aqueued(), behind = (int)(vis - slot) > 0, l = LINES * MCLK_LINE;
    snd_stretch(stretch + (q > 2 ? -4032 : q > 1 ? 0 : !behind ? 6668 : q ? l / 25 : l * 3 / 20));
}
static u32 skipped, slips; static int hurry;     // hurry: behind, with little sound in store
extern u32 snd_count; u32 draw_t; static u32 t_frame, t_cpu, t_wait;
// the console's picture is over: hand it to the RSP and take the last frame's sound
void md_vblank(void) {
    jit_wait_sample();
    u32 t = TICKS_READ(); rcp_wait_draw(); t_wait += TICKS_READ() - t;
#ifdef PIXHASH          // of the colour numbers of the last picture, to find in the PC build's list (tests/host.c with PIXHASH set)
    { static u32 no, last_no; static int h, w; if (last_no && no % 20 < 2) { u8 *p = pix[cur]; data_cache_hit_invalidate(p, 320 * 240); u32 v = 2166136261u; for (int y = 0; y < h; y++) for (u32 *q = (u32 *)(p + y * 320), *e = q + w / 4; q < e; q++) { u32 x = *q; for (int k = 0; k < 32; k += 8) if ((x >> k & 63) == 16) x &= ~(63u << k); v = (v ^ x) * 16777619u; } debugf("PH %ld %08lx\n", last_no - 1, v); }
      last_no = 0; no++; if (!hurry) last_no = no, h = fr.height, w = fr.h40 ? 320 : 256; }
#endif
    // a buffer that is neither shown nor about to be
    int b; for (t = TICKS_READ();;) {
        ARM(); disable_interrupts(); int busy = 0; if (shown >= 0) busy |= 1 << shown; if (rdp_fb >= 0) busy |= 8 | 1 << rdp_fb; for (int i = 0; i < nready; i++) busy |= 1 << ready[i]; enable_interrupts();
        if (hurry && (busy & 7) == 7) { skipped++; return; }      // all three wait for the TV
        if (!(busy & 8) && !(rcp_running() & 5) && busy != 7) { b = busy & 1 ? busy & 2 ? 2 : 1 : 0; break; }
        if (busy & 8 && !(rcp_running() & 4) && nready < 2) { disable_interrupts(); if (rdp_fb >= 0) { ready[nready++] = rdp_fb; rdp_fb = -1; } enable_interrupts(); continue; }
        SLEEP();
    }
    t_wait += TICKS_READ() - t; due[b] = slot;
    cur ^= 1; fbh40[b] = fr.h40; fbfield[b] = fr.field; rcp_picture(&fr, pix[cur], fbs[b], 320); { extern u32 draw_t; u32 t1 = TICKS_READ(); draw_frame(&fr, pix[cur]); draw_t += TICKS_READ() - t1; } rdp_fb = b;
}
#ifdef PROF
// plays by itself (but for the test game, which goes on without): through the menus with start and the buttons, then to the right, jumping and shooting
static __attribute__((noinline)) u32 plays_itself(int p) {       // (out of the way, so that the rest lies where it does in the release; ~0: a recording plays)
    if (replay_on) return ~0;
    static u32 n; if (p || !memcmp(jit_rom + 0x120, "GENBENCH", 8)) return 0; n++; u32 k = n & 127; if (n < 1500) return k < 6 ? 0x80 : k > 63 && k < 70 ? n & 128 ? 0x40 : 0x10 : 0;
    return (n % 1000 < 800 ? 8 : 4) | (n % 50 < 12 ? 0x20 : 0) | (n % 24 < 6 ? 0x40 : 0) | (n % 170 < 8 ? 0x10 : 0) | (n % 600 < 5 ? 0x80 : 0);
}
#endif
static u32 pads(int p) {
#ifdef PROF
    u32 own = plays_itself(p); if (~own) return own;
#endif
    if (pad_own == 2 && !replay_on) {
        u32 v = ((volatile u32 *)UncachedAddr(pad_got))[p * 2], r = 0; if (v & 0xc000) return 0;        // nobody there
        v = ((volatile u32 *)UncachedAddr(pad_got))[p * 2 + 1]; int x = (s8)(v >> 8), y = (s8)v;
        r = (v >> 27 & 1) | (v >> 25 & 2) | (v >> 23 & 4) | (v >> 21 & 8); if (y > 40) r |= 1; if (y < -40) r |= 2; if (x < -40) r |= 4; if (x > 40) r |= 8;
        return r | (v >> 24 & 0x40) | (v >> 27 & 0x10) | (v >> 13 & 0x20) | (v >> 15 & 0x20) | (v >> 21 & 0x80) | (v >> 7 & 0x400) | (v >> 10 & 0x200) | (v >> 8 & 0x100) | (v >> 10 & 0x800);
    }
    joypad_buttons_t b = joypad_get_buttons_held(p); joypad_inputs_t in = joypad_get_inputs(p); u32 r = 0;
    if (b.d_up || in.stick_y > 40) r |= 1; if (b.d_down || in.stick_y < -40) r |= 2; if (b.d_left || in.stick_x < -40) r |= 4; if (b.d_right || in.stick_x > 40) r |= 8;
    if (b.b) r |= 0x40; if (b.a) r |= 0x10; if (b.c_down || b.r) r |= 0x20; if (b.start) r |= 0x80;     // A, B, C
    if (b.c_left) r |= 0x400; if (b.c_up) r |= 0x200; if (b.c_right) r |= 0x100; if (b.l) r |= 0x800;   // X, Y, Z, mode
    return r;
}
// ---- battery memory: the first 32 KB of what the game uses, in the N64 cartridge's own ----
// Most games have it on one half of the bus only (0x1b2 in the header: F8 odd, F0 even addresses); then without gaps.
static u8 save[32768] __attribute__((aligned(16)));
static int save_step(void) { return md.save_bytes || !(md.rom[0x1b0] == 'R' && md.rom[0x1b1] == 'A') || md.rom[0x1b2] == 0xe0 || md.rom[0x1b2] == 0xa0 ? 1 : 2; }
static u32 save_at(u32 i) { return save_step() == 1 ? i : i * 2 + (md.rom[0x1b2] >> 3 & 1); }
static void save_load(void) {
    static const u8 t[4] = { 5, 12, 13, 2 }; for (int i = 0; i < 4; i++) io_write(0x04600024 + i * 4, t[i]);
    data_cache_hit_writeback_invalidate(save, sizeof save); dma_read_raw_async(save, 0x08000000, sizeof save); dma_wait();
    for (u32 i = 0; i < sizeof save && save_at(i) < 0x10000; i++) md.sram[save_at(i)] = save[i];
}
static void save_store(void) {
    for (u32 i = 0; i < sizeof save && save_at(i) < 0x10000; i++) save[i] = md.sram[save_at(i)];
    data_cache_hit_writeback(save, sizeof save); dma_wait(); dma_write_raw_async(save, 0x08000000, sizeof save);
}
// a dump of a Super Magic Drive: 512 bytes, then blocks of 16 KB, first the odd bytes, then the even ones
static int scrambled(void) { return io_read(ROM_AT + 8) >> 16 == 0xaabb && io_read(ROM_AT + 0x100) != 0x53454741; }
static void unscramble(u8 *rom, u32 size) {
    if (rom[8] != 0xaa || rom[9] != 0xbb || !memcmp(rom + 0x100, "SEGA", 4)) return;
    u8 *b = malloc(16384); for (u32 o = 0; o + 512 + 16384 <= size; o += 16384) { memcpy(b, rom + 512 + o, 16384); for (int i = 0; i < 8192; i++) rom[o + i * 2 + 1] = b[i], rom[o + i * 2] = b[i + 8192]; }
    data_cache_hit_writeback_invalidate(rom, size); free(b);
}
// All that is there, as many a header tells less: whatever lies behind the header's end and isn't the same all over
// (an empty flash, or a bus with nobody on it, which shows the address).
static u32 rom_length(void) {
    u32 e = io_read(ROM_AT + 0x1a4), size = e < 0x800000 ? (e + 0x80000) & ~0x7ffff : 0x80000, most = size > 0x400000 ? 0x500000 : 0x400000; u32 *b = memalign(16, 2048);
    if (size > most) size = most;
    for (u32 at = most; at > size; ) {
        at -= 0x4000; data_cache_hit_writeback_invalidate(b, 2048); dma_read(b, ROM_AT + at, 2048);
        int same = 1, bus = 1; for (int i = 0; i < 512 && (same | bus); i++) { if (b[i] != b[0]) same = 0; if (b[i] != ((at + i * 4) & 0xffff) * 0x10001) bus = 0; }
        if (!same && !bus) size = (at + 0x80000) & ~0x7ffff;
    }
    free(b); return size;
}
void *sbrk_top(int bytes);
static u8 *hole, *hole_end;     // left over behind the game
static u8 *place(void) { u8 *a = (u8 *)(((u32)hole + 0xffff) & ~0xffff); if (a + 0x10000 > hole_end) return memalign(0x10000, 0x10000); hole = a + 0x10000; return a; }
#ifdef REPORT           // src/report.c
#include "version.h"
static struct { u32 n, cpu, max, draw, dmax, fm, rdp, rmax, lost; } rep[17]; static u32 mem[9], core[6], dac[4], per_frame, gaps0, out0;
#define DPC(r) (((volatile u32 *)0xA4100000)[r])
// fills a picture four times; `also`: something for the processor to do meanwhile
static u32 rdp_fills(u16 *fb, u32 (*also)(const void *), const void *p, u32 *took) {
    static u64 list[12] __attribute__((aligned(16))); u64 *q = UncachedAddr(list), *e = q;
    *e++ = 0x3full << 56 | 2ull << 51 | 319ull << 32 | PhysicalAddr(fb); *e++ = 0x2dull << 56 | 1280ull << 12 | 960; *e++ = 0x2full << 56 | 3ull << 52; *e++ = 0x37ull << 56 | 0x08430843;
    for (int k = 0; k < 4; k++) *e++ = 0x36ull << 56 | (u64)(319 << 2) << 44 | (u64)(239 << 2) << 32, *e++ = 0x27ull << 56;
    e[-1] = 0x29ull << 56; MEMORY_BARRIER(); rcp_ticks[2] = ~0; u32 t = TICKS_READ(); DPC(3) = 0x15; DPC(0) = PhysicalAddr(list); DPC(1) = PhysicalAddr(list) + (u32)(e - q) * 8;
    if (also) *took = also(p); while (*(volatile u32 *)&rcp_ticks[2] == ~0u && TICKS_READ() - t < 4687500) ; return TICKS_READ() - t;
}
static u32 read_words(const void *p) { volatile u32 *a = UncachedAddr(p); u32 t = TICKS_READ(); for (int k = 0; k < 4096; k++) (void)a[k * 9]; return TICKS_READ() - t; }
static u32 read_lines(const void *p) { volatile const u8 *a = p; u32 t = TICKS_READ(); for (int k = 0; k < 8192; k++) (void)a[k * 16]; return TICKS_READ() - t; }
// What the processor needs for itself, since emulators disagree about it: 4,096 loads and as many stores that find their line in
// the cache, first with an instruction that does nothing between any two, whose time is taken off, then without; 1,024 lines of code that don't, and 1,024 changed lines of data that make room for others.
#define TIMES4(x) x x x x
#define TIMES8(x) TIMES4(x) TIMES4(x)
#define HITS(two) ({ static u32 a[8] __attribute__((aligned(16))); a[0] = 0; u32 t = 0, v = 0, w = 0; for (int again = 0; again < 2; again++) { t = TICKS_READ(); for (int k = 0; k < 64; k++) asm volatile(TIMES8(TIMES4(two)) : "+r"(v), "+r"(w), "+m"(a[0])); t = TICKS_READ() - t; } t; })
static u32 code_lines(u32 *p) {          // 32 KB of instructions that do nothing
    memset(p, 0, 32768); p[8192] = 0x03e00008; p[8193] = 0; data_cache_hit_writeback(p, 32776); inst_cache_hit_invalidate(p, 32776);
    u32 t = TICKS_READ(); ((void (*)(void))p)(); return TICKS_READ() - t;
}
static u32 changed_lines(u32 *p) { for (int k = 0; k < 512; k++) p[k * 4] = k; u32 t = TICKS_READ(); for (int k = 512; k < 1536; k++) ((volatile u32 *)p)[k * 4] = k; return TICKS_READ() - t; }
static u32 sp_copies(void *p) {
    volatile u32 *sp = (u32 *)0xA4040000; u32 t = TICKS_READ();
    for (int k = 0; k < 32; k++) { while (sp[5]) ; sp[0] = 0; sp[1] = PhysicalAddr(p) + k * 4096; sp[2] = 4095; } while (sp[6]) ; return TICKS_READ() - t;
}
// Three silent pieces of 2,048 samples behind each other: how long the second takes, with a divider of `per`. Whether the sound
// chip plays an odd one as it is, no emulator says.
static u32 dac_time(const void *silence, u32 per) {
    AI(4) = per - 1; AI(5) = per / 66 - 1; AI(2) = 1; u32 at[2], t0 = TICKS_READ();
#define WHILE_AI(bit) while (AI(3) & (bit) && TICKS_READ() - t0 < TICKS_PER_SECOND / 2) ;
    for (int k = 0; k < 2; k++) { AI(0) = PhysicalAddr(silence); MEMORY_BARRIER(); AI(1) = 8192; MEMORY_BARRIER(); }
    WHILE_AI(0x80000000) at[0] = TICKS_READ(); AI(0) = PhysicalAddr(silence); MEMORY_BARRIER(); AI(1) = 8192; MEMORY_BARRIER();
    WHILE_AI(0x80000000) at[1] = TICKS_READ(); WHILE_AI(0x40000000) return at[1] - at[0];
}
static void measure(void) {
    u32 v = vis; while (vis == v) ; u32 t = TICKS_READ(); v = vis + 30; while (vis != v) ; per_frame = (TICKS_READ() - t) / 30;
    void *a = fbs[1]; data_cache_hit_writeback_invalidate(a, 320 * 240 * 2); disable_interrupts();
    mem[0] = read_words(a); mem[1] = read_lines(a); mem[2] = sp_copies(a);
    core[0] = HITS("lw %0, %2\nnop\nlw %1, %2\nnop\n") - 2048; core[1] = HITS("lw %0, %2\nlw %1, %2\n"); core[4] = HITS("sw %0, %2\nnop\nsw %1, %2\nnop\n") - 2048; core[5] = HITS("sw %0, %2\nsw %1, %2\n"); core[2] = code_lines(a); core[3] = changed_lines(a); enable_interrupts();
    mem[3] = rdp_fills(fbs[2], 0, 0, 0); data_cache_hit_writeback_invalidate(a, 320 * 240 * 2);
    mem[4] = rdp_fills(fbs[2], read_lines, a, &mem[5]); mem[6] = rdp_fills(fbs[2], read_words, a, &mem[7]); memset(fbs[2], 0, 320 * 240 * 2); data_cache_hit_writeback_invalidate(fbs[2], 320 * 240 * 2);
    disable_interrupts(); for (int i = 0; i < 4; i++) dac[i] = dac_time(fbs[2], 914 + i); enable_interrupts(); sound_time(0);
}
static void report(void) {
    rcp_wait_rdp(); set_AI_interrupt(0); vi_uninstall_vblank_handler(vblank, 0); u16 *f = fbs[0]; surface_t s = surface_make_linear(f, FMT_RGBA16, 320, 240); static char b[80]; int y = 12;
    for (int i = 0; i < 320 * 240; i++) f[i] = 1;
#define LINE(c, ...) do { sprintf(b, __VA_ARGS__); graphics_set_color(c, 0); graphics_draw_text(&s, 14, y, b); y += 8; debugf("%s\n", b); } while (0)
    u32 white = graphics_make_color(255, 255, 255, 255), gold = graphics_make_color(255, 210, 80, 255), red = graphics_make_color(255, 110, 90, 255);
    LINE(gold, "ULTRAGEN64 REPORT 2   %% OF A FRAME"); LINE(gold, "PT CPU MAX DRAW MAX FM RDP MAX DROP"); u32 lost = 0;
#define PC(v) (int)(((u64)(v) * 100 + per_frame / 2) / per_frame)
    for (int k = 0; k < 17; k++) {
        typeof(rep[0]) *r = &rep[k]; if (!r->n) { LINE(red, "%2d -", k + 1); continue; } lost += r->lost;
        LINE(r->lost ? red : white, "%2d %3d %3d %4d %3d %2d %3d %3d %4ld", k + 1, PC(r->cpu / r->n), PC(r->max), PC(r->draw / r->n), PC(r->dmax), PC(r->fm / r->n), PC(r->rdp / r->n), PC(r->rmax), r->lost);
    }
    y += 3; LINE(gold, "DROPPED %ld  SKIPPED %ld  AUDIO %ld", lost, skipped - out0, underruns + overruns - gaps0); LINE(gold, "%d MB  FRAME %ld  %.16s", get_memory_size() >> 20, per_frame, VERSION);
#define CYCLES(v, n) (int)((v) * 20 / (n)) / 10, (int)((v) * 20 / (n)) % 10
    LINE(white, "LD %d.%d %d.%d ST %d.%d %d.%d CODE %d.%d %d.%d", CYCLES(core[0], 4096), CYCLES(core[1], 4096), CYCLES(core[4], 4096), CYCLES(core[5], 4096), CYCLES(core[2], 1024), CYCLES(core[3], 1024));
    u32 dv[4]; for (int i = 0; i < 4; i++) dv[i] = (u64)dac[i] * (get_tv_type() == TV_PAL ? 49656530 : get_tv_type() == TV_MPAL ? 48628322 : 48681812) * 10 / TICKS_PER_SECOND / 2048;
    LINE(white, "AUDIO %ld.%ld %ld.%ld %ld.%ld %ld.%ld", dv[0] / 10, dv[0] % 10, dv[1] / 10, dv[1] % 10, dv[2] / 10, dv[2] % 10, dv[3] / 10, dv[3] % 10);
#define NS(v, n) (int)((u64)(v) * 64 / 3 * 10 / (n))      // tenths of a nanosecond
#define T(v, n) NS(v, n) / 10, NS(v, n) % 10
    LINE(white, "WORD %d.%d LINE %d.%d RSP 4K %d.%d NS", T(mem[0], 4096), T(mem[1], 8192), T(mem[2], 32));
    LINE(white, "RDP FILL %d.%d US", T(mem[3], 4000)); LINE(white, " WITH LINES %d.%d US  LINE %d.%d NS", T(mem[4], 4000), T(mem[5], 8192)); LINE(white, " WITH WORDS %d.%d US  WORD %d.%d NS", T(mem[6], 4000), T(mem[7], 4096));
    data_cache_hit_writeback(f, 320 * 240 * 2); vi_set_origin(f, 320, 16); vi_set_xscale(320); debugf("report: lost %ld\nDONE\n", lost); for (;;) ;
}
#endif
// The C stack shares the data cache with the variables, and where it lies must not hang on the size of some function's frame: its busy part
// takes the places from STACK_AT down, where nothing else is busy. (Measured over 42 games. Moving the variables may ask for another place.)
#define STACK_AT 0xfc0
static __attribute__((noinline)) int game_main(void);
int main(void) {
    u32 sp; asm volatile("move %0, $sp" : "=r"(sp)); volatile char *pad = __builtin_alloca((sp - STACK_AT) & 0x1fff); pad[0] = 0; return game_main();
}
static int game_main(void) {
#ifdef PROF
    asm volatile(".set push; .set noreorder; b 1f; nop; .space 48; 1: .set pop");     // (as long as in the release, so that all behind it lies where it does there)
#endif
    debug_init_isviewer(); joypad_init(); timer_close();     // (its timer for the pads would put off the next look of jit_look_around() by a minute)
    // The game lies at the end of the memory, at a place for large pages; the console's own memories fit behind it. What
    // everything else leaves over is for translated code.
    // A big one isn't copied whole, see pages.c.
    u32 size = rom_length(), pool = size > PAGED_FROM && !scrambled() ? PAGED : size, top = (u32)sbrk_top(0); u8 *rom = (u8 *)((top - pool) & ~0x3ffff); sbrk_top(top - (u32)rom); hole = rom + pool; hole_end = (u8 *)top;
    u8 *ram = place(), *vr = place(), *sr = place();
    assertf(ram && vr && sr, "no memory for the game");
    if (pool < size) rom = (u8 *)jit_pages(rom, pool, ROM_AT); else { data_cache_hit_writeback_invalidate(rom, size); dma_read(rom, ROM_AT, size); unscramble(rom, size); mdcart_small(rom, size); }
    memset(sr, 0xff, 0x10000);
    for (int i = 0; i < 2; i++) { pix[i] = memalign(16, 320 * 240 + 64); memset(pix[i], 0, 320 * 240); data_cache_hit_writeback_invalidate(pix[i], 320 * 240 + 64); }
    for (int i = 0; i < 3; i++) { fbs[i] = memalign(64, 320 * 240 * 2); memset(fbs[i], 0, 320 * 240 * 2); data_cache_hit_writeback_invalidate(fbs[i], 320 * 240 * 2); }
    // The AI has a fault: behind a piece that ends at a multiple of 8 KB it reads the next one 8 KB too far on. 1 KB further up none can end there.
    for (int i = 0; i < ABUFS; i++) { u32 a = (u32)memalign(16, (SND_MAX + 64) * 4 + 1024); if ((a + SND_MAX * 4 & 0x1fff) <= 208 * 4) a += 1024; abuf[i] = (s16 *)a; memset(abuf[i], 0, SND_MAX * 4); data_cache_hit_writeback_invalidate(abuf[i], SND_MAX * 4); }
    draw_init(928 * 1024); z80_flush(); if (pool == size) own_memory(rom); jit_init(0);      // (one in pieces can't be read yet)
    jit_map(rom, size, ram);
    frame = &fr; joypad_poll(); for (int i = 0; i < 4; i++) if (joypad_is_connected(i)) md.npads = i + 1; md.three = joypad_get_buttons_held(0).l; md_init(rom, size, ram, vr, sr); if (md.sram) save_load(); md_reset(); rcp_init(); rcp_fm_done = sound_done;
    // (plain replication of pixels has a hardware fault at this width)
    vi_init(); picture_time(); vi_set_origin(fbs[0], 320, 16); vi_set_xscale(320); vi_set_yscale(240); vi_set_aa_mode(VI_AA_MODE_RESAMPLE); vi_set_dedither(false); vi_install_vblank_handler(vblank, 0); vi_blank(false);
    register_AI_handler(ai_irq); set_AI_interrupt(1); pads_init(); vi_wait = 4;
#ifdef REPORT
    measure();
#endif
    jit_first(size, TICKS_PER_SECOND / 2);
    for (int i = 0; i < 4; i++) alen[i] = LINES * MCLK_LINE / 1008 & ~1;
    atop = 4; disable_interrupts(); for (int i = 0; i < 4; i++) sound_done(); enable_interrupts();      // four silent pieces, two for the AI and two in store, so that the first pictures may take longer
    slot = vis; u32 n = 0, log0 = 0, tmax = 0; (void)log0;
    for (;;) {
        u32 t0 = TICKS_READ();
        // saved half a second after the last change
        static int quiet; if (md.sram_dirty) { md.sram_dirty = 0; quiet = 30; } else if (quiet && !--quiet) save_store();
        if (pad_own != 2 || replay_on) joypad_poll(); FRAME_HOOK for (int i = 0; i < 4; i++) md.pad[i] = pads(i);
        t_wait = 0; jit_warm = WARM; jit_made = z_made = 0; md_frame(); int k = snd_frame_end();
        u32 t1 = TICKS_READ(), used = t1 - t0 - t_wait;
        alen[atop] = k; rcp_fm_queue(abuf[atop], k); atop = (atop + 1) % ABUFS; snd_frame_next(k); sound_length();
        t_cpu += used; if (used > tmax) tmax = used; n++; t_frame += TICKS_READ() - t0; if (used < TICKS_PER_SECOND / 60 / 4 * 3) z80_tidy();
        // One frame a picture. When behind, go on without waiting. Further behind than the lag allows, time stands still for a picture if
        // enough sound is in store. If not, the next frames come as fast as they can and fill the store again; a picture is then left out
        // when the TV hasn't shown the ones before. So none is left out that doesn't win a whole picture's time.
        int aq = aqueued();
        int late = (int)(vis - slot); hurry = 0; look_where(used, late); if (late < 1) while (vis == slot) if (!z80_ahead() && !jit_ahead()) SLEEP_WHILE(vis == slot);  // (and leave the memory to the others)
        // an interlaced picture has to come at the time of its field
        if (fr.field && beat < 2 && ((slot + LAG) ^ beat ^ fr.field) & 1) slot++;
        slot++; if (late > 1) { if (late > 8 || aq >= FULL) slot++, slips++; else hurry = 1; if (late > 8) slot = vis; }
#ifdef SPIKE
        { extern u32 jit_t, z_t, draw_t, jit_blocks, z_blocks, jit_faults; static u32 l[6]; u32 c[6] = { jit_t, z_t, draw_t, jit_blocks, z_blocks, jit_faults }; if (used * 2 > 1400000 || late > 1 || t_wait > 700000) debugf("spike %ld: %ldk = jit %ldk (%ld blocks, %ld faults) z80 %ldk (%ld) draw %ldk; wait %ldk late %d skip %d\n", n, used * 2 / 1000, (c[0] - l[0]) * 2 / 1000, c[3] - l[3], c[5] - l[5], (c[1] - l[1]) * 2 / 1000, c[4] - l[4], (c[2] - l[2]) * 2 / 1000, t_wait * 2 / 1000, late, hurry); for (int i = 0; i < 6; i++) l[i] = c[i]; }
#endif
        DEBUG_PICTURE(n, used, late, aq, ((u32[]){ repeats, skipped, underruns + overruns }), ram)     // the test game (bench/) tells which part it is in
        static struct { u32 n, cpu, max, draw, dmax, fm, skip, gaps, rep; } pt; static int was = -1; int now = *(u32 *)ram == 0x42454e43 ? ram[5] : -1;
#ifdef REPORT
        { static u32 lost0; if (now == was && was >= 0) { typeof(rep[0]) *r = &rep[was]; r->n++; r->cpu += used; if (used > r->max) r->max = used; u32 d = rcp_ticks[0], q = rcp_ticks[2]; r->draw += d; if (d > r->dmax) r->dmax = d; r->fm += rcp_ticks[1]; r->rdp += q; if (q > r->rmax) r->rmax = q; r->lost = repeats - lost0; }
          else { lost0 = repeats; if (was < 0) gaps0 = underruns + overruns, out0 = skipped; if (was == 16) report(); } }
#endif
        if (now != was) { if (was >= 0 && pt.n) debugf("part %d: %ld frames, cpu avg %ldk max %ldk of 1562k; drawing avg %ldk max %ldk, FM %ldk of 1043k; pictures repeated %ld, left out %ld, sound gaps %ld\n", was + 1, pt.n, pt.cpu / pt.n * 2 / 1000, pt.max * 2 / 1000, pt.draw / pt.n * 4 / 3000, pt.dmax * 4 / 3000, pt.fm / pt.n * 4 / 3000, repeats - pt.rep, skipped - pt.skip, underruns + overruns - pt.gaps); memset(&pt, 0, sizeof pt); pt.skip = skipped; pt.rep = repeats; pt.gaps = underruns + overruns; was = now; }
        else { pt.n++; pt.cpu += used; if (used > pt.max) pt.max = used; pt.draw += rcp_ticks[0]; if (rcp_ticks[0] > pt.dmax) pt.dmax = rcp_ticks[0]; pt.fm += rcp_ticks[1]; }
#ifdef PROF
#ifdef STEPS
        void jit_print_ops(void); if (n % 300 == 0) jit_print_ops();
#endif
        debugf("\3\n");       // the test emulator counts frames by this (tools/prof.sh)
#endif
        if (n % 60 == 0 && was < 0) {
            debugf("frame %ld: cpu avg %ldk max %ldk of 1562k; drawing max %ldk, FM %ldk of 1043k RSP; RDP %ldk; late %ld, repeated %ld, left out %ld, sound gaps %ld, blocks %ld faults %ld\n", n, t_cpu / 60 * 2 / 1000, tmax * 2 / 1000,
                rcp_ticks[3] * 4 / 3000, rcp_ticks[4] * 4 / 3000, rcp_ticks[2] * 4 / 3000, (u32)late, repeats, skipped, underruns + overruns, jit_blocks, jit_faults);
            t_cpu = tmax = 0; rcp_ticks[3] = rcp_ticks[4] = 0; skipped = 0; underruns = overruns = 0; repeats = 0;
        }
    }
}

// The whole machine on the N64 with the plain C renderer and FM: prints a hash of every frame's
// picture and sound, to compare with the PC build (tests/host.c with HASH set).
#include <rdk.h>
#include <malloc.h>
#include <string.h>
#include "../src/jit.h"
#include "../src/md.h"
#include "../src/render.h"
#include "../src/z80.h"
#ifndef FRAMES
#define FRAMES 100
#endif
static frame_t fr; static u8 img[240][320] __attribute__((aligned(16))); static s16 snd[2400] __attribute__((aligned(16)));
void md_window(int w, const u8 *at) { jit_window(w, at); }
int md_hide(u32 from, u32 to, int on) { return jit_hide(from, to, on); }
void md_run68k(s32 cycles) { jit_run(cycles); }
static int quiet;
void md_vblank(void) { jit_wait_sample(); if (quiet) return; memset(img, 0, sizeof img); render_mid(&fr, img[0], 320); mid_drawn(); }
static u32 hash(const void *p, int n) { const u32 *q = p; u32 h = 2166136261u; for (; n > 0; n -= 4) h = (h ^ *q++) * 16777619u; return h; }
static void play(int i) {           // the same as tests/host.c with ROBOT set
#ifdef ROBOT
    u32 n = i + 1, k = n & 127; md.pad[0] = n < 1500 ? k < 6 ? 0x80 : k > 63 && k < 70 ? n & 128 ? 0x40 : 0x10 : 0
        : (n % 1000 < 800 ? 8 : 4) | (n % 50 < 12 ? 0x20 : 0) | (n % 24 < 6 ? 0x40 : 0) | (n % 170 < 8 ? 0x10 : 0) | (n % 600 < 5 ? 0x80 : 0);
#endif
}
int main(void) {
    debug_init_isviewer();
    // all of it: many a header tells less than there is
    static u8 head[512] __attribute__((aligned(16))); data_cache_hit_writeback_invalidate(head, 512); dma_read(head, 0x10200000, 512);
    u32 size = mdcart_end(head) > 0x3fffff && mdcart_end(head) < 0x500000 ? 0x500000 : 0x400000; u8 *ram = memalign(0x10000, 0x10000), *vr = memalign(0x10000, 0x10000), *sr = memalign(16, 0x10000);
#ifdef PAGES       // only so many KB of the cartridge in memory
    size = 0x400000; const u8 *rom = jit_pages(memalign(8192, PAGES * 1024), PAGES * 1024, 0x10200000);
#else
    u8 *rom = memalign(0x80000, size); data_cache_hit_writeback_invalidate(rom, size); dma_read(rom, 0x10200000, size);
    // without what was filled up behind a small cartridge: the 68000 sees a small one again and again
    for (int full = 0; size > 0x80000; size -= 0x80000) { for (u32 i = size - 0x80000; i < size; i += 4) if (*(u32 *)(rom + i)) { full = 1; break; } if (full) break; }
    mdcart_small(rom, size);
#endif
#ifndef PAGES
    own_memory(rom);
#endif
    jit_init(size > 0x400000 ? 416 * 1024 : 704 * 1024); jit_map(rom, size, ram);
    memset(sr, 0xff, 65536); frame = &fr; md.lockstep = 1; md_init(rom, size, ram, vr, sr); md_reset(); fmref_reset();
    // once without looking: the first time through, a few places cost some clocks more or less until the
    // translator knows them
    quiet = 1; for (int i = 0; i < FRAMES; i++) { play(i); jit_warm = WARM; jit_made = z_made = 0; md_frame(); while (z80_ahead()) ; snd_frame_next(snd_frame_end()); } quiet = 0; memset(sr, 0xff, 65536); md_reset(); fmref_reset();
    u32 tot = 0;
    for (int i = 0; i < FRAMES; i++) {
        // (moving the busiest code together must not change anything; as often as it goes)
        extern int jit_share; extern u32 *jit_sample_at, jit_code_lo, jit_code_hi; static u32 *so_far; jit_share = 1000;
        // (neither must throwing translated code away a part at a time; where the processor was before that says nothing then)
        void jit_turn(void); if (i % 7 == 6) jit_turn(), so_far = 0;
        // (each stretch keeps the word with its address in front of it (HEAD in jit.c), also when the one before was cleared)
        if (i % 7 == 6) for (u32 *q = (u32 *)jit_code_lo + 1; q < (u32 *)jit_code_hi; q++) assertf(*q >> 16 != 0x07ca || q[-1], "a stretch without its address at %p", q);
        // (sometimes as if the newest parts were full: then it goes into an older one, which is cleared soon)
        extern int jit_pack_skip; if (i % 7 == 5) { jit_pack_skip = i / 7 % 4; jit_look_around(37); jit_look_around(0); if (so_far) jit_sample_at = so_far; jit_pack(1); z80_flush(); so_far = 0; }
        jit_look_around(37); u32 *first = jit_sample_at; if (so_far) jit_sample_at = so_far;
        play(i); u32 t0 = TICKS_READ(); jit_warm = WARM; jit_made = z_made = 0; md_frame(); u32 t = TICKS_READ() - t0; while (z80_ahead()) ; u32 *end = jit_sample_at; jit_look_around(0); tot += t;
        so_far = first; for (u32 *p = first; p < end; p++) if (*p - jit_code_lo < jit_code_hi - jit_code_lo || !(p - first & 31)) *so_far++ = *p;      // (most of the time goes into the picture here, which C draws)
        int k = snd_frame_end(); snd_expand(k); fmref_run(snd, k); snd_frame_next(k);

        debugf("F %d %08lx %08lx %d %08lx\n", i, hash(img, sizeof img), hash(snd, k * 4), (int)(t * 2 / 1000), frame_colours(&fr));
    }
    for (int k = 0; k < 16; k++) debugf("%d ", jit_step_ops[k]); debugf("pc %06lx sr %04lx rom %02x%02x\n", cpu68k.pc, m68k_get_sr(), rom[cpu68k.pc & 0x3fffff], rom[(cpu68k.pc + 1) & 0x3fffff]);
    debugf("%ld pieces loaded\n", jit_page_loads); debugf("RAM %08lx\n", hash(ram, 2560)); debugf("blocks %ld flushes %ld faults %ld steps %ld code %ld avg %ldk cycles\nDONE\n", jit_blocks, jit_flushes, jit_faults, jit_steps, jit_code_used(), tot / FRAMES * 2 / 1000);
    while (1) {}
}

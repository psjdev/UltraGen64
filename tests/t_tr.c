// The whole machine on the N64 with the plain C renderer and FM: prints a hash of every frame's
// picture and sound, to compare with the PC build (tests/host.c with HASH set).
#include <libdragon.h>
#include <malloc.h>
#include <string.h>
#include "../src/jit.h"
#include "../src/md.h"
#include "../src/render.h"
#ifndef FRAMES
#define FRAMES 100
#endif
static frame_t fr; static u8 img[240][320] __attribute__((aligned(16))); static s16 snd[2400] __attribute__((aligned(16)));
static int quiet;
static u32 rh(void) { u32 h = 7; for (int i = 0; i < 16; i++) h = h * 31 + cpu68k.r[i]; return h; }
#define LOGC(P) P("R %06x %d %08x sr %04x in %d irq %d dma %d vs %x\n", (int)cpu68k.pc & 0xffffff, (int)cpu68k.cycles, (int)rh(), (int)m68k_get_sr() & 0xff00, (int)cyc0, (int)cpu68k.irq, (int)vdp.dma_end, vdp.code << 16 | vdp.addr)
void md_window(int w, const u8 *at) { jit_window(w, at); }
int md_hide(u32 from, u32 to, int on) { return 0; }
void md_run68k(s32 cyc0) { jit_run(cyc0); if (!quiet) LOGC(debugf); }
void md_vblank(void) { if (quiet) return; memset(img, 0, sizeof img); render_mid(&fr, img[0], 320); mid_drawn(); }
static u32 hash(const void *p, int n) { const u32 *q = p; u32 h = 2166136261u; for (; n > 0; n -= 4) h = (h ^ *q++) * 16777619u; return h; }
int main(void) {
    debug_init_isviewer();
    // all of it: many a header tells less than there is
    u32 size = 0x400000; u8 *rom = memalign(0x100000, size), *ram = memalign(0x10000, 0x10000), *vr = memalign(0x10000, 0x10000), *sr = memalign(16, 0x10000);
    data_cache_hit_writeback_invalidate(rom, size); dma_read(rom, 0x10200000, size);
    jit_init(768 * 1024); jit_map(rom, size, ram);
    frame = &fr; md_init(rom, size, ram, vr, sr); md_reset(); fmref_reset();
    // once without looking: the first time through, a few places cost some clocks more or less until the
    // translator knows them
    quiet = 1; for (int i = 0; i < FRAMES; i++) { md_frame(); snd_frame_next(snd_frame_end()); } quiet = 0; md_reset(); fmref_reset();
    u32 tot = 0;
    for (int i = 0; i < FRAMES; i++) {
        u32 t0 = TICKS_READ(); md_frame(); u32 t = TICKS_READ() - t0; tot += t;
        int k = snd_frame_end(); snd_expand(k); fmref_run(snd, k); snd_frame_next(k);

        debugf("F %d %08lx %08lx %d\n", i, hash(img, sizeof img), hash(snd, k * 4), (int)(t * 2 / 1000));
    }
    for (int k = 0; k < 16; k++) debugf("%d ", jit_step_ops[k]); debugf("pc %06lx sr %04lx rom %02x%02x\n", cpu68k.pc, m68k_get_sr(), rom[cpu68k.pc & 0x3fffff], rom[(cpu68k.pc + 1) & 0x3fffff]);
    debugf("blocks %ld flushes %ld faults %ld steps %ld code %ld avg %ldk cycles\nDONE\n", jit_blocks, jit_flushes, jit_faults, jit_steps, jit_code_used(), tot / FRAMES * 2 / 1000);
    while (1) {}
}

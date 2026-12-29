// The RDP's time for what the emulator's picture is made of, against a real console's.
// The console's numbers are the PIPEBUSY medians that github.com/Nekokabu/N64Research publishes (at ac4def44, NTSC,
// 1_parallel_fix/4_rdp_timing_v3/hardware/rdp_timing_005.txt): first with the picture's output off, then on.
// tools/mk.sh rdptest.z64 builds it and n64-run (tools/meter) runs it; a console prints to the flash cartridge's USB log.
#include <libdragon.h>
#include <malloc.h>
typedef uint64_t u64; typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
#define DP(r) (((volatile u32 *)0xA4100000)[r])
#define VI(r) (((volatile u32 *)0xA4400000)[r])
#define P(x) (*q++ = (x))
enum { FILL, COPY, TILE, BLOCK, PALETTE };
static const struct { const char *name; u8 kind, size; u16 w, h, n; int console[2]; } T[] = {     // size: 1 = 8 bits, 2 = 16
    {"fill 320x240", FILL, 2, 320, 240, 1, {44267, 47077}}, {"fill 320x1", FILL, 2, 320, 1, 32, {5927, 6036}},
    {"fill 128x128", FILL, 2, 128, 128, 4, {38401, 41048}}, {"fill 32x32", FILL, 2, 32, 32, 32, {25883, 27292}},
    {"copy 320x240", COPY, 1, 320, 240, 1, {49120, 52326}}, {"copy 320x1", COPY, 1, 320, 1, 32, {6924, 7088}},
    {"copy 128x128", COPY, 1, 128, 128, 4, {42570, 45246}}, {"copy 32x32", COPY, 1, 32, 32, 32, {27230, 28530}},
    {"tile 8 bit 32x32", TILE, 1, 32, 32, 8, {7560, 7608}}, {"tile 8 bit 64x64", TILE, 1, 64, 64, 8, {16984, 17212}},
    {"tile 16 bit 32x32", TILE, 2, 32, 32, 8, {8692, 8808}}, {"tile 16 bit 64x32", TILE, 2, 64, 32, 8, {15492, 15764}},
    {"block 512 bytes", BLOCK, 2, 16, 16, 8, {2060, 2060}}, {"block 2048 bytes", BLOCK, 2, 32, 32, 8, {7222, 7278}},
    {"block 4096 bytes", BLOCK, 2, 64, 32, 8, {14024, 14288}},
    {"palette 16", PALETTE, 2, 16, 1, 8, {636, 636}}, {"palette 256", PALETTE, 2, 256, 1, 8, {2722, 2684}},
    {"tile 8 bit 320x6", TILE, 1, 320, 6, 8, {0, 0}},                                              // what src/rcp.c loads
};
static u64 *list, *q; static u8 *tex; static u16 *fb;

static void build(int i) {
    int w = T[i].w, h = T[i].h, s = T[i].size, kind = T[i].kind; q = UncachedAddr(list);
    if (kind <= COPY) {
        P(0x3full << 56 | 2ull << 51 | 319ull << 32 | PhysicalAddr(fb)); P(0x2dull << 56 | 1280 << 12 | 960);
        P(0x2full << 56 | (kind == FILL ? 3ull : 2ull) << 52);
        if (kind == FILL) P(0x37ull << 56 | 0x08430843);
        else P(0x35ull << 56 | 2ull << 53 | 1ull << 51 | 4ull << 41 | 5 << 14 | 5 << 4);
        for (int k = 0; k < T[i].n; k++) {
            u64 r = (u64)((w - 1) << 2) << 44 | (u64)((h - 1) << 2) << 32;
            if (kind == FILL) P(0x36ull << 56 | r); else { P(0x24ull << 56 | r); P(4 << 26 | 1 << 10); }
        }
    } else {
        u64 kbytes = kind == PALETTE ? 0 : kind == TILE ? (w * s + 7) / 8 : 0;
        P(0x3dull << 56 | (s == 1 ? 2ull : 0ull) << 53 | (u64)s << 51 | (u64)(w - 1) << 32 | PhysicalAddr(tex));
        P(0x35ull << 56 | (kind == PALETTE ? 0ull : (s == 1 ? 2ull : 0ull) << 53 | (u64)s << 51) | kbytes << 41 | (kind == PALETTE ? 256ull << 32 : 0) | 7 << 24);
        for (int k = 0; k < T[i].n; k++) {
            P(0x26ull << 56);
            if (kind == TILE) P(0x34ull << 56 | 7 << 24 | (w - 1) << 14 | (h - 1) << 2);
            else if (kind == BLOCK) P(0x33ull << 56 | 7 << 24 | (w * h - 1) << 12);
            else P(0x30ull << 56 | 7 << 24 | (w - 1) << 14);
        }
    }
    P(0x29ull << 56);
}

static int run(int vi) {                                                                            // the shortest of three
    int best = 1 << 30;
    for (int k = 0; k < 3; k++) {
        if (vi) { while (VI(4) > 20) ; while (VI(4) < 40) ; }
        disable_interrupts(); DP(3) = 0x15 | 0x3c0; MEMORY_BARRIER();                               // counters to 0
        DP(0) = PhysicalAddr(list); DP(1) = PhysicalAddr(q);
        u32 t = TICKS_READ(); while (TICKS_READ() - t < 90000) ; while (DP(3) & 0x60) ;
        int p = DP(6) & 0xffffff; *(volatile u32 *)0xA4300000 = 0x800; enable_interrupts();
        if (p < best) best = p;
    }
    return best;
}

int main(void) {
    debug_init_isviewer(); debug_init_usblog(); list = memalign(64, 8192); data_cache_hit_writeback_invalidate(list, 8192);
    tex = (u8 *)0x80300000; fb = (u16 *)0x80200000; data_cache_hit_writeback_invalidate(tex, 65536); data_cache_hit_writeback_invalidate(fb, 320 * 240 * 2);
    vi_init(); vi_show(&(surface_t){.flags = FMT_RGBA16, .width = 320, .height = 240, .stride = 640, .buffer = fb}); wait_ms(100); u32 mode = VI(0);
    for (int vi = 0; vi < 2; vi++) {
        disable_interrupts(); VI(0) = vi ? mode : 0; enable_interrupts(); wait_ms(50);
        for (int i = 0; i < sizeof T / sizeof *T; i++) {
            build(i); int m = run(vi), c = T[i].console[vi];
            debugf("%-18s picture %-3s %6d", T[i].name, vi ? "on" : "off", m); if (c) debugf(" console %6d %+6.1f%%", c, 100.0 * (m - c) / c); debugf("\n");
        }
    }
    debugf("DONE\n"); for (;;) ;
}

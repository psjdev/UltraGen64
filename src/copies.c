// What isn't as SEGA sold it: files with a wrong checksum, and the boards of unlicensed cartridges, with chips that answer
// with a number, so that a plain copy of the ROM is noticed, or that show another part of the ROM at address 0. What each
// board does was read from the programs that use it.
#include <string.h>
#include <stdlib.h>
#include "md.h"

enum { PLAIN, ANSWERS, LATCH, SWAP, BOOT };
// Known by the first two words and the checksum of the header, as these games have no serial number.
typedef struct { u32 sp, pc; u16 sum; u8 kind; struct { u32 at; u8 v; } says[4]; } copy_t;
static const copy_t copies[] = {
    { 0x00ffff00, 0x00000200, 0x0000, ANSWERS, { { 0x400000, 0x90 }, { 0x401000, 0xd3 } } },
    { 0x00000200, 0x00000300, 0x0000, ANSWERS, { { 0x400000, 0x55 }, { 0x400002, 0x0f } } },
    { 0x00fffffe, 0x000004b2, 0x0000, ANSWERS, { { 0x400000, 0x55 }, { 0x400002, 0x0f }, { 0x400004, 0xaa }, { 0x400006, 0xf0 } } },
    { 0x00ffff00, 0x00000300, 0xfb40, ANSWERS, { { 0x400002, 0xaa }, { 0x400006, 0xf0 } } },
    { 0x00000000, 0x000dd4a6, 0xd6fc, LATCH },
    { 0x00fffff0, 0x00000300, 0x47f9, SWAP },
};
static const copy_t *copy; static u8 kind, latch[128], echo[2], echoes, bank, size, shown; static u8 *under;
#define SWAP_AT 0x770077
#define BOOT_AT 0x7e000

static u32 lift(void) { return kind == BOOT ? 0x2000 : 0x8000; }      // how much of the ROM is covered at address 0
// The ROM's start changes places with another part, or comes back. The translated code of these 512 KB is made again.
static __attribute__((noinline)) void cover(u32 from) {
    for (u32 i = 0; i < lift(); i += 4096) { u8 *at = md_rom_at(md.rom + i); memcpy(at, from ? md.rom + from + i : under + i, 4096); }
    const u8 *w = md.win[0]; md_window(0, 0); md_window(0, w); if (cpu68k.cycles > 0) { md.held += cpu68k.cycles; cpu68k.cycles = 0; }
}
// Two parts of the ROM change places for good: the first of them is where a menu's game was
static __attribute__((noinline)) void trade(u32 at, u32 n) {
    u8 *b = malloc(4096); if (!b || !at || at + n > md.rom_size) { free(b); return; }
    for (u32 i = 0; i < n; i += 4096) { u8 *p = md_rom_at(md.rom + i), *q = md_rom_at(md.rom + at + i); memcpy(b, p, 4096); memcpy(p, q, 4096); memcpy(q, b, 4096); }
    free(b);
}
// The header's checksum, where only that is wrong: many games add up their ROM and stop when it doesn't fit. 0x100 off is
// one changed byte; 4A20 was written there by some tool, into many games. Any other wrong sum stays: those who change a game
// often make it expect one.
static __attribute__((noinline)) void mend(void) {
    u32 end = mdcart_end(md.rom) + 1, s = 0; if (md.rom_size > 0x200000 || end > md.rom_size || end < 0x400 || end & 3) return;
    for (const u32 *p = (const u32 *)(md.rom + 0x200), *e = (const u32 *)(md.rom + end); p < e; p++) {
        u32 v = *p;
        #if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        v = __builtin_bswap32(v);
        #endif
        s += v + (v >> 16);
    }
    u16 head = md.rom[0x18e] << 8 | md.rom[0x18f], sum = s; if (head == sum || (head != 0x4a20 && head != (u16)(sum + 0x100))) return;
    u8 *at = md_rom_at(md.rom + 0x18e); at[0] = sum >> 8; at[1] = sum;
}
int copy_init(void) {
    mend();
    const u8 *r = md.rom; kind = PLAIN; copy = 0; free(under); under = 0; shown = 0;
    #define L32(o) (r[o] << 24 | r[(o) + 1] << 16 | r[(o) + 2] << 8 | r[(o) + 3])
    for (u32 i = 0; i < sizeof copies / sizeof *copies; i++) {
        const copy_t *c = &copies[i]; if (c->sp == (u32)L32(0) && c->pc == (u32)L32(4) && c->sum == (r[0x18e] << 8 | r[0x18f])) copy = c, kind = c->kind;
    }
    // Realtec's boards start with the last 8 KB at address 0: they have a program and a header of their own.
    if (md.rom_size == 0x80000 && !memcmp(r + BOOT_AT + 0x100, "SEGA", 4)) kind = BOOT;
    if (kind >= SWAP) { under = malloc(lift()); if (under) memcpy(under, r, lift()); else kind = PLAIN; }
    return kind;
}
void copy_reset(void) {
    memset(latch, 0, sizeof latch); echoes = 0; bank = 0; if (kind < SWAP) return;
    if (kind == BOOT) { shown = 1; cover(BOOT_AT); } else if (shown) shown = 0, cover(0);
}
u32 copy_r8(u32 a) {
    if (own_ram) return own_port_r(a);
    if (kind == ANSWERS) for (int k = 0; k < 4; k++) if (copy->says[k].at == a) return copy->says[k].v;
    if (a - 0x400000 < 8 && echoes >> (a >> 2 & 1) & 1) return echo[a >> 2 & 1];
    if (kind == LATCH && a >> 8 == 0xa130) return a & 1 ? latch[a >> 1 & 127] >> 1 : 0;
    return 0xff;
}
void copy_w8(u32 a, u32 v) {
    if (own_ram) { own_port_w(a, v); return; }
    // Two registers at 400000 and 400004, which can be read back two bytes further on. Any plain cartridge that writes there has them.
    if (kind == PLAIN && a - 0x400000 < 8) echo[a >> 2 & 1] = v, echoes |= 1 << (a >> 2 & 1);
    else if (kind == LATCH && a >> 8 == 0xa130 && a & 1) latch[a >> 1 & 127] = v;
    else if (kind == SWAP && a == SWAP_AT && (v & 1) != shown) { shown = v & 1; cover(shown ? 0x8000 : 0); }
    else if (kind == BOOT) {      // 402000: how many 128 KB, 404000 and 400000: from which on, and go
        if (a == 0x404000) bank = v & 7;
        else if (a == 0x402000) size = v & 31;
        else if (a == 0x400000 && v & 1 && shown) shown = 0, cover(0), trade(((v & 6) << 2 | bank) << 17, size << 17);
    }
}

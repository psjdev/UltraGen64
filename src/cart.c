// What is on the cartridge besides plain ROM: battery memory, serial EEPROMs, banks, extra controller sockets,
// and what the header tells about the region.
#include <string.h>
#include <stdlib.h>
#include "md.h"

#define L32(o) (md.rom[o] << 24 | md.rom[(o) + 1] << 16 | md.rom[(o) + 2] << 8 | md.rom[(o) + 3])
enum { NONE, EA, SEGA, ACC16, ACC32, CODE };     // how an EEPROM is wired
typedef struct { const char *id; u32 sp; u16 sum; u8 wire, bits, page; u16 mask; } board_t;     // bits of the address: 7 (X24C01), 8, 16
// Boards by the serial number in the header (some games have none: then by the first word and the checksum). No mask: no EEPROM, only sockets.
static const board_t boards[] = {
    { "T-50176", 0, 0, EA, 7, 3, 0x7f }, { "T-50396", 0, 0, EA, 7, 3, 0x7f }, { "T-50446", 0, 0, EA, 7, 3, 0x7f }, { "T-50516", 0, 0, EA, 7, 3, 0x7f }, { "T-50606", 0, 0, EA, 7, 3, 0x7f },
    { " T-12046", 0, 0, SEGA, 7, 3, 0x7f }, { " T-12053", 0, 0, SEGA, 7, 3, 0x7f }, { "MK-1215", 0, 0, SEGA, 7, 3, 0x7f }, { "MK-1228", 0, 0, SEGA, 7, 3, 0x7f }, { "G-5538", 0, 0, SEGA, 7, 3, 0x7f },
    { "PR-1993", 0, 0, SEGA, 7, 3, 0x7f }, { " G-4060", 0, 0, SEGA, 7, 3, 0x7f }, { "00001211", 0, 0, SEGA, 7, 3, 0x7f }, { "00004076", 0, 0, SEGA, 7, 3, 0x7f }, { "G-4524", 0, 0, SEGA, 7, 3, 0x7f }, { "00054503", 0, 0, SEGA, 7, 3, 0x7f },
    { "T-81033", 0, 0, ACC16, 8, 3, 0xff }, { "T-081326", 0, 0, ACC16, 8, 3, 0xff }, { "T-081276", 0, 0, ACC32, 8, 7, 0xff }, { "T-81406", 0, 0, ACC32, 8, 15, 0x1ff }, { "T-081586", 0, 0, ACC32, 8, 15, 0x7ff },
    { "T-81476", 0, 0, ACC32, 16, 63, 0x1fff }, { "T-81576", 0, 0, ACC32, 16, 63, 0x1fff },
    { "T-120106", 0, 0, CODE, 8, 15, 0x3ff }, { "00000000", 0x444e4c44, 0x168b, CODE, 8, 15, 0x3ff }, { "00000000", 0x444e4c44, 0x165e, CODE, 8, 15, 0x7ff }, { "T-120096", 0, 0, CODE, 8, 15, 0x7ff }, { "T-120146", 0, 0, CODE, 16, 63, 0x1fff },
    { "00000000", 0xfffffffc, 0x168b, CODE, 0, 0, 0 }, { "00000000", 0xfffffffc, 0x165e, CODE, 0, 0, 0 }, { "T-120066", 0, 0, CODE, 0, 0, 0 }, { "T-123456", 0, 0, CODE, 0, 0, 0 }, { "XXXXXXXX", 0, 0xdf39, CODE, 0, 0, 0 },
};
static int wire, sockets; static u32 file_end;
static struct { u8 bits, page; u16 mask; u8 sda, scl, out, phase, n, rw, dev; u16 at; u8 shift; } ee;
enum { IDLE, ADDR7, DEV, HIGH, LOW, WRITE, READ };

// ---- the serial line: things happen as the clock rises (a bit is taken) and falls (the answer changes) ----
static void ee_line(int scl, int sda) {
    if (ee.scl && scl) {
        if (ee.sda && !sda) { ee.phase = ee.bits == 7 ? ADDR7 : DEV; ee.n = 0; ee.out = 1; }        // start
        else if (!ee.sda && sda) { ee.phase = IDLE; ee.out = 1; }                                    // stop
    } else if (!ee.scl && scl) {
        if (ee.phase == IDLE) ;
        else if (ee.n < 8) { if (ee.phase != READ) ee.shift = ee.shift << 1 | sda; ee.n++; }
        else { ee.n = 9; if (ee.phase == READ && sda) ee.phase = IDLE; }                             // the console has had enough
    } else if (ee.scl && !scl && ee.phase != IDLE) {
        u8 *m = md.sram;
        if (ee.phase == READ) {
            if (ee.n == 9) { ee.n = 0; ee.at = (ee.at + 1) & ee.mask; }
            ee.out = ee.n < 8 ? m[ee.at] >> (7 - ee.n) & 1 : 1;
        } else if (ee.n == 8) ee.out = 0;       // understood
        else if (ee.n == 9) {
            ee.n = 0; ee.out = 1; u8 b = ee.shift;
            switch (ee.phase) {
            case ADDR7: ee.at = b >> 1; ee.phase = b & 1 ? READ : WRITE; break;
            case DEV: ee.dev = b >> 1 & 7; if (b & 1) { if (ee.bits == 8) ee.at = (ee.at & 0xff) | (ee.dev << 8 & ee.mask); ee.phase = READ; } else ee.phase = ee.bits == 16 ? HIGH : LOW; break;
            case HIGH: ee.at = b << 8 & ee.mask; ee.phase = LOW; break;
            case LOW: ee.at = ee.bits == 16 ? (ee.at & 0xff00) | b : (ee.dev << 8 | b) & ee.mask; ee.phase = WRITE; break;
            case WRITE: if (m[ee.at] != b) { m[ee.at] = b; md.sram_dirty = 1; } ee.at = (ee.at & ~ee.page) | ((ee.at + 1) & ee.page); break;
            }
            if (ee.phase == READ) ee.out = m[ee.at] >> 7;
        }
    }
    ee.scl = scl; ee.sda = sda;
}
static int ee_out(void) { return ee.phase == IDLE ? ee.sda : ee.out; }

// ---- the ROM's place in the memory map: eight windows of 512 KB ----
// 0 in md.win: every access comes here.
static void window(int w, const u8 *at) { if (md.win[w] == at) return; md.win[w] = at; md_window(w, at); }
static u32 bank_now[8];
// Beyond the chip's end it starts again, as its size is a power of two; without one, there is nothing.
static const u8 *bank_at(u32 b) {
    u32 at = b << 19, all = 0x80000; while (all < md.rom_size) all <<= 1; at &= all - 1;
    return at < md.rom_size ? md.rom + at : 0;
}
void mdcart_banks(u32 a, u32 v) {         // 0xa130f3 - ff
    int w = a >> 1 & 7; if (!w) return;
    v &= 0x3f; if (v == bank_now[w]) return;
    int on = md.sram_on; if (on && md.sram_start >> 19 == (u32)w) sram_show(0);
    bank_now[w] = v; window(w, bank_at(v)); if (on) sram_show(1);
}

// ---- reads and writes that aren't plain ROM ----
u32 mdcart_r8(u32 a) {
    if (wire == CODE) {
        if (a < 0x380000) return 0xff;
        if (!(a & 1)) return sockets ? pad_lines(3, md.jcart_th) & 0x3f : 0xff;
        return (sockets ? pad_lines(2, md.jcart_th) & 0x7f : 0) | (ee.bits ? ee_out() << 7 : 0);
    }
    static const u8 out[6] = { 0, 7, 0, 1, 0, 7 };
    return a & 1 && wire ? ee_out() << out[wire] : 0xff;
}
// n: bytes at once
void mdcart_w(u32 a, u32 v, int n) {
    if (a < 0x200000 || !wire) return;
    int low = n == 2 || a & 1;
    switch (wire) {
    case EA: if (low) ee_line(v >> 6 & 1, v >> 7 & 1); break;
    case SEGA: if (low) ee_line(v >> 1 & 1, v & 1); break;
    case ACC16: ee_line(v >> 1 & 1, v & 1); break;
    case ACC32: if (a >= 0x300000) break;
        if (n == 2) { for (int w = 4; w < 6; w++) window(w, v & 1 ? bank_at(w) : 0); }              // ROM or EEPROM
        else if (a & 1) ee_line(ee.scl, v & 1); else ee_line(v & 1, ee.sda);
        break;
    case CODE:
        if (a >= 0x380000) { if (sockets) { md.jcart_th = v & 1; pad_edge(2, v & 1); pad_edge(3, v & 1); } }
        else if (a >= 0x300000 && ee.bits) ee_line(v >> 1 & 1, v & 1);
    }
}

// ---- what this cartridge is ----
static int has(u32 at, int n, const char *s) { int l = strlen(s); for (int i = 0; i + l <= n; i++) if (!memcmp(md.rom + at + i, s, l)) return 1; return 0; }
#define SERIAL(s) has(0x182, 12, s)
#define NAME(s) (has(0x120, 48, s) || has(0x150, 48, s))
u32 mdcart_end(const u8 *rom) { u32 e = rom[0x1a4] << 24 | rom[0x1a5] << 16 | rom[0x1a6] << 8 | rom[0x1a7]; return e; }
static void region(void) {
    int j = 0, u = 0, e = 0; const u8 *r = md.rom + 0x1f0;
    if (!memcmp(r, "EUROPE", 6)) e = 1;
    else {
        for (int i = 0; i < 3; i++) { if (r[i] == 'J') j = 1; if (r[i] == 'U') u = 1; if (r[i] == 'E') e = 1; }
        if (!(j | u | e)) { int h = r[0] >= '0' && r[0] <= '9' ? r[0] - '0' : r[0] >= 'A' && r[0] <= 'F' ? r[0] - 'A' + 10 : 4; j = h & 1; u = h >> 2 & 1; e = h >> 3 & 1; }
    }
    md.home = !u && j; md.pal_tv = !u && !j && e;
}
// rom_size: in whole pieces of 512 KB
void mdcart_init(void) {
    file_end = mdcart_end(md.rom); wire = sockets = 0; memset(&ee, 0, sizeof ee); ee.sda = ee.scl = ee.out = 1; md.sram_start = 1; md.sram_end = 0; region();
    u16 sum = md.rom[0x18e] << 8 | md.rom[0x18f]; u32 sp = L32(0); int ra = md.rom[0x1b0] == 'R' && md.rom[0x1b1] == 'A', want = 0;
    u32 s = L32(0x1b4) & 0xffffff, e = L32(0x1b8) & 0xffffff;
    for (u32 i = 0; i < sizeof boards / sizeof *boards; i++) {
        const board_t *b = &boards[i]; if (!SERIAL(b->id) || (b->sp && b->sp != sp) || (b->sum && b->sum != sum)) continue;
        if (b->id[0] == ' ' && ra && e > s + 2) continue;       // changed by someone to use plain memory
        wire = b->wire; ee.bits = b->mask ? b->bits : 0; ee.page = b->page; ee.mask = b->mask; sockets = wire == CODE && !SERIAL("T-120106") && !SERIAL("T-120146"); break;
    }
    if (!wire && ra && (md.rom[0x1b2] == 0xe8 || e < s + 2)) { wire = SEGA; ee.bits = 7; ee.page = 3; ee.mask = 0x7f; }
    if (!wire && ra) {
        want = 1; if (SERIAL("T-26013")) s = 0x200001, e = 0x203fff; else if (s == 0xff0000) want = 0; else if (s >= 0x800000) s = 0x200000, e = 0x20ffff;
        if (e < s || e - s > 0xffff) e = s + 0xffff;
    } else if (!wire) {
        s = 0x200001; e = 0x203fff;
        if (SERIAL("T-50086") || SERIAL("ACLD007") || SERIAL("T-50286")) want = 1;
        else if (NAME("SONIC & KNUCKLES")) want = file_end >= 0x200000 || md.rom_size >= 0x400000;  // with Sonic 3 on top
        else if (SERIAL("T-113016") || NAME("SONIC THE HEDGEHOG 2")) want = 0;
        else if (file_end < 0x200000) want = 1, s = 0x200000, e = 0x20ffff;                         // it may have some that the header keeps quiet about
    }
    md.save_bytes = ee.bits ? ee.mask + 1 : 0;
    if (want && md.sram) { md.sram_start = s & 0xfffffe; md.sram_end = e | 1; }
    if (!wire && !want) md.sram = 0;
    // hidden behind ROM until the game asks, unless there is no ROM
    md.sram_show0 = want && (md.sram_start > file_end || SERIAL("T-172026") || SERIAL("T-172116")) && !NAME("SONIC THE HEDGEHOG 3");
    if (want && md.sram_start < md.rom_size && md.sram_start < 0x400000) md.covered = malloc(md.sram_end - md.sram_start + 1);
    md.tap = 0; if (sockets) md.tap = TAP_NONE; else if (md.npads > 2) { if (has(0x190, 16, "4")) md.tap = TAP_SEGA; else if (has(0x180, 14, "T-50") || has(0x180, 14, "T-172")) md.tap = TAP_EA; }
}
void mdcart_reset(void) {
    for (int w = 0; w < 8; w++) {
        bank_now[w] = w; const u8 *p = bank_at(w);
        if (md.sram_end > md.sram_start && w >= (int)(md.sram_start >> 19) && w <= (int)(md.sram_end >> 19) && w << 19 >= (int)md.rom_size) p = 0;
        if ((wire == EA || wire == SEGA || wire == ACC16) && w >= 4) p = 0; if (wire == CODE && w == 7) p = 0;
        md.win[w] = (const u8 *)1; window(w, p);
    }
}

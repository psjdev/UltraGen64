// Memory map, controllers, and the order in which everything runs.
#include <stdlib.h>
#include <string.h>
#include "md.h"
#include "wait.h"
#include "z80.h"
md_t md;

#ifdef N64
void z80_poked(u32 a); void z80_flush(void); extern const u8 *z_bankp;  // z80jit.c
#include "jit.h"
#else
#define z80_poked(a)
#define z80_flush()
static const u8 *z_bankp;
#endif
static void bank_point(void) { const u8 *w = md.z80_bank < 0x400000 ? md.win[md.z80_bank >> 19] : 0; z_bankp = w ? w + (md.z80_bank & 0x7ffff) - 0x8000 : 0; }
static void set_bank(u32 v) { md.z80_bank = (md.z80_bank >> 1 | (v & 1) << 23) & 0xff8000; bank_point(); }
u32 now_mclk(void) { return TO_MCLK(md.slice_end - md.held - cpu68k.cycles); }

#ifdef N64
#define z80_sync z_sync_c       // z80_sync itself is in z80_entry.S; it comes here when a copy has the bus
void z80_sync(u32 t) __attribute__((section(".text.unlikely.z_sync_c")));
#endif
void z80_sync(u32 t) {
    if (t <= md.z80_t) return;
    if (md.z80_bus || md.z80_reset) { md.z80_t = t; return; }
    s32 n = (t - md.z80_t) / 15; if (n <= 0) return;
    // the clock starts at the target, so that hooks can tell the time from what is left
    // (z80_lim is only touched when it is needed: it shares a place in the data cache with the stack of the fault handler)
    u32 w = !md.lockstep && md.dma_until > md.z80_t; md.z80_t += n * 15; if (w) z80_lim = (s32)(md.z80_t - md.dma_until) / 15;
    z80_run(n); md.z80_t -= z80.cycles * 15; if (w) z80_lim = Z80_NOLIM;    // cycles is 0 or below
}
#undef z80_sync
static inline u32 z80_now(void) { return md.z80_t - z80.cycles * 15; }

// ---- controllers ----
// one plugged in: how often TH went up tells a six-button pad what to show (pad_th: count * 2 + TH), until 1.6 ms pass without
void pad_edge(int k, int th) {
    u32 t = md.frames * (u32)(LINES * MCLK_LINE) + now_mclk(), n = md.pad_th[k];
    if (t - md.pad_t[k] > 90000) n &= 1;
    if (th && !(n & 1)) { if (n < 8) n += 2; md.pad_t[k] = t; }
    md.pad_th[k] = (n & ~1) | th;
}
// pad bits: 0 up 1 down 2 left 3 right 4 B 5 C 6 A 7 start 8 Z 9 Y 10 X 11 mode
u32 pad_lines(int k, int th) {
    u32 b = ~md.pad[k], v; int n = md.three || md.frames * (u32)(LINES * MCLK_LINE) + now_mclk() - md.pad_t[k] > 90000 ? 0 : md.pad_th[k] >> 1;
    if (th) return n == 3 ? 0x40 | (b >> 8 & 15) | (b & 0x30) : 0x40 | (b & 0x3f);
    v = (b >> 2 & 0x30) | (b & 3); if (n == 2) v &= 0x30; else if (n == 3) v |= 15;
    return v;
}
static u32 tap_since __attribute__((section(".bss.apart")));
// Sega's Team Player: TH low starts it, every change of TR then brings the next four bits
static u32 tap_r(void) {
    u32 tl = md.tap_state >> 1 & 0x10, n = md.tap_n;
    if (n > 7) md.tap_try = TAP_SURE;
    if (n == 0) return tl | 3; if (n == 1) return tl | 15; if (n < 4) return tl;
    int kind = md.three ? 0 : 1; if (n < 8) return tl | (n - 4 < md.npads ? kind : 15);
    int each = 2 + kind, k = (n - 8) / each; if (k >= md.npads) return tl | 15;
    return tl | (~md.pad[k] >> (n - 8) % each * 4 & 15);
}
#define OUT(p) ((md.pad_data[p] & md.pad_ctrl[p]) | (~md.pad_ctrl[p] & 0x7f))     // the lines as they go out, pulled up where nobody drives
static void pads_changed(int p) {
    u32 o = OUT(p); int th = o >> 6 & 1;
    if (md.tap == TAP_SEGA) {
        if (p) { pad_edge(1, th); return; }
        u32 s = (md.tap_state & ~md.pad_ctrl[0]) | (md.pad_data[0] & md.pad_ctrl[0]);
        if (s & 0x40) md.tap_n = 0; else if ((s ^ md.tap_state) & 0x60 && md.tap_n < 40) md.tap_n++;
        md.tap_state = s; return;
    }
    if (md.tap == TAP_EA) { if (p) { if (!(o & 3)) md.tap_n = o >> 4 & 7; } else pad_edge(md.tap_n & 3, th); return; }
    if (p < 2) pad_edge(p, th);
}
static u32 pad_r(int p) {
    u32 v = 0x7f; int th = OUT(p) >> 6 & 1;
    if (md.tap_try == 1 && md.frames - tap_since > 1) md.tap = TAP_NONE, md.tap_try = 0;
    if (md.tap == TAP_SEGA && !p) v = tap_r(); else if (md.tap == TAP_EA) { if (!p) v = md.tap_n & 4 ? 0x7c : pad_lines(md.tap_n & 3, th); }
    else if (p < md.npads && p < 2) {
        v = pad_lines(p, th);
        if (md.pad_low[p]) { if ((s32)(md.pad_low[p] - md.frames * (u32)(LINES * MCLK_LINE) - now_mclk()) > 0) v = pad_lines(p, 0) | 0x40; else md.pad_low[p] = 0; }
    }
    return (v & ~md.pad_ctrl[p]) | (md.pad_data[p] & (md.pad_ctrl[p] | 0x80));
}
static u32 io_r(u32 a) {
    int r = a >> 1 & 15;
    switch (r) {
    case 0: return (md.home ? 0x20 : 0xa0) | (md.pal_tv ? 0x40 : 0);
    case 1: case 2: case 3: return pad_r(r - 1);
    case 4: case 5: case 6: return md.pad_ctrl[r - 4];
    case 7: case 10: case 13: return 0xff;
    }
    return 0;
}
// Which adapter for more than two pads does a game know? It shows in how it looks for one, whatever its header says.
// EA's: 7C on the second socket's lines, then the first one must answer with 0 in its two lowest. Sega's: TR is driven too, as no
// pad needs it. Before that many ask with TR's bit set what is plugged in (70, 30): that is answered once as the adapter does. A
// game that then reads no pad through the adapter wanted to know something else, and gets its pads. Nor is it a question when
// there is more in the lowest bits, or TH was low with TR set before: that program reads a pad and writes back what it read.
static __attribute__((noinline, section(".text.asks"))) void tap_ask(int r, u32 v) {
    if (r == 5) { if (v == 0x7f && md.pad_data[1] == 0x7c) md.tap = TAP_EA; return; }
    if (md.tap == TAP_EA) return;
    int drives = md.pad_ctrl[0] & 0x20;
    if (r == 4) { if (v & 0x20) md.tap = TAP_SEGA, md.tap_try = 2; else if (drives && md.tap_try == 2) md.tap_try = 1, tap_since = md.frames; }
    else if (r == 1 && !drives && v & 0x40) {
        if (md.tap == TAP_ASK && (v & 0x2f) == 0x20 && (md.pad_data[0] & 0x60) != 0x20) md.tap = TAP_SEGA, md.tap_try = 1, tap_since = md.frames;
        else if (md.tap_try == 1 && !(md.pad_data[0] & 0x40)) md.tap = TAP_NONE, md.tap_try = 0;
    }
}
static void io_w(u32 a, u32 v) {
    int r = a >> 1 & 15;
    if (md.npads > 2 && md.tap_try < TAP_SURE) tap_ask(r, v);
    if (r >= 1 && r <= 3) { md.pad_data[r - 1] = v; pads_changed(r - 1); }
    if (r >= 4 && r <= 6) {
        int p = r - 4, low = md.pad_ctrl[p] & ~md.pad_data[p] & 0x40; md.pad_ctrl[p] = v;
        // TH let go of while low rises slowly, and the pad goes on showing Start and A (Decap Attack reads them that way)
        if (low && !(v & 0x40) && p < 2) md.pad_low[p] = md.frames * (u32)(LINES * MCLK_LINE) + now_mclk() + 172;
        pads_changed(p);
    }
}

// ---- the 68000's bus, all but what the fast path takes ----
static __attribute__((noinline, section(".text.asks"))) u32 fm_68k(u32 a) { return a & 3 ? fm_echo() : fm_status_68k(now_mclk()); }
static u32 last_word(void);
// The 68000 gets here only while it has the Z80's bus (0xa11100). If not, writes are lost and reads give what is on its own bus.
static u32 z80_area_r(u32 a) {
    if (!md.z80_bus) return last_word() >> (a & 1 ? 0 : 8) & 0xff;
    cpu68k.cycles--; z80_sync(now_mclk()); a &= 0x7fff;
    if (a < 0x4000) return z80_ram[a & 0x1fff];
    if (a < 0x6000) return fm_68k(a);
    return 0xff;
}
#ifdef N64
#define POKE(a, v) do { if (z80_ram[a] != (u8)(v)) { z80_ram[a] = (v); if (z80_ram[(a) + 0x3000]) z80_poked(a); } } while (0)     // (the marks lie behind the RAM, see z80jit.c)
#else
#define POKE(a, v) (z80_ram[a] = (v))
#endif
void z80_area_w(u32 a, u32 v) {
    if (!md.z80_bus) return; if (!(a & 0x4000)) { cpu68k.cycles--; a &= 0x1fff; POKE(a, v); return; }      // it stands still: programs and samples are put there
    cpu68k.cycles--; z80_sync(now_mclk()); a &= 0x7fff;
    if (a < 0x6000) fm_write(now_mclk(), a & 3, v & 0xff);
    else if (a < 0x6100) set_bank(v);
    else if (a >= 0x7f00) { if (a & 0x10) psg_write(now_mclk(), v); else vdp_write(a & 0x1f, v * 0x101); }
}
u32 md_code(u32 pc) {           // a word of the program, without any traces
    pc &= 0xfffffe; if (pc >= 0xe00000) return md.ram[pc & 0xffff] << 8 | md.ram[(pc + 1) & 0xffff];
    const u8 *w = pc < 0x400000 ? md.win[pc >> 19] : 0; return w ? w[pc & 0x7ffff] << 8 | w[(pc & 0x7ffff) + 1] : 0xffff;
}
// the word behind the instruction that is at work, which the 68000 has fetched already
static __attribute__((noinline)) u32 last_word(void) {
    if (md.stepping == 2) return md.seen;       // a read done again by wait.c
#ifdef N64
    if (!md.stepping) return seen_word();
#endif
    return md_code(cpu68k.pc);
}
u32 bus_r8(u32 a) {
    a &= 0xffffff;
    if (a >= 0xe00000) { if (spy & 1) spy_ram(a, 0); return md.ram[a & 0xffff]; }
    if (md.sram_on && a - md.sram_start <= md.sram_end - md.sram_start) { spy_bad = 1; return md.sram[(a - md.sram_start) & 0xffff]; }
    if (a < 0x400000) { const u8 *w = md.win[a >> 19]; if (w) return w[a & 0x7ffff]; spy_bad = 1; return mdcart_r8(a); }
    if (spy) return spy_on(0, a, 0);
    if (a >= 0xc00000) { u32 v = vdp_read(a & 0x1e); return a & 1 ? v & 0xff : v >> 8; }
    if (a >= 0xa00000 && a < 0xa10000) return z80_area_r(a);
    if ((a & 0xffff00) == 0xa10000) return io_r(a);
    if ((a & 0xffff00) == 0xa11100) { z80_sync(now_mclk());
        // only one bit is driven; the others show the word fetched last (Double Dragon waits with tst.b, Onslaught looks at bit 9)
        u32 v = last_word(); return a & 1 ? v & 0xff : (v >> 8 & 0xfe) | !(md.z80_bus && !md.z80_reset); }
    return copy_r8(a);
}
#ifdef N64
#define BE16(p) (*(const u16 *)(p))
#else
#define BE16(p) ((p)[0] << 8 | (p)[1])
#endif
u32 bus_r16(u32 a) {
    a &= 0xfffffe;
    if (a >= 0xe00000) { if (spy & 1) spy_ram(a, 0), spy_ram(a + 1, 0); return BE16(md.ram + (a & 0xffff)); }
    if (a < 0x400000 && !(md.sram_on && a >= md.sram_start && a <= md.sram_end)) { const u8 *w = md.win[a >> 19]; if (w) return BE16(w + (a & 0x7ffff)); spy_bad = 1; return mdcart_r8(a) << 8 | mdcart_r8(a + 1); }
    if (spy && a >= 0x400000) return spy_on(2, a, 0);
    if (a >= 0xc00000) return vdp_read(a & 0x1f);
    if (a >= 0xa00000 && a < 0xa10000) return z80_area_r(a) * 0x101;
    if ((a & 0xffff00) == 0xa11100) return bus_r8(a) << 8 | (last_word() & 0xff);
    return bus_r8(a) << 8 | bus_r8(a + 1);
}
// Battery memory in the place of cartridge memory. Translated code reads the cartridge directly, so the bytes
// change places there; what they cover is kept, if there is something.
static u8 sram_heavy;
__attribute__((noinline, cold)) void sram_show(int on) {
    if ((on == md.sram_on && !sram_heavy) || md.sram_end <= md.sram_start) return;
    if (md.sram_start >= 0x400000 || !md.win[md.sram_start >> 19]) { md.sram_on = on; return; }
    // Some games let it in and out again for each byte (World Series Baseball 96), so nothing is moved at first.
    int w = md.sram_start >> 19; if (md.sram_light) { md.sram_light = 0; md_hide(md.sram_start, md.sram_end, 0); if (!on) { md.sram_on = 0; return; } }
    else if (on && !sram_heavy && w == (int)(md.sram_end >> 19) && md_hide(md.sram_start, md.sram_end, 1)) { md.sram_light = md.sram_on = 1; return; }
    const u8 *from = md.win[w] + (md.sram_start & 0x7ffff); u32 n = md.sram_end - md.sram_start + 1;
    for (u32 i = 0, k; i < n; i += k) {
        k = 4096 - ((md.sram_start + i) & 4095); if (k > n - i) k = n - i; u8 *at = md_rom_at(from + i);
        if (on) { if (md.covered) memcpy(md.covered + i, at, k); memcpy(at, md.sram + i, k); } else if (md.covered) memcpy(at, md.covered + i, k); else memset(at, 0xff, k);
    }
    md.sram_on = on;
}
// it stays longer: the bytes change places after all
__attribute__((noinline, cold)) void sram_settle(void) { sram_heavy = 1; sram_show(1); sram_heavy = 0; }
void bus_w8(u32 a, u32 v) {
    a &= 0xffffff;
    if (a >= 0xe00000) { a &= 0xffff; if (spy & 1) spy_ram(a, 1); md.ram[a] = v; return; }
    if (spy && a >= 0x400000) { spy_on(1, a, v); return; }
    if (a < 0x400000) { spy_bad = 1;  if (md.sram_on && a >= md.sram_start && a <= md.sram_end) { md.sram[(a - md.sram_start) & 0xffff] = v; md.sram_dirty = 1; if (md.win[a >> 19] && !md.sram_light) *md_rom_at(md.win[a >> 19] + (a & 0x7ffff)) = v; } else mdcart_w(a, v, 1); return; }
    if (md.sram_on && a >= md.sram_start && a <= md.sram_end) { md.sram[(a - md.sram_start) & 0xffff] = v; md.sram_dirty = 1; return; }
    if (a >= 0xc00000) { vdp_write(a & 0x1e, v * 0x101); return; }
    if (a >= 0xa00000 && a < 0xa10000) { z80_area_w(a, v); return; }
    if ((a & 0xffff00) == 0xa10000) { io_w(a, v); return; }
    if ((a & 0xffff00) == 0xa11100) { if (!(a & 1)) { z80_sync(now_mclk()); md.z80_bus = v & 1; } return; }
    if ((a & 0xffff00) == 0xa11200) {
        if (a & 1) return;
        z80_sync(now_mclk()); int r = !(v & 1); if (r && !md.z80_reset) { z80_reset(); fm_reset(now_mclk()); } md.z80_reset = r; return;
    }
    if (a == 0xa130f1) { if (md.sram) sram_show(v & 1); } else if (a > 0xa130f1 && a < 0xa13100 && a & 1) { mdcart_banks(a, v); bank_point(); if (cpu68k.cycles > 0) { md.held += cpu68k.cycles; cpu68k.cycles = 0; } }
    else copy_w8(a, v);
}
void bus_w16(u32 a, u32 v) {
    a &= 0xfffffe;
    if (a >= 0xe00000) { a &= 0xffff; if (spy & 1) spy_ram(a, 1), spy_ram(a + 1, 1); md.ram[a] = v >> 8; md.ram[a + 1] = v; return; }
    if (spy && a >= 0x400000) { spy_on(3, a, v); return; }
    if (a >= 0xc00000) { vdp_write(a & 0x1e, v); return; }
    if (a < 0x400000 && !md.sram_on && a >= 0x200000) { spy_bad = 1; mdcart_w(a, v, 2); return; }
    if (a < 0x400000) { bus_w8(a, v >> 8); bus_w8(a + 1, v & 0xff); return; }
    if (a >= 0xa00000 && a < 0xa10000) { z80_area_w(a, v >> 8); return; }
    if ((a & 0xffff00) == 0xa10000) { io_w(a, v & 0xff); return; }
    bus_w8(a, v >> 8); if ((a & 0xff9f00) == 0xa11000) bus_w8(a + 1, v & 0xff);      // A130xx and A150xx, a cartridge's own
}
// the video chip hears that an interrupt is taken, not which: it takes back the frame's one if both are there (Fatal Rewind)
void bus_irq_ack(int l) { if (vdp.vint && vdp.reg[1] & 0x20) vdp.vint = 0; else vdp.hint = 0; cpu68k.irq = vdp_irq(); }

// ---- the Z80's side ----
#ifdef N64
_Static_assert(__builtin_offsetof(md_t, z80_bank) == 100 && __builtin_offsetof(md_t, z80_t) == 88 && __builtin_offsetof(md_t, dma_until) == 92 && __builtin_offsetof(md_t, z80_bus) == 97 && __builtin_offsetof(md_t, z80_reset) == 98, "MD_BANK, MD_UNTIL, MD_STOP and MD_ZT in z80_entry.S");
#endif
u32 z80_read_ext(u32 a) {
    if (a >= 0x8000) { z80_bus_wait(); bank_point(); u32 p = md.z80_bank | (a & 0x7fff); return p < 0xe00000 ? bus_r8(p) : 0xff; }
    if (a < 0x6000) return a & 3 ? fm_echo() : fm_status(z80_now());
    return 0xff;
}
extern u32 cart_quiet;
void z80_write_ext(u32 a, u32 v) {
    if (a >= 0x8000) {
        z80_bus_wait(); u32 p = md.z80_bank | (a & 0x7fff); if ((p & 0xe700f8) == 0xc00010) { psg_write(z80_now(), v); return; }       // (the VDP would take the 68000's time: Space Harrier II)
        if (p >= 0xe00000) md.ram[p & 0xffff] = v; else if (p >= cart_quiet) bus_w8(p, v); return;       // (the cartridge's ROM: a sound program that has crashed writes there all the time)
    }
    if (a < 0x6000) { fm_write(z80_now(), a & 3, v); return; }
    if (a < 0x6100) { set_bank(v); return; }
    if (a >= 0x7f00) { z80_bus_wait(); if (a & 0x10) psg_write(z80_now(), v); }
}

// ---- running ----
static void set_clk(u32 c) { if (c != md.clk || !md.per_clk) { md.clk = c; md.per_clk = ((u64)1 << 44) / c + 1; } }
void md_init(const u8 *rom, u32 size, u8 *ram, u8 *vr, u8 *sram) {
    int n = md.npads, t = md.three, x = md.lockstep; memset(&md, 0, sizeof md); md.npads = n ? n : 2; md.three = t; md.lockstep = x; md.rom = rom; md.rom_size = (size + 0x7ffff) & ~0x7ffff; md.ram = ram; vram = vr; md.sram = sram; mdcart_init();
    set_clk(7280); md.lines = md.pal_tv ? 313 : 262;
}
static u32 carry;       // 68000 clocks the last frame ran over
void md_reset(void) {
    carry = 0; md.frames = 0; set_clk(7280); z80_rom_reads = 0; memset(md.pad_ctrl, 0, sizeof md.pad_ctrl); memset(md.pad_data, 0, sizeof md.pad_data); memset(md.pad_th, 1, sizeof md.pad_th); memset(md.pad_t, 0, sizeof md.pad_t); md.tap_n = 0; md.tap_state = 0x60; sram_show(0); mdcart_reset(); sram_show(md.sram_show0);
    memset(md.ram, 0, 65536); memset(z80_ram, 0, sizeof z80_ram); z80_flush(); z_bankp = 0; md.z80_bank = 0;
    md.z80_reset = 1; md.z80_bus = 0; md.z80_t = md.dma_until = 0; md.slice_end = md.held = 0; cpu68k.cycles = 0;
    memset(&z80, 0, sizeof z80); z80_reset(); vdp_reset(); snd_reset(); m68k_reset();
}
// A write that lets a waiting interrupt through: the 68000 runs one more instruction before it takes it, at the level seen
// before that instruction. Returns the time after it.
u32 md_late(u32 at, u32 end) {
    md.held = 0; md.slice_end = end; cpu68k.cycles = end - at; cpu68k.irq = 0;
    int l = md.irq_late, c = m68k_step(); cpu68k.cycles -= c; md.irq_late = 0;
    cpu68k.irq = l; if (m68k_take_irq()) cpu68k.cycles -= 56; else cpu68k.irq = vdp_irq();
    at = end - md.held - cpu68k.cycles; md.held = 0; cpu68k.cycles = 0; md.slice_end = at; return at;
}
// run the 68000 up to this time (its clocks since the frame's start)
static void run_to(u32 end) {
    for (;;) {
        u32 at = md.slice_end - md.held - cpu68k.cycles;
        if (at >= end) break;
        if (md.irq_late) { md_late(at, end); continue; }
        md.held = 0; md.slice_end = end;
        cpu68k.irq = vdp_irq();
        md_run68k(end - at);
        if (!md.held) break;                // else it stopped early: go on with what changed
        u32 stop = end - md.held - cpu68k.cycles;
        md.held = 0; cpu68k.cycles = 0; md.slice_end = stop;
        // a line interrupt may now come first
        if (vdp.reg[0] & 0x10) return;
    }
}
#define AT68(mclk) TO_68K(mclk)
static u32 pos68(void) { return md.slice_end - md.held - cpu68k.cycles; }
// the shown lines, broken where line interrupts fall; the N64 has its own (lines.c)
__attribute__((weak)) void md_lines(int h, u32 vb) {
    for (;;) {      // as the line counter steps to `next`, before that line is shown
        int next = vdp.hc_line + vdp.hc;
        while (next <= h && pos68() >= AT68(next * MCLK_LINE - (MCLK_LINE - X_COUNT))) { vdp.hint = 1; vdp.hc = vdp.reg[10]; vdp.hc_line = next + 1; next = vdp.hc_line + vdp.hc; }
        u32 to = vb;
        if (vdp.reg[0] & 0x10 && next <= h) { u32 t = AT68(next * MCLK_LINE - (MCLK_LINE - X_COUNT)); if (t < to) to = t; }
        if (pos68() >= vb) return;
        run_to(to);
    }
}
u8 md_look; __attribute__((weak)) void md_looks(int h, u32 vb) {} __attribute__((weak)) int jit_no_lines(void) { return 0; }
static __attribute__((noinline, cold)) void look(int h, u32 vb) {
    md_look = 0; md_lines(h, vb - 5000); u32 at = pos68(), end = vb;
    if (vdp.reg[0] & 0x10 && !jit_no_lines() && vdp.hc_line + vdp.hc <= h) { u32 t = AT68((vdp.hc_line + vdp.hc) * MCLK_LINE - (MCLK_LINE - X_COUNT)); if (t < end) end = t; }
    if (at >= end || md.irq_late) return;
    md.held = 0; md.slice_end = end; cpu68k.cycles = end - at; cpu68k.irq = vdp_irq(); md_looks(h, vb);
}
void md_frame(void) {
    vdp_frame_start();
    int h = frame->height; u32 vb = AT68(h * MCLK_LINE + X_VINT);
    md.slice_end = carry; md.held = 0; cpu68k.cycles = 0;
    if (md_look) look(h, vb);
    md_lines(h, vb);
    vdp_frame_end();
    z80_sync(h * MCLK_LINE);
    md_vblank();
    vdp.vint = 1; z80.irq = 1;
    z80_sync(h * MCLK_LINE + X_ZINT); z80.irq = 0;
    u32 all = AT68(LINES * MCLK_LINE);
    u32 l0 = AT68(LINES * MCLK_LINE - (MCLK_LINE - X_COUNT));         // the line counter steps to 0: the first count of the next frame
    while (pos68() < l0) run_to(l0);
    vdp.hc = vdp.reg[10]; vdp.hc_line = 0;
    if (!vdp.hc) { vdp.hint = 1; vdp.hc_line = 1; }
    while (pos68() < all) run_to(all);
    z80_sync(LINES * MCLK_LINE); if (own_ram) own_frame();
    md.z80_t -= LINES * MCLK_LINE; if ((s32)md.z80_t < 0) md.z80_t = 0;
    md.dma_until = md.dma_until > LINES * MCLK_LINE ? md.dma_until - LINES * MCLK_LINE : 0;
    carry = pos68() - all; vdp.dma_end = 0; md.frames++; if (md.sram_light) sram_settle();
    u32 lost = z80_rom_reads * 9 / 2; if (lost > 40000) lost = 40000; z80_rom_reads = 0; set_clk(7280 + (7280 * lost >> 17));
}

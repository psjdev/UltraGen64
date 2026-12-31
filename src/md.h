// The Mega Drive around the two processors.
#ifndef MD_H
#define MD_H
#include "m68k.h"

#define MCLK_LINE 3420
// Within a line, from where the horizontal counter is 0 (measured on Nuked-MD with tests/beam):
#define X_COUNT 2690        // the line counter steps on, line interrupts come
#define X_VINT 58           // the interrupt of the first line after the picture
#define X_ZINT (168 * 15)   // so long the Z80 hears of it: a program of 165 clocks for it runs twice on Nuked-MD, one of 169 once
#define X_BLANK 2905        // the status tells of the horizontal blank from here
#define X_BLANK_END 100     // to here in the next line
// Seven master clocks are one of the 68000's, but it loses 2 in 128 to the refreshing of the memory, and some to the
// Z80's reads of the cartridge: 4.5 each on average (measured in Nuked-MD). Those are spread over the next frame.
#define TO_MCLK(c) (((u32)(c) * md.clk) >> 10)
#define TO_68K(m) ((u32)((u64)((u32)(m) << 10) * md.per_clk >> 44))       // (m << 10) / clk, without the division
#define IRQ_CYCLES 56       // 44, and waiting for the 6800 clock that the interrupt's number comes with
#define LINES md.lines        // 262, or 313 in Europe
#define MAXH 240
#define MAXCHANGE 15000

// What the picture needs to know about one line, taken when the beam gets there.
// 16 bytes, read by the RSP: keep the order.
typedef struct {
    u16 hs_a, hs_b;     // plane pixel at the left edge of the screen
    u16 vs_a, vs_b;     // plane line (or, with LF_COLS, unused)
    u8  flags, pal;     // LF_*; which saved palette
    u8  win0, win1;     // window covers cells win0..win1-1
    u8  set, bg;        // which plane layout; backdrop colour number
    u16 cols;           // with LF_COLS: index of the 40 column scrolls
} line_t;
enum { LF_ON = 1, LF_H40 = 2, LF_SH = 4, LF_COLS = 8, LF_LEFT = 16 };
typedef struct { u16 nt_a, nt_b, nt_w; u8 wsh, hsh; u16 wmask, hmask; } planes_t;  // sizes in cells
typedef struct { s16 y, x; u8 w, h; u16 attr; u8 group; } spr_t;      // size in cells, screen coordinates
#define MAXSPR 240
#define MAXGROUP 16

typedef struct {
    line_t line[MAXH] __attribute__((aligned(16)));
    planes_t set[8]; int nsets, height, h40; u8 any_sh, any_win, all_on, any_on; int nspr, ngroups, ncols;     // (what each line asks for lies together: at the end, some of it shared cache places with vdp; any_win: some line has a window; all_on, any_on: the flags that all lines have, and that any has)
    // Double height: patterns have 16 lines, of which a picture shows every second one. Everything is noted as if
    // there were 2048 patterns of 8 lines, the lower lines of each pair being the second 1024: a plane's line has
    // that in bit 15, a sprite in bit 10 of its attributes. 2 more if it is the lower lines' picture.
    u8 interlace, one_bg;       // one_bg: the backdrop is the same colour number on all lines
    int field;          // which half of an interlaced picture: 0 not interlaced, 1 the upper lines, 2 the lower
    // the first palette as the Mega Drive keeps it, and the changes that make the ones after it, in order
    u16 pal0[64]; int npals, nchanges; u16 change[MAXCHANGE] __attribute__((aligned(16)));
    u16 cols[MAXH][40];
    spr_t spr[MAXSPR + 80];
    // the sprite list changes in the middle of some pictures: from which line to which each of them holds
    struct { s16 from, to; } group[MAXGROUP];
    // Where a stretch of lines begins that were noted at once: how many more of them follow it, all like it but for vs_a and
    // vs_b, which go up by 1. (Going from one stretch to the next, few of the lines need to be read.)
    u8 more[MAXH];
} frame_t;

typedef struct {
    u8  reg[32];
    u16 cram[64], vsram[40];
    u16 addr; u8 code, pending, odd;
    u8  vint, hint;                         // pending interrupts
    int hc, hc_line;                        // line interrupt counter, and the line it holds for
    u32 dma_end;                            // when a fill or copy is over, in master clocks
    u8  fill;                               // waits for the fill's data
    int line_done;                          // lines already noted in the frame
    u8  pal_dirty, set_dirty, line_dirty;
    int spr_done;                           // and to where with their sprites
    u32 satcache[80];                       // y, size and link as the chip keeps them
    int marked;                             // up to which line the marks of the sprites are looked up or read away, see marks()
    u8  marks, marks_asked;                 // the marks; those that this game asks for
} vdp_t;
extern vdp_t vdp;
extern u8 *vram;                            // 64 KB, big-endian words
// what changes in it while the picture is shown (mid.c)
extern u64 vram_dirty; extern u32 mid_t, mid_from, mid_early[64]; void mid_run(u32 t, u32 from, u32 len, u32 rate); void mid_begin(void), mid_drawn(void), vram_first(u32 a); u64 mid_all(void); int mid_any(void);
#define DIRTY(a) do { if ((long long)(vram_dirty << ((a) >> 10 & 63)) >= 0) vram_first(a); } while (0)
// Where the busiest data lies in the data cache (8 KB, each address has one place), see tools/order.sh. On the PC nothing.
#ifdef N64
#define PLACE(x) __attribute__((section(".bss.place." #x)))
#else
#define PLACE(x)
#endif
// A change of a colour in 16 bits, many games make thousands a picture: bit 15 on the first of each new palette, colour number, value
#define CHANGE(i, v) ((i) << 9 | ((v) >> 1 & 7) | ((v) >> 2 & 0x38) | ((v) >> 3 & 0x1c0))
#define CHANGE_NEW 0x8000
#define CHANGE_I(c) ((c) >> 9 & 63)
#define CHANGE_V(c) (((c) & 7) << 1 | ((c) & 0x38) << 2 | ((c) & 0x1c0) << 3)
// The 16 bytes at p, a line of the data cache, will be written, all of them: they needn't be read first.
#ifdef N64
#define CLAIM(p) asm volatile("cache 0x0d, 0(%0)" :: "r"(p) : "memory")
#else
#define CLAIM(p)
#endif
#define FRESH(p) do { if (!((uintptr_t)(p) & 15)) CLAIM(p); } while (0)      // the same for a pointer that goes up in smaller steps
extern frame_t *frame;                      // the one being noted

typedef struct {
    const u8 *rom; u32 rom_size; u8 *ram;
    const u8 *win[8];                       // where the cartridge's 512 KB pieces are, 0: not plain ROM (cart.c)
    u8 *sram; u32 sram_start, sram_end; u8 sram_on, sram_dirty, sram_show0, sram_light; u8 *covered; u32 save_bytes;
    int lines;
    u32 slice_end;                          // 68000 clocks since the frame's start
    s32 held;                               // clocks taken off a slice that had to end early
    u32 per_clk;                            // 2^44 / clk, rounded up
    u32 clk;                                // master clocks for 1024 of the 68000's
    u32 z80_t;                              // the Z80's time in master clocks
    u32 dma_until;                          // to when a copy has the 68000's bus
    u8  lockstep;                           // for comparing builds: no waits that only the interpreter can end on the clock
    u8  z80_bus, z80_reset, z80_int; u32 z80_bank;
    u16 pad[4]; u8 pad_ctrl[3], pad_data[3];
    int irq_late;       // the level of an interrupt that a write has just let through (md_late)
    u8 pad_th[4]; u32 pad_t[4], pad_low[2]; u8 npads, tap, tap_n, tap_state, tap_try, three, jcart_th, stepping; u16 seen;     // a multitap's position; three: pads with three buttons; stepping, seen: last_word() in md.c
    u32 frames;
    u8  pal_tv, home;                       // European; Japanese
} md_t;
extern md_t md;

enum { TAP_NONE, TAP_SEGA, TAP_EA, TAP_ASK };     // TAP_ASK: more than two pads, and the game hasn't said yet which adapter it knows
#define TAP_ON ((u8)(md.tap - 1) < 2)     // one is there
#define TAP_SURE 3         // md.tap_try: a pad has been read through it, or the cartridge has sockets of its own
void md_init(const u8 *rom, u32 size, u8 *ram, u8 *vram, u8 *sram);
void md_reset(void);
u32 md_late(u32 at, u32 end);
void md_frame(void);                        // one frame; calls md_vblank at its line 224
extern u8 md_look; void md_looks(int h, u32 vb);      // the host wants to see the 68000 once shortly before that
void md_vblank(void);                       // given by the host: the noted frame is complete
void md_run68k(s32 cycles);                 // given by the host: translator or interpreter

u8 *md_rom_at(const u8 *a);                // given by the host: where a byte of the cartridge can be changed, up to the end of its 4 KB
void md_window(int w, const u8 *at);        // given by the host: a piece of the cartridge changes places
u32  pad_lines(int k, int th);              // controller k's lines with TH as it is
void pad_edge(int k, int th);
int md_hide(u32 from, u32 to, int on);                 // so is this: a piece of the cartridge can only be reached by bus_r8 and the like, 0: it can't do that
void sram_show(int on); void sram_settle(void);
void mdcart_init(void); void mdcart_reset(void); void mdcart_banks(u32 a, u32 v); u32 mdcart_r8(u32 a); void mdcart_w(u32 a, u32 v, int n);
int copy_init(void); void copy_reset(void); u32 copy_r8(u32 a); void copy_w8(u32 a, u32 v);      // boards of unlicensed cartridges (copies.c)
extern u8 *own_ram; int own_init(void); void own_memory(const u8 *rom), own_reset(void), own_frame(void); u32 own_r8(u32 a), own_port_r(u32 a); const u8 *own_source(u32 a); void own_w(u32 a, u32 v, int n), own_port_w(u32 a, u32 v);      // a board with its own processor (svp.c)
void mdcart_small(u8 *rom, u32 size); u32  mdcart_end(const u8 *rom);               // last address by the header

u32  md_code(u32 pc);
typedef struct { u8 line, mask, first, count; u16 nt; } seen_t;       // a row of cells in the picture: from which line on, which cells. Plane A's come first, then B's, then the window's
#define SEEN_WIN 0x80       // in mask: 8 lines of the window
#define MAXSEEN (2 * MAXH + 40)
u64 mid_show(const frame_t *f, seen_t *seen, int n, const u8 *copy, int *cut, u32 (*news)(u32 nt, int c, int n, int mask)); const u8 *mid_old(int k, const u8 *copy); int mid_kept(int k); void mid_keep(void *to, const void *from);      // (the last one copies 1 KB)
u32  now_mclk(void);                        // 68000 time in this frame
void z80_sync(u32 mclk);

u32  vdp_read(u32 a);
u32  vdp_asks(u32 pc);
u32 vdp_wait(u32 mask, u32 ago);
void vdp_write(u32 a, u32 v);
void vdp_write32(u32 a, u32 v);            // a: data or control port
void vdp_reset(void);
void vdp_catch_up(int line);
void vdp_frame_start(void);
void vdp_frame_end(void);
int  vdp_irq(void);
u16  vdp_rgb555(u16 c, int shade);          // shade: 0 normal 1 shadow 2 highlight

// sound: writes are noted with their time, the chips run once per frame
#define SND_MAX 1088
extern u32 *fm_cmd; extern int fm_ncmd;     // see fm.h
extern s16 *fm_stream;                      // for each sample: the DAC's value, the PSG's
typedef struct { u32 *edge, *word; int nedge, nword; u32 start; } snd_lists_t; extern snd_lists_t snd_lists;     // what that is made from (sound.c); start: both values before the first sample
#define SND_END 0x7fff0000u
void snd_expand(int n);
void snd_reset(void);
void fm_write(u32 t, int port, u32 v), fm_reset(u32 t);    // (v: a byte)
u32  fm_status(u32 t), fm_status_68k(u32 t), fm_echo(void);
void psg_write(u32 t, u32 v);
int  snd_frame_end(void);                   // closes the frame; returns its number of samples
void snd_frame_next(int n);
void snd_stretch(s32 t);
// FM synthesis in C, the model for the RSP's
void fmref_reset(void);
void fmref_run(s16 *stereo, int n);
#endif

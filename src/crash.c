// The screen after a crash: what one photo of it has to tell. Which build, which game, which test and picture of the test
// game, what went wrong, where, and how the processor got there. The same goes to the debug log. A button leads on to
// libdragon's own pages.
//
// None of this runs before a crash, and it isn't in anyone's way: the linker puts it into a gap that is there anyhow
// (.crash, see tools/order.sh), and libdragon's two ways in are caught by the linker too (--wrap in the Makefile).
//
// A crash can come anywhere: in an interrupt, with floating point off, with a broken stack or heap. So: no waiting for
// interrupts, no floating point, no malloc. The picture goes where the game was, right under the stack. And a step in here that
// crashes itself comes back in at crash(), which goes on with the next one.
#include <libdragon.h>
#include <backtrace.h>
#include <stdarg.h>
#include "jit.h"
#include "z80.h"
#include "md.h"
#include "version.h"        // made by the Makefile

#define W 640
#define H 240
#define LEFT 32             // TVs hide the edges
#define VI(r) (((volatile u32 *)0xA4400000)[r])
#define MEMORY(p) ((u32)(p) >> 23 == 0x100 && !((u32)(p) & 3))        // can be read
#define CART(a) io_read(0x10200000 + (a))
enum { BLACK = 1, RED = 24 << 11 | 1, WHITE = 0xffff, YELLOW = 31 << 11 | 27 << 6 | 6 << 1 | 1, GREY = 22 << 11 | 23 << 6 | 24 << 1 | 1, GREEN = 14 << 11 | 30 << 6 | 16 << 1 | 1 };

extern u32 crash_sp, inthandler[], inthandler_end[], jit_x[], jit_frame[];
int __backtrace_from(void **to, int size, u32 *pc, u32 *sp, u32 *fp, u32 *exception_ra);
u32 crash_caller(u32 sp);
u32 jit_crash_pc(u32 at);      // the 68000's address that translated code is from; ~0: it isn't translated code
extern const zblock_t z_blk[]; extern int z_nblk; extern u32 *z_base, *z_end;       // z80jit.c's stretches
joypad_inputs_t joypad_read_n64_inputs(joypad_port_t port);      // works without interrupts
reg_block_t *__real___onSyscallException(reg_block_t *regs); void __real___onCriticalException(reg_block_t *regs);
typedef void (*page_t)(surface_t *, exception_t *, joypad_buttons_t *); extern page_t inspector_pages[16];

static struct crash {
    u32 r[32], pc, sr, cause, bad, was;     // was: where the registers were kept
    int code, part, frame, ncalls; u32 pictures, seconds, from, m68, z80, line;
    char game[36], what[100], call[7][72];
} *c;      // at the lower end of the stack's 64 KB
static volatile u8 step, quiet; static u32 bad_address;      // quiet: the log is being written, or was when it crashed again
static const char version[25] = VERSION;                      // (always as long, so that there is room for it)

// ---- what happened ----
static void look(reg_block_t *r, int code) {
    c = (struct crash *)(0x80000000 + get_memory_size() - 65536); memset(c, 0, sizeof *c); c->part = -1; c->bad = bad_address;
    for (int i = 0; i < 32; i++) c->r[i] = r->gpr[i];
    if (crash_sp) c->r[29] = crash_sp + (bad_address == crash_sp + 40 ? 576 : 0);      // (libdragon's handler has already taken its 576 bytes and failed at the first one)
    c->was = (u32)r; c->sr = r->sr; c->cause = r->cr; c->pc = r->epc + (r->cr >> 31 ? 4 : 0); c->code = code;
}
static const char *failed(u32 *with) {
    static const char *const other[] = { "BUS ERROR", "BUS ERROR", "SYSTEM CALL", "BREAKPOINT", "NOT AN INSTRUCTION", 0, "OVERFLOW", "TRAP" };      // 6 to 13
    int k = c->cause >> 2 & 31; *with = c->bad;
    if (crash_sp) { *with = c->r[29]; return "BROKEN STACK POINTER"; }
    if (!MEMORY(c->pc)) { *with = c->pc; return "JUMP TO NOWHERE"; }
    if (k == 2 || k == 4) return c->bad < 4096 ? "READ THROUGH A NULL POINTER" : k == 4 ? "READ AT AN ODD ADDRESS" : "READ FROM NOWHERE";
    if (k == 1 || k == 3 || k == 5) return c->bad < 4096 ? "WRITE THROUGH A NULL POINTER" : k == 1 ? "WRITE TO READ-ONLY MEMORY" : k == 5 ? "WRITE TO AN ODD ADDRESS" : "WRITE TO NOWHERE";
    u32 op = MEMORY(c->pc) ? *(u32 *)c->pc : 0; *with = op;
    if (k == 13 && (op >> 6 & 0x3ff) == 7) return "DIVISION BY ZERO";
    if (k == 11) return (c->cause >> 28 & 3) == 1 ? "FLOATING POINT WHILE IT IS OFF" : "COPROCESSOR THAT IS OFF";
    if (k == 15) return "FLOATING POINT ERROR";
    return k >= 6 && k <= 13 ? other[k - 6] : k == 24 ? "WOULD FREEZE A CONSOLE" : "UNKNOWN EXCEPTION";
}
static void explain(void) {
    u32 with; const char *s = failed(&with);
    if (!c->code) snprintf(c->what, sizeof c->what, "%s: %08lX", s, with);
    else if (c->code == 1) {
        // libdragon's assertf(): the message and what was asked for. The first line in case the message itself can't be read.
        const char *asked = (const char *)c->r[4], *text = (const char *)c->r[5]; va_list args = (va_list)c->r[6];
        snprintf(c->what, sizeof c->what, "FAILED: %s", asked); if (text) vsnprintf(c->what + 8, sizeof c->what - 8, text, args);
    } else snprintf(c->what, sizeof c->what, "C++ EXCEPTION: %s", (const char *)c->r[5]);
    for (char *p = c->what; *p; p++) if (*p == '\n') *p = ' ';
}
static u32 game_word(u32 a) { return MEMORY(md.rom) ? *(u32 *)(md.rom + a) : CART(a); }
static void machine(void) {
    c->seconds = get_ticks() / TICKS_PER_SECOND; c->pictures = md.frames; c->m68 = cpu68k.pc; c->z80 = z80.pc.w; c->line = vdp.line_done;
    if (MEMORY(jit_ram) && *(u32 *)jit_ram == 0x42454e43) c->part = jit_ram[5], c->frame = *(u16 *)(jit_ram + 6);      // the test game (bench/)
    for (int at = 0x150; at >= 0x120; at -= 0x30) {          // its name abroad, or if there is none in Japan, with single spaces
        int n = 0; for (int i = 0; i < 48; i++) { u8 k = game_word(at + (i & ~3)) >> (3 - (i & 3)) * 8; if (k < 32 || k > 126) k = ' '; if (k != ' ' || (n && c->game[n - 1] != ' ')) if (n < (int)sizeof c->game - 1) c->game[n++] = k; }
        while (n && c->game[n - 1] == ' ') n--; c->game[n] = 0; if (n) break;
    }
}
// who called whom, the latest first
static u32 z_crash_pc(u32 at) {      // where the stretch begins that it belongs to
    int o = -1; if (!z_base || at < (u32)z_base || at >= (u32)z_end) return ~0;
    for (int i = 0; i < z_nblk; i++) if ((u32)z_blk[i].code <= at && (o < 0 || z_blk[i].code > z_blk[o].code)) o = i;
    return o < 0 ? ~0u : z_blk[o].lo;
}
static u32 in_game(u32 a, const char **whose) { u32 v = jit_crash_pc(a); *whose = "68000"; if (v == ~0u) v = z_crash_pc(a), *whose = "Z80"; return v; }
static int over, unknown;
static void called(void *arg, backtrace_frame_t *f) {
    u32 at = (u32)arg; int n = strlen(f->func); if (f->func[0] == '?') { unknown = !f->is_inline; return; }
    if (c->ncalls >= 7 || over || (c->code && (!memcmp(f->func, "debug_assert", 12) || !memcmp(f->func, "__inspector", 11)))) return;
    if (c->ncalls && !memcmp(c->call[c->ncalls - 1], f->func, n) && c->call[c->ncalls - 1][n] == '+') return;       // (libdragon takes a function that was stopped for one that calls nothing, now and then, and then it comes twice)
    const char *file = strrchr(f->source_file, '/'); file = file ? file + 1 : f->source_file; char *s = c->call[c->ncalls++]; if (c->ncalls == 1) c->pc = at;
    snprintf(s, 72, f->source_line ? "%.42s+%lX %.18s:%d" : "%.50s+%lX", f->func, f->func_offset + (at - f->addr), file, f->source_line);
    if (!strcmp(f->func, "main")) over = 1;
}
static void name(u32 at) {
    u32 *p = (u32 *)at; backtrace_symbols_cb((void **)&p, 1, 0, called, (void *)at);
    // In the middle of a long function libdragon only finds the places where it calls something, so take the last one before this
    for (int i = 0; i < 1000 && unknown; i++) if (*--p >> 26 == 3 || (*p & 0xfc00003f) == 9) unknown = 0, backtrace_symbols_cb((void **)&p, 1, 0, called, (void *)at);
    if (unknown && c->ncalls < 7) snprintf(c->call[c->ncalls++], 72, "%08lX", at);
    unknown = 0;
}
static void calls(void) {
    void *at[32]; int i = 1; const char *whose; u32 v;
    // The way through assembly is a guess, and may end in another crash: the function itself is there by then
    // (not for recompiled code: there is nothing in there that libdragon could go by)
    int here = MEMORY(c->pc), n = 1; if (here && in_game(c->pc, &whose) != ~0u) i = 0, at[0] = (void *)c->pc, here = 2;
    if (here == 1) name(c->pc);
    if (here < 2) n = backtrace(at, 32);
    c->ncalls = over = 0;
    if (!here) {       // it jumped out of the emulator: ra still tells from where, if that was a call
        snprintf(c->call[c->ncalls++], 72, "%08lX, CALLED BY", c->pc); i = n = 0;
        // (address 0 is the cartridge, and running through a game's first words can change ra: then the stack knows)
        u32 ra = MEMORY(c->r[31]) ? c->r[31] : crash_caller(c->r[29]);
        if (MEMORY(ra)) at[0] = (void *)(ra - 8), n = __backtrace_from(at, 32, at[0], (u32 *)c->r[29], (u32 *)c->r[30], 0);
    } else if (here == 1) {
        while (i < n && !((u32 *)at[i - 1] >= inthandler && (u32 *)at[i - 1] < inthandler_end && (u32)at[i] == c->pc)) i++;
        if (i >= n) at[0] = (void *)c->pc, i = 0, n = 1;
    }
    for (; i < n && c->ncalls < 7 && MEMORY(at[i]) && !over; i++) {
        if ((v = in_game((u32)at[i], &whose)) != ~0u) { snprintf(c->call[c->ncalls++], 72, "%s CODE AT %06lX, RECOMPILED", whose, v); return; }      // (what called that is always the same)
        if ((u32 *)at[i] >= inthandler && (u32 *)at[i] < inthandler_end) snprintf(c->call[c->ncalls++], 72, "INTERRUPT OF:");
        else name((u32)at[i]);
    }
}
// Called from translated 68000 code? That has the frame in jit_entry.S as its stack, and the assembly in between notes the way back
// there; a backtrace can't follow it.
static void game_code(void) {
    const char *last = c->call[c->ncalls - 1]; u32 sp = c->r[29], v = jit_crash_pc(strstr(last, "_fault+") ? jit_x[7] : jit_x[8] - 8);      // (an access that failed on purpose notes its place itself)
    if (sp > (u32)jit_frame || sp < (u32)jit_frame - 16384 || v == ~0u || strstr(last, "RECOMPILED")) return;
    if (c->ncalls > 6) c->ncalls = 6; snprintf(c->call[c->ncalls++], 72, "LAST ACCESS BY 68000 CODE AT %06lX", v);
}

// ---- on the screen ----
static int text(surface_t *to, int x, int y, int sx, int sy, u16 color, const char *s) {
    u16 cell[64]; surface_t one = surface_make_linear(cell, FMT_RGBA16, 8, 8); u16 *fb = to->buffer; graphics_set_color(0xffffffff, 0x00010001);
    for (; *s && x + 8 * sx <= W; s++, x += 8 * sx) {
        graphics_draw_character(&one, 0, 0, *s);
        for (int v = 0; v < 8 * sy; v++) for (int u = 0; u < 8 * sx; u++) if (cell[v / sy * 8 + u / sx] == 0xffff) fb[(y + v) * W + x + u] = color;
    }
    return x;
}
static void page(surface_t *to, exception_t *ex, joypad_buttons_t *keys) {
    char b[80]; u16 *fb = to->buffer; int y = 12; (void)ex; (void)keys;
    for (int i = 0; i < W * H; i++) fb[i] = i < W * 31 ? RED : BLACK;
    snprintf(b, sizeof b, c->code ? "FAILED AT %08lX" : "CRASH AT %08lX", c->pc); text(to, LEFT, y, 4, 2, WHITE, b); y += 22;
    if (c->part >= 0) snprintf(b, sizeof b, "TEST %d FRAME %d", c->part + 1, c->frame); else snprintf(b, sizeof b, "FRAME %lu", c->pictures);
    text(to, LEFT, y, 4, 2, YELLOW, b); y += 19;
    text(to, LEFT, y, 2, 1, WHITE, c->game); y += 10;
    text(to, text(to, LEFT, y, 2, 1, WHITE, "ULTRAGEN64 "), y, 2, 1, WHITE, version); y += 13;
    const char *s = c->what; for (int k = 0; k < 3 && *s; k++) {     // in lines of 36, between words where that can be
        int n = strlen(s); if (n > 36) { n = 36; while (n > 20 && s[n] != ' ') n--; } memcpy(b, s, n); b[n] = 0; text(to, LEFT, y, 2, 1, YELLOW, b); y += 9; s += n; while (*s == ' ') s++;
    }
    y += 3; for (int i = 0; i < c->ncalls; i++, y += 9) text(to, LEFT, y, strlen(c->call[i]) > 36 ? 1 : 2, 1, i ? WHITE : GREEN, c->call[i]);
    y = H - 12 - 7 * 9;
    snprintf(b, sizeof b, "68000 %06lX Z80 %04lX LINE %lu FRAME %lu %lu S SR %08lX CAUSE %02lX", c->m68 & 0xffffff, c->z80, c->line, c->pictures, c->seconds, c->sr, c->cause >> 2 & 31); text(to, LEFT, y, 1, 1, WHITE, b); y += 9;
    static const char names[30][3] = { "at", "v0", "v1", "a0", "a1", "a2", "a3", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7", "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "t8", "t9", "gp", "sp", "fp", "ra", "va" };
    for (int i = 0; i < 30; i++) { snprintf(b, sizeof b, "%08lX", i == 29 ? c->bad : c->r[i < 25 ? i + 1 : i + 3]); text(to, text(to, LEFT + i % 6 * 97, y, 1, 1, GREY, names[i]) + 6, y, 1, 1, WHITE, b); if (i % 6 == 5) y += 9; }
    text(to, LEFT, y - 1, 1, 1, WHITE, "PLEASE TAKE A PHOTO OF THIS.   L OR R: MORE PAGES");
}
static void show(void) {
    surface_t s = surface_make_linear((u8 *)c - W * H * 2, FMT_RGBA16, W, H); page(&s, 0, 0); data_cache_hit_writeback_invalidate(s.buffer, W * H * 2);
    // Straight to the hardware: libdragon's functions leave it to the next interrupt. The timing stays as it is, if there is one.
    if (!(VI(0) & 3)) vi_init(), vi_reset();
    int pal = get_tv_type() == TV_PAL; VI(1) = PhysicalAddr(s.buffer); VI(2) = W; if (!VI(9)) VI(9) = pal ? 128 << 16 | 768 : 108 << 16 | 748; if (!VI(10)) VI(10) = pal ? 95 << 16 | 569 : 37 << 16 | 511;
    VI(12) = 1024; VI(13) = 1024; VI(6) |= 1; VI(0) = 0x3000 | 2 << 8 | 2;
}
void int_library(void);        // (irq.S)
static void wait_for_a_button(void) {
    int hit = 0; int_library(); for (u32 was = ~0;;) {      // and until it's let go: libdragon's pages would take it for the next one
        u32 now = 0; for (int i = 0; i < 4; i++) { joypad_buttons_t b = joypad_read_n64_inputs(i).btn; now |= b.l | b.r; }
        if (now & ~was) hit = 1; if (hit && !now) return; was = now; wait_ms(10);
    }
}

// ---- in the log ----
static void log_it(void) {
    debugf("\nCRASH %s: at %08lx, %s; %s, ", version, c->pc, c->what, c->game); if (c->part >= 0) debugf("test %d frame %d, ", c->part + 1, c->frame);
    debugf("picture %lu, %lu s; 68000 %06lx z80 %04lx line %lu; sr %08lx cause %08lx va %08lx\n", c->pictures, c->seconds, c->m68 & 0xffffff, c->z80, c->line, c->sr, c->cause, c->bad);
    for (int i = 0; i < 32; i++) debugf("%s%08lx%s", i & 7 ? "" : "CRASH r: ", c->r[i], (i & 7) == 7 ? "\n" : " ");
}
static void log_calls(void) { for (int i = 0; i < c->ncalls; i++) debugf("CRASH  %s\n", c->call[i]); debugf("CRASH end\n"); }

static void crash(reg_block_t *regs, int code) {
    if (step && !quiet) quiet = 1, debugf("CRASH: and another one at %08lx in step %d\n", regs->epc, step), quiet = 0;
    for (;;) switch (step++) {
        case 0: look(regs, code); break;
        case 1: explain(); break;
        case 2: machine(); break;
        case 3: show(); break;
        case 4: if (!quiet) quiet = 1, log_it(), quiet = 0; break;
        case 5: calls(); break;         // (this can take a second)
        case 6: game_code(); break;
        case 7: if (!quiet) quiet = 1, log_calls(), quiet = 0; break;
        case 8: show(); break;
        case 9: wait_for_a_button(); break;
        case 10: { int n = 0; while (n < 15 && inspector_pages[n]) n++; inspector_pages[n] = page; regs = (reg_block_t *)c->was; if (c->code) __real___onSyscallException(regs); else __real___onCriticalException(regs); } break;       // libdragon's pages, and this one with L
        case 11: show(); break;
        default: step = 12; wait_ms(100);
    }
}
void __wrap___onCriticalException(reg_block_t *regs) {
    if (!step) bad_address = C0_BADVADDR();
    crash(regs, 0);
}
reg_block_t *__wrap___onSyscallException(reg_block_t *regs) {
    u32 code = *(u32 *)regs->epc >> 6 & 0xfffff; if (code == 1 || code == 2) crash(regs, code);     // libdragon's assertf(), and C++
    return __real___onSyscallException(regs);
}

// Games wait for the next picture in loops: some ask for the controllers over and over, some call a routine that stops the
// Z80 and looks into its memory. When the 68000 comes back to a place with nothing changed, one turn is run by the
// interpreter with every access noted. If it ends just as it began, memory included, the turns up to the next event can
// only be the same, and just what the chips noticed of them is done, at its time.
#include <string.h>
#include "md.h"
#include "wait.h"
#include "z80.h"
#ifdef N64
#include "jit.h"
#define STEP() jit_interp_c()
#else
#define STEP() (cpu68k.cycles -= m68k_step())
#endif
u8 spy, spy_bad;            // 1: accesses are noted, 2: they are answered from the notes, 3: so is memory; something else than these was met
u32 (*wait_trace)[2]; int wait_steps;         // where to put each step's address and stack, for who looks for a place to watch
enum { WRITE = 1, WIDE = 2 }; enum { LIVE, PAD, STATUS };
static wait_t *W; static int at, limit; static s32 begun; static u32 ones, zeros;
static s32 open;            // the clocks left as an interrupt could last come in

// Line interrupts that do nothing but return: how many clocks are left at the n-th from here, if there are any. Each takes its
// clocks as the 68000 lets it in, and the waiting goes on.
s32 (*wait_int_at)(int n); int wait_ints;
int wait_changed;           // a turn came back to where it began, but has changed something in memory
static void step(void) {
    STEP(); if (cpu68k.imask >= 4 || cpu68k.cycles <= 0) return;
    if (wait_int_at && wait_int_at(wait_ints) >= cpu68k.cycles) cpu68k.cycles -= 76, begun -= 76, open -= 76, wait_ints++;
    if (open - cpu68k.cycles > W->shut) W->shut = open - cpu68k.cycles; open = cpu68k.cycles;
}
static u32 access(int kind, u32 a, u32 v) {
    if (kind & WRITE) { if (kind & WIDE) bus_w16(a, v); else bus_w8(a, v); return v; }
    return kind & WIDE ? bus_r16(a) : bus_r8(a);
}
// one of the turn's accesses once more
static u32 again(const struct wait_op *o) { md.stepping = 2; md.seen = o->kind & WIDE ? o->v : o->v * 0x101; u32 v = access(o->kind, o->a, o->v); md.stepping = 0; return v; }
// A controller that has been asked often shows the same each time: see pad_edge() in md.c. So does one whose TH line a whole
// turn leaves as it is (bit in calm), unless it is in the middle of telling that it has six buttons.
static int calm, asked; static u32 calm_t[2]; static u8 calm_th[2];
static void before_turn(void) { for (int p = 0; p < 2; p++) calm_t[p] = md.pad_t[p], calm_th[p] = md.pad_th[p]; }
static void after_turn(void) {
    calm = asked = 0; for (int p = 0; p < 2; p++) if (calm_t[p] != md.pad_t[p]) asked |= 1 << p; else if (calm_th[p] == md.pad_th[p] && md.pad_th[p] >> 1 != 2 && md.pad_th[p] >> 1 != 3) calm |= 1 << p;
}
// (what tap_ask() in md.c does nothing with, whatever was written before)
static int asks(int r, u32 v) {
    int drives = md.pad_ctrl[0] & 0x20;
    return r == 1 ? !drives && v & 0x40 && ((v & 0x2f) == 0x20 || md.tap_try == 1) : r == 4 ? drives || v & 0x20 : r > 4;
}
static int is_still(const struct wait_op *o) {
    int r = o->a >> 1 & 15, p = r >= 1 && r <= 3 ? r - 1 : r >= 4 && r <= 6 ? r - 4 : -1;
    if (p < 0) return 1; if (TAP_ON || (md.tap && o->kind & WRITE && asks(r, o->v))) return 0;
    if (p < 2 && (md.pad_low[p] || (p < md.npads && !md.three && md.pad_th[p] >> 1 < 4 && !(calm >> p & 1)))) return 0;
    return !(o->kind & WRITE && r >= 4) || (md.pad_ctrl[p] == (o->v & 0xff) && (o->v & 0x40 || !(md.pad_ctrl[p] & ~md.pad_data[p] & 0x40)));
}
// is there room for that many bytes more, and for what one instruction can write to memory?
static int room(int n) { return W->nops * 12 + W->nlog * 4 + 64 * 4 + n <= WAIT_AREA; }
u32 spy_on(int kind, u32 a, u32 v) {
    if (spy == 2) { struct wait_op *o = &W->op[at++]; if (at == limit) spy = 0; cpu68k.cycles -= o->cost; return o->v; }
    if (spy == 3) {
        struct wait_op *o = &W->op[at++]; if (at > W->nops || o->kind != kind || o->a != a) { spy_bad = 1; return 0; }
        int sh = kind & WIDE || a & 1 ? 0 : 8; cpu68k.cycles -= o->cost; return o->sort == STATUS ? (o->v | (ones >> sh & (kind & WIDE ? 0xffff : 0xff))) & ~(zeros >> sh) : o->v;
    }
    int status = !(kind & WRITE) && (a & 0xfffffc) == 0xc00004, z80 = a >= 0xa00000 && a < 0xa10000, pad = a >> 8 == 0xa100, ok = status ? 1 : z80 ? (a & 0x7fff) < 0x2000 || (!(kind & WRITE) && (a & 0x7fff) - 0x4000 < 0x2000) : (pad && a < 0xa10020) || a >> 8 == 0xa111;
    if (!ok || W->nops == WAIT_OPS || begun - cpu68k.cycles > 8000 || !room(12)) spy_bad = 1;
    s32 c = cpu68k.cycles; spy = 0; v = access(kind, a, v); spy = 1;
    if (!spy_bad) { struct wait_op *o = &W->op[W->nops++]; o->kind = kind; o->sort = status ? STATUS : pad ? PAD : LIVE; o->a = a; o->v = v; o->at = begun - c; o->in = begun - open; o->cost = c - cpu68k.cycles; }
    return v;
}
// what each byte of memory was when the turn first met it
void spy_ram(u32 a, int set) {
    a &= 0xffff; for (int k = 0; k < W->nlog; k++) if (WAIT_LOG(W, k).a == a) return;
    if (spy == 3 || !room(4)) spy_bad = 1;
    if (W->nops * 12 + W->nlog * 4 + 4 <= WAIT_AREA) WAIT_LOG(W, W->nlog).a = a, WAIT_LOG(W, W->nlog).set = set, WAIT_LOG(W, W->nlog++).was = md.ram[a];
}
// Later on: is what it reads the same? What it only writes may be something else (an interrupt has used the stack below its own
// place); the turn would write it again.
static int same_input(void);
int wait_input(wait_t *w) { W = w; return same_input(); }
static int same_input(void) { for (int k = 0; k < W->nlog; k++) if (!WAIT_LOG(W, k).set && md.ram[WAIT_LOG(W, k).a] != WAIT_LOG(W, k).was) return 0; return 1; }
static void write_again(void) { for (int k = 0; k < W->nlog; k++) if (WAIT_LOG(W, k).set) md.ram[WAIT_LOG(W, k).a] = WAIT_LOG(W, k).was; }
static int same_memory(void) { for (int k = 0; k < W->nlog; k++) if (md.ram[WAIT_LOG(W, k).a] != WAIT_LOG(W, k).was) return 0; return 1; }
static int same_state(void) { return !memcmp(W->r, cpu68k.r, sizeof W->r) && W->othersp == cpu68k.othersp && !((W->sr ^ m68k_sr()) & ~W->dead); }
// The registers that the instruction at pc could have to do with, rather too many than too few. An interrupt that counts lines in
// a register of its own doesn't change what the loop does.
static __attribute__((noinline)) u32 regs_of(u32 pc) {
    u32 op = md_code(pc), top = op >> 12, mode = op >> 3 & 7, to = op >> 6 & 7, m = 0x101u << (op >> 9 & 7) | 0x101u << (op & 7);
    if (top == 6) return 0;                                                // a branch
    if (top < 5) {      // (here the lower half always says what it works on, the upper one often is no register)
        m = mode == 7 ? 0 : (mode ? 0x100u : 1u) << (op & 7);
        if (top && top < 4) m |= to == 7 ? 0 : (to ? 0x100u : 1u) << (op >> 9 & 7); else if (op & 0x100) m |= 0x101u << (op >> 9 & 7);
    }
    if ((op & 0xfb80) == 0x4880 && mode) return 0xffff;                    // MOVEM
    if (mode == 6 || (op & 63) == 0x3b || (top && top < 4 && to == 6)) for (int k = 1; k < 5; k++) m |= 1u << (md_code(pc + k * 2) >> 12);     // an index
    return m;
}
int wait_regs(const wait_t *w) { u32 m = w->regs; for (int k = 0; m; k++, m >>= 1) if (m & 1 && w->r[k] != cpu68k.r[k]) return 0; return 1; }
// what the controllers noticed of a turn. (They were asked in all the turns before as well, so not too much time has passed)
static void quiet(s32 from, int n) {
    cpu68k.cycles = from; u32 t = md.frames * (u32)(LINES * MCLK_LINE) + now_mclk(); for (int p = 0; p < 2; p++) if (asked >> p & 1 && md.pad_th[p] >> 1 == 4) md.pad_t[p] = t;
    for (int k = 0; k < n; k++) if (W->op[k].sort) { cpu68k.cycles = from - W->op[k].at; again(&W->op[k]); }
}

static int hands_of(wait_t *w);
// does a turn go the same way if the status has other bits set, or not set? (it isn't done, only tried)
static int try(u32 set, u32 clear) {
    m68k_t was = cpu68k; ones = set; zeros = clear; at = 0; spy_bad = 0; spy = 3; int n = wait_steps, nlog = W->nlog;
    while (n-- && !spy_bad && !md.held) STEP();
    spy = 0; int ok = !spy_bad && cpu68k.pc == W->pc && at == W->nops && was.cycles - cpu68k.cycles == W->len && same_state() && same_memory();
    for (int k = 0; k < W->nlog; k++) md.ram[WAIT_LOG(W, k).a] = WAIT_LOG(W, k).was;
    W->nlog = nlog; cpu68k = was; return ok;
}
// one turn: runs the interpreter, and fills W; as wait_skip()
static __attribute__((noinline)) int note(void) {
    W->pc = cpu68k.pc; memcpy(W->r, cpu68k.r, sizeof W->r); W->othersp = cpu68k.othersp; W->sr = m68k_sr(); W->mask = cpu68k.imask;
    begun = cpu68k.cycles; W->len = W->nops = W->nlog = 0; wait_changed = 0; W->shut = 0; open = begun; u32 regs = 0x8000; spy_bad = 0; spy = 1; int ram = 0, back = 0; before_turn();
    for (int k = 0; ; k++) {
        if (k == WAIT_STEPS) { spy = 0; return 0; }
        if (wait_trace) wait_trace[k][0] = cpu68k.pc, wait_trace[k][1] = cpu68k.r[15]; wait_steps = k + 1; u32 from = cpu68k.pc;
        regs |= regs_of(cpu68k.pc); step(); if (cpu68k.imask < W->mask) W->mask = cpu68k.imask;
        if (from >> 23 & 1 && !spy_bad) {       // a loop in memory: its code belongs to what has to be the same
            u32 n = cpu68k.pc - from; if (n > 10) n = 6; if (room(n * 4)) while (n--) spy_ram(from + n, 0); else ram = 1;
        }
        if (spy_bad || cpu68k.cycles <= 0 || md.held || cpu68k.stopped || cpu68k.irq > cpu68k.imask) { spy = 0; return spy_bad ? 0 : -1; }
        if (cpu68k.pc == W->pc) {
            if (same_state()) break;
            if (++back > 12) { spy = 0; return 0; }
            // the first time around only the way in was another one (the flags that an interrupt or the code before left)
            if (back == 1) { memcpy(W->r, cpu68k.r, sizeof W->r); W->othersp = cpu68k.othersp; W->sr = m68k_sr(); W->mask = cpu68k.imask; begun = cpu68k.cycles; W->nops = W->nlog = W->shut = 0; regs = 0x8000; ram = 0; k = -1; before_turn(); }
        }
    }
    spy = 0; after_turn(); s32 len = begun - cpu68k.cycles; if (len > 8000 || (wait_changed = !same_memory())) return 0;
    W->len = len; W->regs = regs; W->once = ram; W->bits = 0; W->hands = hands_of(W);
    for (int k = 0; k < W->nops; k++) if (W->op[k].sort == STATUS) {
        if (cpu68k.cycles <= len) { W->once = 1; return 1; }
        W->bits = try(0xfff7, 0) && try(0, 0xfff7) ? 8 : try(0xfff5, 0) && try(0, 0xfff5) ? 10 : 0; if (!W->bits) { W->len = 0; return 0; } break;
    }
    return 1;
}
// Loops that take the Z80's bus, look into its memory and give the bus back, over and over: each access as in md.c, but only what
// matters of it. Returns the clocks left when a turn has begun that brings something new, or when the last one that fits is over.
enum { TAKE = 1, GIVE, ASK, LOOK };
static int hands_of(wait_t *w) {
    if (md.z80_reset) return 0; int pads = 0, live = 0;
    for (int k = 0; k < w->nops; k++) {
        struct wait_op *o = &w->op[k]; u32 a = o->a;
        if (o->sort == PAD) { pads = 1; continue; } live = 1;
        if ((a & 0xffff00) == 0xa11100) o->z = !(o->kind & WRITE) ? ASK : a & 1 ? 0 : (o->kind & WIDE ? o->v >> 8 : o->v) & 1 ? TAKE : GIVE;
        else o->z = a >= 0xa00000 && a < 0xa10000 && !(o->kind & WRITE) && (a & 0x7fff) < 0x4000 ? LOOK : 0;
        if (!o->z || (u16)o->cost > 255 || o->at > 0x7fff) return 0;
    }
    return !live ? 0 : pads ? 2 : 1;       // 2: the controllers are asked too, which the Z80 doesn't notice
}
static int met;             // the access that brought it, -1: none
static s32 int_next, spare; // when the next line interrupt comes (wait_int_at); the clocks that they can take from one turn
static inline s32 let_in(s32 left, int at) { while (int_next >= left - at) left -= 76, int_next = wait_int_at(++wait_ints); return left; }
static s32 later_by(s32 left, s32 len, s32 n) {
    if (!wait_int_at) return left - n * len;
    while (n-- > 0 && left > len + spare) left = let_in(left, len) - len;
    return left;
}
static __attribute__((noinline)) s32 turns(wait_t *w, s32 left) {
    s32 len = w->len, base = md.slice_end - md.held; u8 bus = md.z80_bus; met = -1; int n = 0;
    struct { s16 at, in; u8 z, cost; u16 a; u8 v, k; } ops[WAIT_OPS], *end;       // (close together: the Z80 needs the data cache too)
    for (int k = 0; k < w->nops; k++) { struct wait_op *o = &w->op[k]; if (o->sort) continue; ops[n].at = o->at; ops[n].in = o->in; ops[n].z = o->z; ops[n].cost = o->cost; ops[n].a = o->a & 0x1fff; ops[n].v = o->v & 0xff; ops[n++].k = k; }
    end = ops + n;
    for (; left > len + spare; left = later_by(left, len, 1))
        for (typeof(&ops[0]) o = ops; o < end; o++) {
            left = let_in(left, o->in); s32 at = left - o->at, c = o->z == LOOK ? at - 1 : at, cost = at - c;
            if (!bus) {
                cpu68k.cycles = c; z80_sync(TO_MCLK(base - c)); cost = at - cpu68k.cycles; if (o->z == TAKE) bus = md.z80_bus = 1;
            } else if (o->z == GIVE) {      // it stood still, and its clock is put right as it goes on
                u32 t = TO_MCLK(base - c); if (t > md.z80_t) md.z80_t = t; bus = md.z80_bus = 0;
            }
            if (cost != o->cost || (o->z == LOOK && z80_ram[o->a] != o->v)) {
                struct wait_op *p = &w->op[met = o->k]; if (o->z == LOOK) p->v = z80_ram[o->a] * (p->kind & WIDE ? 0x101 : 1);
                p->cost = cost; return left;
            }
        }
    return left;
}
// 1: up to the next event nothing more can happen here; 0: it isn't such a loop; -1: the clocks ran out first
int wait_skip(wait_t *w) {
    if (cpu68k.irq > cpu68k.imask || cpu68k.stopped || cpu68k.trace || md.held || md.irq_late) return -1;
    W = w; int full = w->len && !w->once && w->pc == cpu68k.pc && cpu68k.irq <= w->mask && wait_regs(w) && w->othersp == cpu68k.othersp && !((w->sr ^ m68k_sr()) & ~w->dead) && same_input();     // else it is noted anew
    if (!full) { int v = note(); if (v <= 0) return v; }
    if (wait_int_at && w->shut > 480) return 0;        // (two could come as one)
    int_next = wait_int_at ? wait_int_at(wait_ints) : -1 << 30;
    s32 left = cpu68k.cycles, len = w->len; spare = wait_int_at ? (len / 400 + 1) * 76 : 0; int live = 0; if (full) calm = asked = 0; for (int k = 0; k < w->nops; k++) live |= w->op[k].sort == LIVE;
    if (full && left > len + spare) write_again();
    if (w->hands == 1) {
        left = turns(w, left); cpu68k.cycles = left; if (met < 0) return 1;
        w->len = 0; limit = met + 1; at = 0; spy = 2; while (spy) step(); return 1;
    }
    for (; left > len + spare; left = later_by(left, len, 1)) {
        // a turn in full, until the controllers have been asked often enough
        if (w->bits && live) full = 1;
        if (!full) for (int k = 0; k < w->nops; k++) if (w->op[k].sort == PAD && !is_still(&w->op[k])) full = 1;
        if (!full && w->hands) {
            s32 from = left; left = turns(w, left); if (left != from) quiet(left + len, w->nops); if (met >= 0) quiet(left, met);
            cpu68k.cycles = left; if (met < 0) return 1;
            w->len = 0; limit = met + 1; at = 0; spy = 2; while (spy) step(); return 1;
        }
        if (!full && !live) {
            s32 n = (left - 1) / len; if (!w->bits) { left = later_by(left, len, n); if (left > len + spare) left = later_by(left, len, (left - 1) / len); break; }
            // (what the status was when the turn before read it holds from there)
            s32 ago = len; for (int k = 0; k < w->nops; k++) if (w->op[k].sort == STATUS) { ago = len - w->op[k].at; break; }
            cpu68k.cycles = left + ago; s32 m = ((s32)TO_68K(vdp_wait(w->bits, 0)) - ago) / len - 1; if (m < n) n = m; if (n > 0) { left = later_by(left, len, n); if (left <= len + spare) break; }
            full = 1;
        }
        if (full) before_turn();
        for (int k = 0; k < w->nops; k++) {
            struct wait_op *o = &w->op[k]; if (o->sort && !full) continue; left = let_in(left, o->in);
            cpu68k.cycles = left - o->at; u32 v = again(o); s32 cost = left - o->at - cpu68k.cycles;
            u32 look = o->sort == STATUS ? o->kind & WIDE || o->a & 1 ? w->bits : 0 : ~0u;
            if (!((v ^ o->v) & look) && cost == o->cost) continue;
            // something new: this turn is done up to here with what was already answered
            if (!full) quiet(left + len, w->nops), quiet(left, k);
            o->v = v; o->cost = cost; w->len = 0; cpu68k.cycles = left; limit = k + 1; at = 0; spy = 2; while (spy) step();
            return 1;
        }
        if (full) after_turn(); full = 0;
    }
    if (!full) quiet(left + len, w->nops); cpu68k.cycles = left; return 1;
}

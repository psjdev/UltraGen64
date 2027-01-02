// Translates 68000 code into VR4300 code, a stretch at a time.
//
// - All 16 68000 registers live in VR4300 registers (see jit_entry.S).
// - 68000 addresses are used as they are: the TLB maps ROM and work RAM at the addresses the
//   68000 knows, so a memory access is one or two instructions. Everything else has no
//   mapping; the first access from a place traps, and that place is rewritten as a call.
// - Flags are only worked out where something can read them.
#include <string.h>
#include <malloc.h>
#include <rdk.h>
#include "jit.h"
#include "md.h"
#include "wait.h"

enum { FC = 5, FV = 6, FX = 7, FN = 24, FZ = 25, SP_ = 29, CYC = 30, RA = 31 };
// (A row of instructions that each write the low part of the same data register: only the last one puts it there, until then it is in RA.
// lazy_in, lazy_out: that register, as an instruction finds it and as it leaves it; see lazy())
static u8 dr_at[8] = { 16, 17, 18, 19, 20, 21, 22, 23 }; static int lazy_in = -1, lazy_out = -1;
#define DR(n) dr_at[n]
#define REAL(n) (16 + (n))
#define AR(n) (8 + (n))
#define XR(n) ((n) < 8 ? DR(n) : AR((n) - 8))
enum { fC = 1, fV = 2, fZ = 4, fN = 8, fX = 16, fALL = 31, fNZVC = 15 };

#define CTX_PC   (32 + 0x54)
#define CTX_CYC  (32 + 0x58)
#define X_ADDR   (32 + 0x80)
#define X_VAL    (32 + 0x84)
#define X_RA     (32 + 0x88)

extern void jit_enter(void *code); extern void jit_idle(void);
extern void jit_divu(void), jit_divs(void), jit_div0(void), jit_setccr(void), jit_rte(void), jit_setsr(void), jit_user(void), jit_getsr(void);
extern void jit_leave(void), jit_leave_nopc(void), jit_link(void), jit_jump(void), jit_ask_odd(void), jit_moved(void), jit_interp(void);
extern void jit_s_lb(void), jit_s_lbu(void), jit_s_lh(void), jit_s_lhu(void), jit_s_lw(void);
extern void jit_s_sb(void), jit_s_sh(void), jit_s_sw(void);
extern u8 jit_vec_tlb[], jit_vec_tlb_end[], jit_vec_gen[], jit_vec_gen_end[], jit_vec_page[], jit_vec_page_end[], jit_vec_gen_page[], jit_vec_gen_page_end[];

u32 jit_code_lo, jit_code_hi;
// A stretch begins with one instruction that traps unless enough clocks are left (jit_trap). The word in front of it says where it goes
// on then: the 68000's address with bit 0 set, or code, mostly the kind that can stop anywhere. Where that word is run too it is an
// instruction that does nothing and holds the address: SLTI, SLTIU, ANDI or ORI of register 0 (XORI: with FF on top; anything else there is left out, as the bus does).
extern void jit_short(void);
#define HEAD(first) (1u << 26 | CYC << 21 | 10 << 16 | (first))      // TLTI
static inline u32 carry(u32 pc) { u32 v = pc >> 1 & 0x7fffff; return (pc >> 22 == 0x3ff ? 14 : 10 + (v >> 21)) << 26 | (v >> 16 & 31) << 21 | (v & 0xffff); }
#define IS_HEAD(w) ((w) >> 16 == HEAD(0) >> 16)
#define OLD_HEAD 0x34           // TEQ of nothing: always
static struct { u32 *at, to; } new_ways[256];           // where the newest exits go, by place: see way_of().
#define NEW_WAY(p) new_ways[(u32)(p) >> 2 & 255]
static void ways_gone(void) { memset(new_ways, 0, sizeof new_ways); }
struct jit_ent jit_table[0x4000] PLACE(table) __attribute__((aligned(16)));
typedef struct block {
    u32 pc; union { void *code; u32 *start; }; struct block *next, *more; u32 mark : 24, ways : 8;
    u32 len : 11, used : 1, first : 16, redo : 1, idle : 1, through : 1, gone : 1; u32 *miss; u16 *src;       // from work RAM: the next one from the same place, where it goes if the source is another, its source
} block_t;
#define END_OF_MARKS(b) ((int)((b)[1].mark - (b)->ways))       // (behind them: where its exits go, see way_out)
#define HASH 4096
static block_t *hash[HASH], *blocks; static int nblocks;
void *jit_leave_stale_entry(void);
static u32 *code_base, *cp, *thunk_lo, *code_end;   // blocks grow up, rewritten accesses down
// The buffer for translated code is used in rounds, a part at a time, and when all are full, the oldest is cleared for new
// code. Each has its own piece of blocks[] and of marks[]; what lies in one never needs anything from an older one without
// that being known: see clear_part().
#define PARTS 9
static struct part { u32 *base, *end; int first, n, marks0, marks, walked[2]; u32 *lcp[2], *thunk_lo, *side_thunks; block_t *last[2]; struct links *links; u32 age; } parts[PARTS]; static int nparts, here, front, around, behind;      // (front: the one emptied last; here may be an older one, see take_room)
 static u32 part_size, *spare_thunks;
#define PART_OF(a) (((u32)(a) - (u32)code_base) / part_size)
#define IN_PART(a, p) ((u32)(a) - (u32)parts[p].base < part_size)
const u8 *jit_rom; u8 *jit_ram;
#define win jit_win
const u8 *win[8]; static u16 win_blocks[8]; static u8 changed;     // the cartridge's 512 KB pieces, and what was translated from them
#define rom jit_rom
#define ram jit_ram
int jit_max_insns = 48;
u32 jit_blocks, jit_flushes, jit_faults, jit_steps;
int jit_step_ops[16];

static int step68k(void) { md.stepping = 1; int c = m68k_step(); md.stepping = 0; return c; }      // (see last_word() in md.c)

// ---- slow path, value types ----
u32 jit_c_lb(u32 a) { return (s8)bus_r8(a); }
u32 jit_c_lh(u32 a) { return (s16)bus_r16(a); }
u32 jit_c_lw(u32 a) { u32 h = bus_r16(a) << 16; return h | bus_r16(a + 2); }
void z80_area_w(u32 a, u32 v);
void jit_c_sb(u32 a, u32 v) { if ((a & 0xff0000) == 0xa00000) z80_area_w(a & 0xffffff, v & 0xff); else bus_w8(a, v & 0xff); }
void jit_c_sh(u32 a, u32 v) { if ((a & 0xffffe0) == 0xc00000) vdp_write(a & 0x1e, v & 0xffff); else bus_w16(a, v & 0xffff); }
void jit_c_sw(u32 a, u32 v) { if ((a & 0xfffff8) == 0xc00000) { vdp_write32(a, v); return; } bus_w16(a, v >> 16); bus_w16(a + 2, v & 0xffff); }

// ---- emitting ----
static u32 *last_mem;       // a memory access whose next word must stay movable
#include "mips.h"
#define RARE __attribute__((noinline, cold))       // hardly ever runs: kept out of the busy functions, small
static void fence(void) { if (last_mem == cp - 1) nop(); }    // before a branch or a label
// ---- looking at an instruction ----
typedef struct { u32 pc; union { struct { u16 op; u8 len, sets, uses, kind, cyc, dyn; }; u32 known[2]; }; u8 need, vary; } ins_t;      // known: see looked
enum { K_NORMAL, K_COND, K_END, K_STEP, K_STEPEND };    // STEP: by the interpreter
enum { DIV_MOST = 176 };

// Program words come from the same 512 KB most of the time.
static const u8 *near_at; static u32 near_win = ~0;
static __attribute__((noinline)) u32 code16_far(u32 pc) {
    pc &= 0xffffff;
    if (pc < 0x400000 && win[pc >> 19]) { near_win = pc >> 19; near_at = win[pc >> 19]; return *(u16 *)(near_at + (pc & 0x7ffff)); }
    if (pc >= 0xe00000) return *(u16 *)(ram + (pc & 0xffff));
    return bus_r16(pc);
}
static inline u16 code16(u32 pc) {
    if ((pc >> 19 & 31) == near_win) return *(u16 *)(near_at + (pc & 0x7ffff));
    return code16_far(pc);
}
u32 jit_fetch(u32 pc) { return code16(pc); }
static u32 code32(u32 pc) { return (u32)code16(pc) << 16 | code16(pc + 2); }
static int ea_len(int ea, int sz) {
    int m = ea >> 3 & 7;
    if (m < 5) return 0;
    if (m < 7) return 2;
    switch (ea & 7) { case 1: return 4; case 4: return sz == 2 ? 4 : 2; default: return 2; }
}
static int legal_ea(int ea) { return (ea & 63) <= 0x3c; }
static const u8 cc_uses[16] = { 0, 0, fC|fZ, fC|fZ, fC, fC, fZ, fZ, fV, fV, fN, fN, fN|fV, fN|fV, fN|fV|fZ, fN|fV|fZ };
#define EAC(ea, sz) m68k_ea_cycles(ea, sz)

static void look_new(u32 pc, ins_t *i) {
    u16 op = code16(pc); int ea = op & 63, m = ea >> 3, n = ea & 7, sz = op >> 6 & 3, rx = op >> 9 & 7, r = op >> 12;
    i->pc = pc; i->op = op; i->len = 2; i->sets = 0; i->uses = 0; i->kind = K_NORMAL; i->cyc = 4; i->dyn = 0; i->vary = 0;
    #define STEP(l) do { i->kind = K_STEP; i->len = (l); i->uses = fALL; i->sets = fALL; i->cyc = 0; return; } while (0)
    #define STEPEND() do { i->kind = K_STEPEND; i->uses = fALL; i->cyc = 0; return; } while (0)
    if (!legal_ea(ea) && r != 6 && r != 7 && r != 14 && r != 4) STEPEND();
    if (op == 0x839 ? vdp_asks(pc + 8) : ((op & 0xf1ff) == 0x3039 || (op & 0xf1ff) == 0x1039) && vdp_asks(pc + 6)) STEP(op == 0x839 ? 8 : 6);       // the sprites' marks
    switch (r) {
    case 0:
        if (op & 0x100) {
            if (m == 1) { i->len = 4; i->cyc = sz & 1 ? 24 : 16; return; }      // MOVEP
            i->len = 2 + ea_len(ea, 0); i->sets = fZ; i->cyc = m == 0 ? (sz == 2 ? 8 : 6) : ea == 0x3c ? 10 : (sz ? 8 : 4) + EAC(ea, 0); i->dyn = m == 0 && sz ? 2 : 0; return;
        }
        if (rx == 4) { i->len = 4 + ea_len(ea, 0); i->sets = fZ; i->cyc = (m == 0 ? (sz == 2 ? 8 : 6) + (sz && code16(pc + 2) & 16 ? 2 : 0) : (sz ? 8 : 4) + EAC(ea, 0)) + 4; return; }
        if (ea == 0x3c && sz == 0 && rx != 7) { i->len = 4; i->sets = i->uses = fALL; i->cyc = 20; return; }                    // and to CCR
        if (ea == 0x3c && sz == 1 && rx != 7 && cpu68k.super) { i->len = 4; i->sets = i->uses = fALL; i->cyc = 20; return; }     // ORI, ANDI, EORI to SR
        if (ea == 0x3c) i->len = 4;             // (enter_middle() counts on the length in user mode too)
        if (rx == 7 || sz == 3 || ea == 0x3c) STEPEND();
        i->len = 2 + (sz == 2 ? 4 : 2) + ea_len(ea, sz);
        i->sets = rx == 2 || rx == 3 ? fALL : fNZVC;
        i->cyc = m == 0 ? (sz == 2 ? 16 : 8) : (sz == 2 ? 20 : 12) + EAC(ea, sz);
        if (rx == 6) i->cyc = m == 0 ? (sz == 2 ? 14 : 8) : (sz == 2 ? 12 : 8) + EAC(ea, sz);
        return;
    case 1: case 2: case 3: {
        sz = r == 1 ? 0 : r == 3 ? 1 : 2; int dm = op >> 6 & 7, de = dm << 3 | rx;
        if (de > 0x39) STEPEND();
        i->len = 2 + ea_len(ea, sz) + ea_len(de, sz); i->sets = dm == 1 ? 0 : fNZVC;
        i->cyc = 4 + EAC(ea, sz) + (dm == 1 ? 0 : EAC(de, sz) - (dm == 4 ? 2 : 0)); return;
    }
    case 4:
        if (op & 0x100) {
            if (sz == 3 && m >= 2 && m != 3 && m != 4 && legal_ea(ea)) { static const u8 t[12] = { 0,0,4,0,0,8,12,8,12,8,12,0 }; i->len = 2 + ea_len(ea, 2); i->cyc = t[m < 7 ? m : 7 + n]; return; }
            STEPEND();
        }
        switch (rx) {
        case 0: case 2:
            if (!rx && sz == 3 && (m == 0 || m == 4)) { i->uses = fALL; i->cyc = m ? 14 : 6; return; }      // MOVE from SR
            if (rx && sz == 3 && legal_ea(ea) && m != 1) { i->len = 2 + ea_len(ea, 1); i->sets = fALL; i->cyc = 12 + EAC(ea, 1); return; }     // MOVE to CCR
            if (sz == 3) { if (rx && ea > 0x3c) STEPEND(); STEP(2 + ea_len(ea, 1)); }
            if (rx == 0) STEP(2 + ea_len(ea, sz));      // NEGX
            i->sets = fALL; goto unary;
        case 1: case 3:
            if (sz == 3 && rx == 3 && cpu68k.super && (m == 0 || m == 2 || m == 3 || m == 5 || ea == 0x3c)) { i->len = 2 + ea_len(ea, 1); i->sets = i->uses = fALL; i->cyc = 12 + EAC(ea, 1); return; }     // MOVE to SR
            if (sz == 3) { i->len = 2 + ea_len(ea, 1); STEPEND(); }
            i->sets = fNZVC;
        unary:
            if (!legal_ea(ea)) STEPEND();
            i->len = 2 + ea_len(ea, sz); i->cyc = m == 0 ? (sz == 2 ? 6 : 4) : (sz == 2 ? 12 : 8) + EAC(ea, sz); return;
        case 4:
            if (sz == 0) STEP(2 + ea_len(ea, 0));       // NBCD
            if (sz == 1) {
                if (m == 0) { i->sets = fNZVC; return; }
                if (m < 2 || m == 3 || m == 4 || !legal_ea(ea)) STEPEND();
                static const u8 t[12] = { 0,0,12,0,0,16,20,16,20,16,20,0 }; i->len = 2 + ea_len(ea, 2); i->cyc = t[m < 7 ? m : 7 + n]; return;
            }
            if (m == 0) { i->sets = fNZVC; return; }
            goto movem;
        case 5:
            if (sz == 3) { if (ea >= 0x3c) STEPEND(); STEP(2 + ea_len(ea, 0)); }    // TAS
            if (!legal_ea(ea)) STEPEND();
            i->len = 2 + ea_len(ea, sz); i->sets = fNZVC; i->cyc = 4 + EAC(ea, sz); return;
        case 6: case 7:
            if (rx == 6) {
        movem:
                if (m < 2 || !legal_ea(ea)) STEPEND();
                int k = __builtin_popcount(code16(pc + 2)); i->len = 4 + ea_len(ea, 1);
                int c = (op & 0x400 ? 8 : m == 4 ? 4 : 4) + (m == 4 ? 4 : EAC(ea, 1)) + k * (sz & 1 ? 8 : 4); i->cyc = c; return;
            }
            if (sz >= 2) {
                if (m < 2 || m == 3 || m == 4 || !legal_ea(ea) || ea == 0x3c) STEPEND();
                static const u8 t[2][12] = {{ 0,0,16,0,0,18,22,18,20,18,22,0 }, { 0,0,8,0,0,10,14,10,12,10,14,0 }};
                i->kind = K_END; i->len = 2 + ea_len(ea, 2); i->cyc = t[sz - 2][m < 7 ? m : 7 + n]; return;
            }
            if (m == 2) { i->len = 4; i->cyc = 16; return; }
            if (m == 3) { i->cyc = 12; return; }
            if (op == 0x4e71) return;
            if ((m == 4 || m == 5) && cpu68k.super) { i->uses = fALL; return; }      // MOVE USP
            if (op == 0x4e75) { i->kind = K_END; i->cyc = 16; return; }
            if (op == 0x4e73) { i->kind = K_END; i->cyc = 20; i->uses = fALL; return; }
            STEPEND();
        }
        STEPEND();
    case 5:
        if (sz == 3) {
            int cc = op >> 8 & 15; i->uses = cc_uses[cc];
            if (m == 1) { if (cc == 0) STEP(4); i->kind = K_COND; i->len = 4; i->cyc = 12; i->dyn = 2; return; }
            i->len = 2 + ea_len(ea, 0); i->cyc = m == 0 ? 4 : 8 + EAC(ea, 0); i->dyn = m == 0 ? 2 : 0; return;
        }
        i->sets = m == 1 ? 0 : fALL; i->len = 2 + ea_len(ea, sz);
        i->cyc = m == 1 ? 8 : m == 0 ? (sz == 2 ? 8 : 4) : (sz == 2 ? 12 : 8) + EAC(ea, sz); return;
    case 6: {
        int cc = op >> 8 & 15, wd = !(op & 0xff);
        i->len = wd ? 4 : 2; i->uses = cc_uses[cc];
        if (cc < 2) { i->kind = K_END; i->cyc = cc ? 18 : 10; } else { i->kind = K_COND; i->cyc = wd ? 12 : 8; }
        return;
    }
    case 7: if (op & 0x100) STEPEND(); i->sets = fNZVC; return;
    case 8: case 12:
        if (sz == 3) {
            if (r == 12) { i->len = 2 + ea_len(ea, 1); i->sets = fNZVC; i->cyc = 38 + EAC(ea, 1); i->dyn = 32; return; }
            i->len = 2 + ea_len(ea, 1); i->sets = fC | fV; i->uses = fALL; i->cyc = EAC(ea, 1); i->dyn = DIV_MOST; return;      // (N and Z stay if the result is too big, and all are seen if it traps)
        }
        if ((op & 0x1f0) == 0x100) STEP(2);             // BCD
        if (r == 12 && (op & 0x130) == 0x100 && m < 2) { int t = op >> 3 & 31; if (t != 8 && t != 9 && t != 17) STEPEND(); i->cyc = 6; return; }
        i->sets = fNZVC; goto alu;
    case 9: case 13:
        if (sz == 3) { int l = 1 + (op >> 8 & 1); i->len = 2 + ea_len(ea, l); i->cyc = EAC(ea, l) + (l == 1 ? 8 : m < 2 || ea == 0x3c ? 8 : 6); return; }
        if ((op & 0x130) == 0x100) { i->sets = fALL; i->uses = fX | fZ; i->cyc = m ? (sz == 2 ? 30 : 18) : sz == 2 ? 8 : 4; return; }      // ADDX SUBX
        i->sets = fALL; goto alu;
    case 11:
        i->sets = fNZVC;
        if (sz == 3) { int l = 1 + (op >> 8 & 1); i->len = 2 + ea_len(ea, l); i->cyc = 6 + EAC(ea, l); return; }
        if ((op & 0x138) == 0x108) { i->cyc = sz == 2 ? 20 : 12; return; }
        if (!(op & 0x100)) { i->len = 2 + ea_len(ea, sz); i->cyc = (sz == 2 ? 6 : 4) + EAC(ea, sz); return; }
        i->len = 2 + ea_len(ea, sz); i->cyc = m == 0 ? (sz == 2 ? 8 : 4) : (sz == 2 ? 12 : 8) + EAC(ea, sz); return;
    alu:
        i->len = 2 + ea_len(ea, sz);
        i->cyc = op & 0x100 ? (sz == 2 ? 12 : 8) + EAC(ea, sz) : EAC(ea, sz) + (sz < 2 ? 4 : m < 2 || ea == 0x3c ? 8 : 6); return;
    case 14: {
        if (sz == 3) { if (ea > 0x39 || m < 2 || rx > 3) STEPEND(); i->len = 2 + ea_len(ea, 1); i->sets = rx == 3 ? fNZVC : fALL; if (rx == 2) i->uses = fX; i->cyc = 8 + EAC(ea, 1); return; }
        int type = op >> 3 & 3, reg = op & 0x20, cnt = rx ? rx : 8;
        i->sets = type == 3 ? fNZVC : fALL; if (type == 2 || (reg && type != 3)) i->uses = fX;   // a count of 0 leaves X alone
        i->cyc = (sz == 2 ? 8 : 6) + (reg ? 0 : 2 * cnt); i->dyn = reg ? 126 : 0; return;
    }
    default: STEPEND();
    }
}

// What was found for an instruction word holds for all the same ones, except where the next word or the 68000's mode counts.
static union { struct { u16 op; u8 len, sets, uses, kind, cyc, dyn; }; u32 known[2]; } looked[512];
#define LOOKED(op) (((op) ^ (op) >> 7) & 511)
static u32 looked_part[512];        // the same for part_of(), with bit 31 set once it is known
static void look(u32 pc, ins_t *i) {
    u32 op = code16(pc), h = LOOKED(op);
    if (__builtin_expect(looked[h].op == op, 1)) {
        i->pc = pc; i->known[0] = looked[h].known[0]; i->known[1] = looked[h].known[1]; i->vary = 0;
        return;
    }
    look_new(pc, i);
    if (op == 0x839 || (op & 0xd1ff) == 0x1039) return;      // (a read of the sprites' marks or not: their address and what follows tell)
    if ((op & 0xff38) == 0x0800 || (op & 0xf03f) == 0x003c || (op & 0xfb80) == 0x4880 || (op & 0xffc0) == 0x46c0 || (op & 0xfff0) == 0x4e60 || !op) return;
    looked[h].known[0] = i->known[0]; looked[h].known[1] = i->known[1]; looked_part[h] = 0;
}

// Does this MOVE have a word at a fixed odd address? Then the interpreter does it, which knows what a Genesis makes of that. (An
// odd address in a register is not noticed: the word below it is taken.)
static __attribute__((noinline)) int at_odd(u32 pc, const ins_t *i) {
    int op = i->op, r = op >> 12, s = op & 63, d = op >> 6 & 7; if ((r != 2 && r != 3) || i->kind != K_NORMAL) return 0;
    return ((s & ~1) == 0x38 && code16(pc + (s & 1 ? 4 : 2)) & 1) || (d == 7 && (op >> 9 & 7) < 2 && code16(pc + i->len - 2) & 1);
}

// which flags can still be read from here on
static int live_at(u32 pc, int depth);
// Where BRA, BSR, and JMP and JSR to a fixed place lead, 1: elsewhere, or into work RAM
static u32 goes_to(u32 pc, u32 op) {
    u32 t = 1;
    if ((op & 0xfe00) == 0x6000) t = pc + 2 + (op & 0xff ? (s8)op : (s16)code16(pc + 2));
    else if ((op & 0xffb8) == 0x4eb8) { int ea = op & 7; if (ea == 1) t = code32(pc + 2); else if (!ea) t = (s16)code16(pc + 2); else if (ea == 2) t = pc + 2 + (s16)code16(pc + 2); }
    return t < 0x400000 ? t : 1;
}
static int live_look(u32 pc, int depth) {
    int live = 0, dead = 0;
    for (int k = 0; k < 8; k++) {
        if (pc & 1) break;                      // (no code)
        ins_t n; u32 op = code16(pc), h = (op ^ op >> 7) & 511, len, kind;
        if (__builtin_expect(looked[h].op == op, 1)) { live |= looked[h].uses & ~dead; dead |= looked[h].sets; len = looked[h].len; kind = looked[h].kind; }
        else { look(pc, &n); live |= n.uses & ~dead; dead |= n.sets; len = n.len; kind = n.kind; }
        if (kind >= K_STEP) return live | (fALL & ~dead);
        if ((live | dead) == fALL) return live;
        if (kind == K_END) {
            if (!((pc = goes_to(pc, op)) & 1)) continue;
            break;
        }
        if (kind == K_COND) {
            if (depth <= 0) break;
            u32 t = pc + 2 + ((op & 0xf000) == 0x6000 && op & 0xff ? (s8)op : (s16)code16(pc + 2));
            return live | (live_at(t, depth - 1) & ~dead) | (live_at(pc + len, depth - 1) & ~dead);
        }
        pc += len;
    }
    return live | (fALL & ~dead);
}
// Many stretches lead to the same places.
static struct { u32 pc; u32 live; } lived[256];
static int live_at(u32 pc, int depth) {
    pc &= 0xffffff; if (pc >= 0x400000) return live_look(pc, depth);
    u32 h = (pc >> 1 ^ pc >> 9) & 255, k = pc << 2 | depth; if (lived[h].pc == k) return lived[h].live;
    int l = live_look(pc, depth); lived[h].pc = k; lived[h].live = l; return l;
}

// ---- memory operands ----
typedef struct { int base; s32 off; int io; u32 abs; int post, inc; } addr_t;
static u32 xpc;     // where the extension words are read

static addr_t mk_abs(u32 a, int tmp) {
    addr_t r = { ZR, 0, 0, 0, -1, 0 };
    u32 p = a & 0xffffff;
    if (p >= 0xe00000) {
        s32 v = (s32)(0xffff0000 | (p & 0xffff));
        if (v >= -32768 && v < -3) { r.off = v; return r; }
        a = v;
    } else if (p < 0x400000) a = p;
    else { r.io = 1; r.abs = p; return r; }
    s32 lo = (s16)a; if (lo > 32000) lo = 0, a += 0;
    if (lo == 0) { li(tmp, a); r.base = tmp; return r; }
    lui(tmp, (a - lo) >> 16); r.base = tmp; r.off = lo;
    return r;
}
static void load(int rd, addr_t *a, int sz);
static int top_is_0(int d, int sz);
static void index_reg(int base, u32 ext, int tmp) {     // tmp = base + Xn (word or long)
    int x = XR(ext >> 12);
    if (ext & 0x800 || top_is_0(x, 0)) addu(tmp, base, x);
    else { sll(tmp, x, 16); sra(tmp, tmp, 16); addu(tmp, base, tmp); }
}
static int vary_now;        // the operand's words are read as the code runs: the game changes them
static void vary_word(int rd, int sz) { addr_t a = mk_abs(0xff0000 | (xpc & 0xffff), rd); load(rd, &a, sz); }
static int vary_can(const ins_t *i) {       // only the operands in ea_addr() and value()
    int r = i->op >> 12, m = i->op >> 3 & 7, ea = i->op & 63; if (i->kind != K_NORMAL || r == 0 || r == 4 || r == 5 || r == 6 || r == 7 || r == 14) return 0;
    if (m == 6 || (m == 7 && (ea == 0x3a || ea == 0x3b))) return 0;
    if (r < 4) { int d = i->op >> 6 & 7; if (d == 6 || (d == 7 && (i->op >> 9 & 7) > 1)) return 0; }
    return 1;
}
// ---- addresses whose upper byte isn't clear ----
// The 68000 has 24 address lines, and some games keep a flag in the upper byte of a pointer. The TLB sorts out most of those,
// but 0x80000000 to 0xbfffffff goes past it, straight into the N64's memory. `add r, r, r` traps for every address in there
// (and for 0x40000000 to 0x7fffffff: harmless), so one instruction is enough to notice.
// Up to the first one, only registers loaded with a long are looked at (loads()). A harmless one marks the place (tagged): the look
// there becomes an add of 0xc0000000, which traps for the others alone. From one that isn't on (jit_wary) each stretch looks at an
// address register before it uses it (bases()), and an instruction that was seen with such an address (tagged) clears it first.
// A7 is simpler: such a stack pointer loses its upper byte as soon as it is loaded, so nobody else has to look at it.
u8 jit_wary; static u8 mask_now, raw_ea; static u32 tagged[1024]; static int ntagged;
static int is_tagged(u32 pc) { if (ntagged) for (u32 h = pc >> 1 & 1023; tagged[h]; h = (h + 1) & 1023) if (tagged[h] == pc) return 1; return 0; }
static int bases(const ins_t *i) {          // the address registers it goes to memory with, without A7
    int op = i->op, r = op >> 12, m = op >> 3 & 7, n = op & 7, x = op >> 9 & 7, b = 0;
    if (m >= 2 && m < 7) b = 1 << n;
    if (r >= 1 && r <= 3) { int d = op >> 6 & 7; if (d >= 2 && d < 7) b |= 1 << x; }
    else if (r == 4) { if ((op & 0x1c0) == 0x1c0 || (op & 0xffc0) == 0x4840 || (op & 0xff80) == 0x4e80 || (op & 0xff80) == 0x4e00) b = (op & 0xfff8) == 0x4e58 ? 1 << n : 0; }
    else if ((op & 0xf138) == 0x108) b = 1 << n;
    else if (r == 6 || r == 7) b = 0;
    else if (r == 14) { if ((op & 0xc0) != 0xc0) b = 0; }
    else if (m == 1 && ((r == 8 || r == 12) ? (op & 0x1f0) == 0x100 : (r == 9 || r == 13) ? (op & 0x100) && (op & 0xc0) != 0xc0 : r == 11 && (op & 0x100) && (op & 0xc0) != 0xc0)) b = 1 << n | 1 << x;
    return b & 0x7f;
}
static int loads2(const ins_t *i) {          // the ones that may come out of it with anything in the upper byte
    int op = i->op, r = op >> 12, m = op >> 3 & 7, n = op & 7, x = 1 << (op >> 9 & 7), l = 0;
    if ((op & 0xf1c0) == 0x2040 && (jit_wary || m != 1) && ((op & 0x3f) != 0x3c || x == 0x80)) l = x;
    else if ((r == 9 || r == 13) && (op & 0x1c0) == 0x1c0 && ((op & 0x3f) != 0x3c || x == 0x80)) l = x;
    else if ((op & 0xf1c0) == 0x41c0 && (m == 6 || (op & 0x3f) == 0x3b || (jit_wary && (m == 2 || m == 5) && n != 7))) l = x;
    else if ((op & 0xffc0) == 0x4cc0) { u32 list = code16(i->pc + 2); l = list >> 8; if (!jit_wary && __builtin_popcount(list) > 4 && op != 0x4cdf) l &= 0x80; }    // (a longer list is mostly data being copied, but for what comes back from the stack)
    else if ((op & 0xf1f8) == 0xc148) l = x | 1 << n; else if ((op & 0xf1f8) == 0xc188) l = 1 << n;
    else if ((op & 0xfff8) == 0x4e58) l = 1 << n | (jit_wary ? 0x80 : 0);
    return l;
}
static inline int loads(const ins_t *i) { int r = i->op >> 12; return 0x3214 >> r & 1 && (r != 2 || (i->op & 0x1c0) == 0x40) ? loads2(i) : 0; }
static void look_at(int regs, int rd, u32 pc) {
    if (!regs) return;
    int other = !jit_wary && is_tagged(pc);
    for (int q = 0; q < 8; q++) if (regs >> q & 1) { int c = other && q < 7; fence(); if (c) lui(AT, 0xc000); w((8 + q) << 21 | (c ? AT : 8 + q) << 16 | rd << 11 | 0x20); last_mem = 0; }     // add
}
static void clear_top(int rd, int rs) { sll(rd, rs, 8); sra(rd, rd, 8); }
static addr_t ea_addr1(int ea, int sz, int tmp) {
    int n = ea & 7, st = sz == 0 ? (n == 7 ? 2 : 1) : 2 << (sz - 1);
    addr_t r = { AR(n), 0, 0, 0, -1, 0 };
    switch (ea >> 3 & 7) {
    case 2: return r;
    case 3: r.post = AR(n); r.inc = st; return r;
    case 4: addiu(AR(n), AR(n), -st); return r;
    case 5:
        if (vary_now) { vary_word(tmp, 1); xpc += 2; addu(tmp, tmp, AR(n)); r.base = tmp; return r; }
        r.off = (s16)code16(xpc); xpc += 2;
        if (r.off > 32764) { addiu(tmp, AR(n), r.off); r.base = tmp; r.off = 0; }
        return r;
    case 6: { u32 x = code16(xpc); xpc += 2; index_reg(AR(n), x, tmp); r.base = tmp; r.off = (s8)x; return r; }
    default: {
        u32 a, x;
        if (vary_now && n < 2) { vary_word(tmp, n ? 2 : 1); xpc += n ? 4 : 2; r.base = tmp; return r; }
        switch (n) {
        case 0: a = (s16)code16(xpc); xpc += 2; return mk_abs(a, tmp);
        case 1: a = code32(xpc); xpc += 4; return mk_abs(a, tmp);
        case 2: a = xpc + (s16)code16(xpc); xpc += 2; return mk_abs(a, tmp);
        default: a = xpc; x = code16(xpc); xpc += 2;
            a += (s8)x; int xr = XR(x >> 12); r.base = tmp;
            if (x & 0x800 || (s16)a > 32000) { li(tmp, a); if (x & 0x800) addu(tmp, tmp, xr); else { sll(AT, xr, 16); sra(AT, AT, 16); addu(tmp, tmp, AT); } return r; }
            r.off = (s16)a; a = (a - r.off) >> 16;
            if (top_is_0(xr, 0)) { if (a) { lui(tmp, a); addu(tmp, tmp, xr); } else r.base = xr; }
            else if (!a) { sll(tmp, xr, 16); sra(tmp, tmp, 16); } else { sll(AT, xr, 16); lui(tmp, a); sra(AT, AT, 16); addu(tmp, tmp, AT); }
            return r;
        }
    } }
}
static addr_t ea_addr(int ea, int sz, int tmp) {
    int m = ea >> 3 & 7, index_long = (m == 6 || ea == 0x3b) && code16(xpc) & 0x800; addr_t r = ea_addr1(ea, sz, tmp);
    if (!raw_ea && (index_long || (mask_now && m >= 2 && m < 7))) { if (!tmp) tmp = A0; clear_top(tmp, r.base); r.base = tmp; }
    return r;
}
static u32 const_ea(int ea, u32 pc) { return ea == 0x39 ? code32(pc) : ea == 0x38 ? (u32)(s16)code16(pc) : pc + (s16)code16(pc); }
static void post(addr_t *a) { if (a->post >= 0) { addiu(a->post, a->post, a->inc); a->post = -1; } }
// The clock runs ahead of a stretch only when it ends, so whoever needs the time is told how much
// of the stretch is behind it. mark: from this word on it is so many clocks
static int cyc_b;
// One for each instruction, backwards from the end of the memory that they share with the blocks. Bit 15: can't be entered
// there; bits 0-7: words since the one before; bits 8-14: half its clocks (in a stretch's first: more of the words);
// 16-19: half its length; 20: the clocks may run out behind it (run_part()). 21-30: how many a branch leaves out. 31: it
// starts with a look at an address that was loaded before: nobody may stop in front of that, who goes on behind wouldn't look.
static u32 *marks; static int nmarks;
#define STEP(m) ((m) >> 15 & 30)
static void clock_on(void) { if (cyc_b) addiu(CYC, CYC, -cyc_b); }
static void clock_off(void) { if (cyc_b) addiu(CYC, CYC, cyc_b); }
static void io_addr(u32 abs) { li(RA, abs); IT(SW, RA, SP_, X_ADDR); }
// Address registers that point at the video chip as a stretch is made for the 68000 that waits for it, or that it sets to that itself.
// Unrolled code has rows of such accesses, and to find out about each by a fault costs far more than the access. A wrong guess only
// makes an access slow.
static u32 chip_regs, chip_at[7], chip_was[7]; static int ahead;
static int on_a_chip(u32 a) { return (a & 0xffffe0) == 0xc00000; }
static void chips_now(int on) { chip_regs = 0; if (on) for (int k = 0; k < 7; k++) if (on_a_chip(chip_at[k] = cpu68k.r[8 + k])) chip_regs |= 1 << k, chip_was[k] = chip_at[k]; }
static void chips_after(const ins_t *i) {       // MOVEA, LEA
    u16 op = i->op; int x = op >> 9 & 7; if (((op & 0xe1c0) != 0x2040 && (op & 0xf1c0) != 0x41c0) || x == 7) return;
    chip_regs &= ~(1 << x); if ((op & 0xf1ff) != 0x207c && (op & 0xf1ff) != 0x41f9) return;
    u32 a = code32(i->pc + 2); if (on_a_chip(a)) chip_regs |= 1 << x, chip_at[x] = a;
}
// As a stretch is made ahead nobody knows the registers, but one through which a command for the video chip is written (where to write
// in its memory: 01 or 11 on top, nothing in bits 2, 3 and 8 to 15) points there.
static void chips_guess(const ins_t *i) {       // MOVE.L #command,(An) or 4(An)
    u16 op = i->op; int x = op >> 9 & 7, far = (op & 0xf1ff) == 0x217c; if (!ahead || (!far && (op & 0xf1ff) != 0x20bc) || x == 7) return;
    u32 v = code32(i->pc + 2); if (v & 0xff0c || !(v >> 30 & 1) || (far && code16(i->pc + 6) != 4)) return;
    chip_regs |= 1 << x; chip_at[x] = far ? 0xc00000 : 0xc00004;
}
// Other signs, in the code from pc on: settings of the chip (8xxx, 9xxx to 4(An)), or several writes to one (An) that doesn't step, which makes
// no sense in memory. Two do for a register that has pointed there before (chip_was).
static RARE void chips_ahead(u32 pc) {
    u8 puts[8] = { 0 }, far[8] = { 0 }, over = 0;
    for (int k = 0; k < 40; k++) {
        ins_t i; look(pc, &i); u32 op = i.op, x = op >> 9 & 7, to = op >> 6 & 7, y = op & 7, by = op >> 3 & 7; if (i.kind >= K_END) break;
        int move = op >> 12 == 3 || op >> 12 == 2; u32 was = over;
        if (move && to == 2) { if (!(over >> x & 1)) puts[x] += 1 + ((op & 0xf1ff) == 0x30bc && code16(pc + 2) >> 13 == 4); }
        else if (move && to == 5 && code16(pc + i.len - 2) == 4) { if (!(over >> x & 1)) far[x] += 1 + 3 * ((op & 0xf1ff) == 0x317c && code16(pc + 2) - 0x8000u < 0x1800); }
        else if ((op & 0xffb8) == 0x48a8 && code16(pc + 4) == 4) far[y] += over >> y & 1 ? 0 : 2;
        else if (move && (to == 1 || to == 3 || to == 4)) over |= 1 << x;
        else if ((op & 0xf1c0) == 0x41c0 || (op >> 12 == 13 && (op >> 6 & 3) == 3) || (op >> 12 == 9 && (op >> 6 & 3) == 3)) over |= 1 << x;
        if (by == 3 || by == 4) over |= 1 << y;
        for (int z = 0; z < 7; z++) if (over >> z & 1 && !(was >> z & 1)) { u32 v = chip_was[z]; if (!(far[z] >= 4 || (far[z] >= 2 && puts[z]) || puts[z] >= 4 || (v && puts[z] + far[z] >= 2))) puts[z] = far[z] = 0; else puts[z] |= 128; }
        pc += i.len;
    }
    for (int z = 0; z < 7; z++) {
        if (over >> z & 1 && !(puts[z] & 128)) continue;
        u32 v = chip_was[z], n = puts[z] & 127, f = far[z];
        if (f >= 4 || (f >= 2 && n) || n >= 4 || (v && n + f >= 2)) chip_regs |= 1 << z, chip_at[z] = v ? v : 0xc00000;
    }
}
static __attribute__((noinline)) int on_chip(int r, const addr_t *a, int what) {       // what: size, + 4 for a write
    static void (*const go[])(void) = { jit_s_lb, jit_s_lh, jit_s_lw, 0, jit_s_sb, jit_s_sh, jit_s_sw };
    int q = 0; while (q < 7 && !(chip_regs >> q & 1 && a->base == AR(q))) q++;
    if (q == 7) return 0;
    addiu(RA, a->base, a->off); IT(SW, RA, SP_, X_ADDR); clock_on(); jal(go[what]);
    if (what & 4) IT(SW, r, SP_, X_VAL); else w(SEEN | code16(xpc));
    clock_off(); if (!(what & 4)) IT(LW, r, SP_, X_VAL);
    return 1;
}
static void load(int rd, addr_t *a, int sz) {           // sign-extended
    if (a->io) {
        io_addr(a->abs); clock_on(); jal(sz == 0 ? jit_s_lb : sz == 1 ? jit_s_lh : jit_s_lw); w((a->abs & 0xffff00) == 0xa11100 ? SEEN | code16(xpc) : 0); clock_off();
        IT(LW, rd, SP_, X_VAL); return;
    }
    if (chip_regs && on_chip(rd, a, sz)) return;
    if (sz == 2) {
        int t = rd == a->base ? AT : rd; fence();       // the two halves are rewritten together
        IT(LWL, t, a->base, a->off); IT(LWR, t, a->base, a->off + 3); move(rd, t); return;
    }
    IT(sz ? LH : LB, rd, a->base, a->off); last_mem = cp - 1;
}
static void store(int rs, addr_t *a, int sz) {
    if (a->io) {
        io_addr(a->abs); clock_on(); jal(sz == 0 ? jit_s_sb : sz == 1 ? jit_s_sh : jit_s_sw); IT(SW, rs, SP_, X_VAL); clock_off();
        return;
    }
    if (chip_regs && on_chip(rs, a, sz + 4)) return;
    if (sz == 2) { fence(); IT(SWL, rs, a->base, a->off); IT(SWR, rs, a->base, a->off + 3); return; }
    IT(sz ? SH_ : SB, rs, a->base, a->off); last_mem = cp - 1;
}
// CLR and Scc read what they write over. In work RAM and on the stack nobody notices; a chip may, and it costs clocks.
static void read_first(int ea, u32 pc, addr_t *a, int sz) {
    if (ea >= 0x38 ? (const_ea(ea, pc) & 0xffffff) < 0xe00000 : (ea & 7) != 7) load(V0, a, sz);
}
static const u8 SHL[3] = { 24, 16, 0 };
static void sext(int rd, int rs, int sz) {
    if (sz == 2) { move(rd, rs); return; }
    sll(rd, rs, SHL[sz]); sra(rd, rd, SHL[sz]);
}
// value of an operand; the register may be the 68000's own one. any: upper bits don't matter
static int value(int ea, int sz, int tmp, int any) {
    int m = ea >> 3;
    if (m < 2) { int r = XR(ea & 15); if (sz == 2 || any) return r; sext(tmp, r, sz); return tmp; }
    if (ea == 0x3c && vary_now) { if (sz == 0) xpc++; vary_word(tmp, sz); xpc += sz == 2 ? 4 : sz ? 2 : 1; return tmp; }
    if (ea == 0x3c) {
        u32 v; if (sz == 2) { v = code32(xpc); xpc += 4; } else { v = code16(xpc); xpc += 2; v = sz ? (u32)(s16)v : (u32)(s8)v; }
        if (!v) return ZR;
        li(tmp, v); return tmp;
    }
    addr_t a = ea_addr(ea, sz, tmp); load(tmp, &a, sz); post(&a); return tmp;
}
// What is known of the registers' upper bits, from the instructions written so far: 1: bits 16-31 are 0, 2: bits 8-31 are.
// Where that is used, nobody may come in or stop between the 68000's instruction that made it so (since) and this one: he could
// bring something else. So it isn't used over more than a few.
// It is found out when somebody asks, from the code of the last 8 instructions: few do, and this lies far from the rest in the cache.
static u32 top16, top8; static u8 top_since[32]; static int nth_ins, tops, tops_from;       // a bit for each register; tops: 0 where nothing is noted; tops_from: the next instruction to note
static const u32 *ins_code[16];     // where the code of the last instructions begins
static void note_tops(const u32 *p, const u32 *end, int nth);
static __attribute__((noinline)) void catch_tops(void) {
    int j = tops_from; if (j < nth_ins - 8) { j = nth_ins - 8; top16 = top8 = 0; }
    for (; j < nth_ins; j++) note_tops(ins_code[j & 15], ins_code[(j + 1) & 15], j);
    tops_from = nth_ins;
}
static int top_is_0(int d, int sz) {
    if (!tops) return 0;
    if (tops_from < nth_ins) catch_tops();
    int s = top_since[d]; if (!((sz ? top16 : top8) >> d & 1) || nth_ins - s > 8) return 0;
    for (int k = s + 1; k <= nth_ins; k++) marks[-(blocks[nblocks - 1].mark + k)] |= 1u << 31;
    return 1;
}
static void note_tops(const u32 *p, const u32 *end, int nth) {       // what the code of instruction nth does to them
    u32 a = top16 | 1, b = top8 | 1, skips = 0; 
    for (; p < end; p++) {
        u32 x = *p; int o = x >> 26, s = x >> 21 & 31, t = x >> 16 & 31, d = t, since = nth; u32 wide = 0, low = 0;       // (bits 8-31, 16-31 of d are 0 now)
#define A(r) (a >> (r) & 1)
#define B(r) (b >> (r) & 1)
#define FROM(r) if ((r) && top_since[r] < since) since = top_since[r]
        if (!o) {
            d = x >> 11 & 31; int f = x & 63; if (!d) { if (f == 8 || f == 9) skips = 1; continue; }
            if (f == 0x25 || f == 0x26 || (f == 0x21 && !(s && t))) { low = A(s) & A(t); wide = B(s) & B(t); if (low) { FROM(s); FROM(t); } }
            else if (f == 0x24) { low = A(s) | A(t); wide = B(s) | B(t); if (low) { if (B(s) || (!B(t) && A(s))) FROM(s); else FROM(t); } }
            else if (f == 2) { int n = x >> 6 & 31; low = n >= 16; wide = n >= 24; if (!wide && A(t)) { low = 1; wide = B(t); FROM(t); } }
            else if (f == 0x2a || f == 0x2b) low = wide = 1;
        } else if (o < 8) { if (o == 3) { top16 = top8 = 0; return; } skips = 1; continue; }
        else if (o < 15) {
            u32 im = x & 0xffff;
            if (o == 9) { if (!s && !(im >> 15)) low = 1, wide = im < 256; }
            else if (o == 12) { low = 1; wide = im < 256; if (!wide && B(s)) { wide = 1; FROM(s); } }
            else if (o > 12) { low = A(s); wide = B(s) & (im < 256); if (low) FROM(s); }
            else if (o > 9) low = wide = 1;
        } else if (o < 24 && o >= 20) { skips = 1; continue; }
        else if (o == 0x24) low = wide = 1;
        else if (o == 0x25) low = 1;
        else if (o >= 40) continue;         // (stores)
        if (skips) { low &= A(d); wide &= B(d); FROM(d); }        // (it may have been left out)
        a = (a & ~(1u << d)) | low << d; b = (b & ~(1u << d)) | wide << d; top_since[d] = since;
    }
    top16 = a & ~1u; top8 = b & ~1u;
#undef A
#undef B
#undef FROM
}
// Dn's low part and a value: a logical operation that leaves the upper bits alone. V: an immediate, or it is in r
static void to_dreg(int dn, int r, int sz);
#define INTO(n) (lazy_out == (n) ? RA : V1)          // where to work out what goes to to_dreg()
static int logic_dreg(int op, int dn, int r, int sz) {         // where the result is
    int d = DR(dn), all = sz ? 0xffff : 0xff;
    if (lazy_in == dn || lazy_out == dn) { int t = INTO(dn); if (!op) and_(t, d, r); else if (op == 1) or_(t, d, r); else xor_(t, d, r); to_dreg(dn, t, sz); return t; }
    if (op == 0) {                  // AND
        if (sz) { lui(AT, 0xffff); or_(AT, AT, r); } else { addiu(AT, ZR, -256); or_(AT, AT, r); }
        and_(d, d, AT); return d;
    }
    andi(AT, r, all); if (op == 1) or_(d, d, AT); else xor_(d, d, AT);
    return d;
}
static void to_dreg(int dn, int r, int sz) {            // the low part of r into Dn
    int d = REAL(dn), t = r == AT ? RA : AT;
    if (lazy_out == dn) { if (r != RA) move(RA, r); return; }
    if (sz == 2) { move(d, r); return; }
    if (top_is_0(d, sz)) { if (r == ZR) move(d, r); else andi(d, r, sz ? 0xffff : 0xff); return; }
    if (r == ZR) { srl(d, d, sz ? 16 : 8); sll(d, d, sz ? 16 : 8); return; }
    xor_(t, d, r); andi(t, t, sz ? 0xffff : 0xff); xor_(d, d, t);
}

// ---- flags ----
static int is_logic;        // V and C are known to be 0
static int fused, fa, fb, fk;   // a compare whose operands are still in registers; 2: the second one is the number fk (and in no register)
static int both_sext;           // for do_sub(): both operands' upper bits are copies of their highest one
static void set_nz(int r, int sz, int ext, int need) {
    if (!(need & (fN | fZ))) return;
    int t = need & fZ ? FZ : FN;
    if (sz == 2 || ext) { if (need & fZ) or_(FZ, r, ZR); if (need & fN) or_(FN, r, ZR); return; }
    sll(t, r, SHL[sz]); if ((need & (fN | fZ)) == (fN | fZ)) or_(FN, FZ, ZR);
}
static void set_logic(int r, int sz, int ext, int need) {
    set_nz(r, sz, ext, need);
    if (need & fC) or_(FC, ZR, ZR);
    if (need & fV) or_(FV, ZR, ZR);
    is_logic = 1;
}
// d = a + b, with flags. d is not a or b; uses AT
static void do_add(int d, int a, int b, int sz, int need) {
    addu(d, a, b);
    if (need & (fC | fX)) {
        int t = need & fC ? FC : FX;
        if (sz == 2) sltu(t, d, b); else { sll(AT, d, SHL[sz]); sll(t, b, SHL[sz]); sltu(t, AT, t); }
        if ((need & (fC | fX)) == (fC | fX)) or_(FX, FC, ZR);
    }
    if (need & fV) { xor_(AT, a, d); xor_(FV, b, d); and_(FV, FV, AT); if (sz < 2) sll(FV, FV, SHL[sz]); }
    set_nz(d, sz, 0, need);
}
static void do_sub(int d, int a, int b, int sz, int need) {
    if (need & (fC | fX)) {
        int t = need & fC ? FC : FX;
        if (sz == 2 || both_sext) sltu(t, a, b); else if (a == ZR) { sll(t, b, SHL[sz]); sltu(t, ZR, t); } else { sll(AT, a, SHL[sz]); sll(t, b, SHL[sz]); sltu(t, AT, t); }
        if ((need & (fC | fX)) == (fC | fX)) or_(FX, FC, ZR);
    }
    if (need & (fV | fN | fZ) || d != AT) subu(d, a, b);
    if (need & fV) { int t = d == AT ? RA : AT; xor_(FV, a, b); xor_(t, a, d); and_(FV, FV, t); if (sz < 2) sll(FV, FV, SHL[sz]); }
    set_nz(d, sz, 0, need);
}
// the branch word that is taken when cc holds; may emit code into AT/RA
static int moves_behind(u32 x, u32 before, u32 branch) {     // may the word x go behind this branch?
    u32 o = x >> 26, b = before >> 26; int d = o ? x >> 16 & 31 : x >> 11 & 31;
    if ((b && b < 8) || (b >= 20 && b < 24) || (!b && (before & 0x3e) == 8)) return 0;      // (it is behind another one already)
    if (o ? o < 9 || o > 15 : !((x & 63) < 8 ? (x & 63) != 1 && (x & 63) != 5 : (x & 63) >= 0x21 && (x & 63) < 0x2c)) return 0;
    return d && d != CYC && d != (int)(branch >> 21 & 31) && (branch >> 26 == 1 || d != (int)(branch >> 16 & 31));
}
static u32 cond(int cc) {
    if (fused) {
        int a = fa, b = fb;
        if (fused == 2) switch (cc) {       // (a > n: not a < n + 1)
        case 2: sltiu(AT, a, fk + 1); return BEQ(AT, ZR);  case 3: sltiu(AT, a, fk + 1); return BNE(AT, ZR);
        case 4: sltiu(AT, a, fk); return BEQ(AT, ZR);      case 5: sltiu(AT, a, fk); return BNE(AT, ZR);
        case 12: slti(AT, a, fk); return BEQ(AT, ZR);      case 13: slti(AT, a, fk); return BNE(AT, ZR);
        case 14: slti(AT, a, fk + 1); return BEQ(AT, ZR);  case 15: slti(AT, a, fk + 1); return BNE(AT, ZR);
        }
        switch (cc) {
        case 2: sltu(AT, b, a); return BNE(AT, ZR);  case 3: sltu(AT, b, a); return BEQ(AT, ZR);
        case 4: sltu(AT, a, b); return BEQ(AT, ZR);  case 5: sltu(AT, a, b); return BNE(AT, ZR);
        case 6: return BNE(a, b);                    case 7: return BEQ(a, b);
        case 12: slt(AT, a, b); return BEQ(AT, ZR);  case 13: slt(AT, a, b); return BNE(AT, ZR);
        case 14: slt(AT, b, a); return BNE(AT, ZR);  case 15: slt(AT, b, a); return BEQ(AT, ZR);
        }
    }
    if (is_logic) switch (cc) {
        case 2: return BNE(FZ, ZR);  case 3: return BEQ(FZ, ZR);  case 4: return BEQ(ZR, ZR); case 5: return BNE(ZR, ZR);
        case 8: return BEQ(ZR, ZR);  case 9: return BNE(ZR, ZR);
        case 12: return BGEZ(FN);    case 13: return BLTZ(FN);    case 14: return BGTZ(FN);   case 15: return BLEZ(FN);
    }
    switch (cc) {
    case 0: return BEQ(ZR, ZR);      case 1: return BNE(ZR, ZR);
    case 2: case 3: sltiu(AT, FZ, 1); or_(AT, AT, FC); return cc & 1 ? BNE(AT, ZR) : BEQ(AT, ZR);
    case 4: return BEQ(FC, ZR);      case 5: return BNE(FC, ZR);
    case 6: return BNE(FZ, ZR);      case 7: return BEQ(FZ, ZR);
    case 8: return BGEZ(FV);         case 9: return BLTZ(FV);
    case 10: return BGEZ(FN);        case 11: return BLTZ(FN);
    case 12: xor_(AT, FN, FV); return BGEZ(AT);
    case 13: xor_(AT, FN, FV); return BLTZ(AT);
    default: xor_(AT, FN, FV); srl(AT, AT, 31); sltiu(RA, FZ, 1); or_(AT, AT, RA); return cc & 1 ? BNE(AT, ZR) : BEQ(AT, ZR);
    }
}

// Places the game will come to, or came to once: jit_ahead() makes code of them in the time a frame leaves over. Those
// next to what has run come before those next to what was only made ahead.
#define SOON 4096
#define soon jit_soon       // (src/cold.S knows this one, at_place, warmth and jit_warm)
struct { u32 pc[SOON]; u32 in, out; } soon[2];
static u32 listed[0x4000];                      // places that were on the second list, a bit each
static int is_new(u32 k) { k = (k ^ k >> 19) & 0x7ffff; u32 *w = &listed[k >> 5], b = 1u << (k & 31); if (*w & b) return 0; *w |= b; return 1; }
static void later(u32 pc) {
    pc &= 0xffffff; if (pc >= 0x400000 || pc & 1) return;
    typeof(soon[0]) *q = &soon[ahead]; if (q->in - q->out < SOON && (!ahead || is_new(pc >> 1))) q->pc[q->in++ % SOON] = pc;
}

static void later_come(u32 pc) { if (pc < 0x400000 && soon[0].in - soon[0].out < SOON) soon[0].pc[soon[0].in++ % SOON] = pc | 1; }     // the 68000 was there: only if it isn't in the middle of something by then

// ---- exits ----
typedef struct { u32 *at; u32 pc; int cyc, nth; } exit_t;
static exit_t exits[128] PLACE(jit.c) __attribute__((aligned(16))); static int nexits; static u32 *src_miss[260]; static int nsrc_miss;
static u32 block_pc; static u32 *block_code; static int in_ram;
// goes to a known address. 7 words, the first read back by jit_do_link:
//   bltz cyc,1f; lui at,hi; j code (or jal jit_link); addiu cyc,-n; 1: ori at,lo; j leave; addiu cyc,-n
// Where the exits that aren't linked go: not in the code, where it would take room in the cache, but behind the stretch's marks.
// Bits 0-23 the 68000's address, 24-31 how many words further than the last one the exit is (0: no
// exit, but bits 24-31 of the next one's address).
static u32 ways[256], *way_last; static int nways;
static void way(u32 pc) {
    NEW_WAY(cp).at = cp; NEW_WAY(cp).to = pc; int d = cp - way_last; for (; d > 255; d -= 255) assertf(nways < 254, "jit: exits"), ways[nways++] = 255u << 24;
    assertf(nways < 253, "jit: exits"); if (pc >> 24) ways[nways++] = pc >> 24;
    ways[nways++] = d << 24 | (pc & 0xffffff); way_last = cp;
}
static void emit_exit(u32 pc, int cyc) {
    fence();
    if (pc == block_pc) { jmp(block_code); addiu(CYC, CYC, -cyc); }     // (never the one-instruction kind)
    else { way(pc); jal(jit_link); addiu(CYC, CYC, -cyc); later(pc); }
}
static void exit_jump(int cyc) { fence(); jmp(jit_jump); addiu(CYC, CYC, -cyc); }   // target in AT
static void push_const(u32 v) { later(v); addiu(AR(7), AR(7), -4); li(AT, v); IT(SWL, AT, AR(7), 0); IT(SWR, AT, AR(7), 3); }

static RARE void step_interp(u32 pc) { li(AT, pc); fence(); clock_on(); jal(jit_interp); IT(SW, AT, SP_, CTX_PC); }
int m68k_quick(u32 op);
#ifdef STEPS
u16 jit_ops[65536]; void jit_print_ops(void) { for (int k = 0; k < 14; k++) { int b = 0; for (int i = 0; i < 65536; i++) if (jit_ops[i] > jit_ops[b]) b = i; if (!jit_ops[b]) break; debugf("STEP %04x %d\n", b, jit_ops[b]); jit_ops[b] = 0; } memset(jit_ops, 0, sizeof jit_ops); }
#endif
void jit_div0_c(void) { cpu68k.fc = cpu68k.fv = cpu68k.fn = 0; cpu68k.fz = 1; cpu68k.cycles -= 38; m68k_exception(5, cpu68k.pc); }
static void go_wary(void) { jit_wary = 1; jit_want_flush |= 1; memset(tagged, 0, sizeof tagged); ntagged = 0; }
// The first of them go to the interpreter, for as long as an address register holds one (run_bad()): many games have one in a few hundred
// instructions only. Everything is made again when that takes more than a 16th of the time, with two frames to
// begin with: often it is over after one (Vapor Trail, where the sound program reads past the end of its data).
static int bad_left = 256000;
#define BAD 4       // in jit_want_flush: an address register holds what recompiled code must not see
static int is_bad(void) { u32 *r = cpu68k.r, b = 0; for (int q = 8; q < 15; q++) b |= r[q] >> 30 == 2; return b; }
static void look_c(int l) {
    if ((s32)(cpu68k.r[15] ^ cpu68k.r[15] << 1) < 0) cpu68k.r[15] &= 0xffffff;
    if (l) for (int q = 0; q < 7; q++) if (l >> q & 1 && cpu68k.r[8 + q] >> 30 == 2 && !jit_wary) jit_want_flush |= BAD;
}
void jit_interp_c(void) {
    u32 op = code16(cpu68k.pc); jit_steps++; jit_step_ops[op >> 12]++;
#ifdef STEPS
    jit_ops[op]++;
#endif
    ins_t i; i.op = op; i.pc = cpu68k.pc; int c = m68k_quick(op), l = c || jit_wary || !(0x3214 >> (op >> 12) & 1) ? 0 : loads(&i); cpu68k.cycles -= c ? c : step68k(); look_c(l);
}

// a loop that only waits for memory to change can go straight to the next event; one that waits for
// a chip (2; its address: idle_reg + idle_off) to when the bits it looks at may change
static int idle_reg, idle_with; static s32 idle_off; static u32 idle_mask;
#define SIGN_NEXT (k + 1 < n && t[k + 1].kind == K_COND && (t[k + 1].op & 0xfe00) == 0x6a00)      // BPL or BMI comes next
static int idle_loop(ins_t *t, int n) {
    idle_with = 0; if (n > 6) return 0;
    u32 loaded = 0, masked = 0, known[8], line = ~0u; int kind = 1, with = 0, two = 0; idle_mask = 0;
    for (int k = 0; k < n; k++) {
        u16 op = t[k].op; int ea = op & 63, m = ea >> 3, r = op >> 12, sz;
        if (t[k].kind == K_COND || op == 0x4e71 || (op & 0xff00) == 0x6000 || (t[k].kind == K_END && (op & 0xfffe) == 0x4ef8)) { if (r == 5) return 0; continue; }     // (also jmp to a fixed address)
        if (r == 7 && t[k].kind == K_NORMAL && !(op & 0x100)) { loaded |= 1 << (op >> 9 & 7); known[op >> 9 & 7] = (s8)op; masked |= 1 << (op >> 9 & 7); continue; }     // moveq, and the and below
        if ((op & 0xffc0) == 0x44c0 && (m == 2 || m == 5) && kind == 1) {                   // the chip's status into the flags
            u32 nx = code16(t[k].pc + t[k].len); kind = 2; idle_reg = AR(ea & 7); idle_off = m == 5 ? (s16)code16(t[k].pc + 2) : 0;
            idle_mask |= (nx & 0xfe00) == 0x6a00 ? 8 : 0x1f; continue;
        }
        if (t[k].kind != K_NORMAL || t[k].vary || (r == 0 && m == 1)) return 0;
        if (m == 3 || m == 4 || m == 6) return 0;
        if (m == 7 && (ea & 7) < 2) { u32 a = (ea & 7) ? code32(t[k].pc + t[k].len - 4) : (u32)(s16)code16(t[k].pc + t[k].len - 2); if ((a & 0xffffff) < 0xe00000) { if (kind == 2) return 0; kind = 2; idle_reg = ZR; idle_off = a; } }
        else if (k == 1 && n == 3 && r == 11 && !(op & 0x100) && (op >> 6 & 3) < 3 && kind == 2 && loaded >> (op >> 9 & 7) & 1 && (m == 2 || m == 5) && idle_reg == AR(ea & 7)) {        // two places by one An, against each other. Not for a chip: 0x100
            s32 o = m == 5 ? (s16)code16(t[k].pc + 2) : 0; if (o < idle_off) idle_off = o;
            two = 1; continue;
        }
        else if (m == 2 || m == 5) { if (kind == 2) return 0; kind = 2; idle_reg = AR(ea & 7); idle_off = m == 5 ? (s16)code16(t[k].pc + t[k].len - 2) : 0; }
        sz = op >> 6 & 3;
        if ((r == 2 || r == 3) && !(op >> 6 & 7) && !m && masked >> (op & 7) & loaded >> (op >> 9 & 7) & 1) { masked |= 1 << (op >> 9 & 7); known[op >> 9 & 7] = 0xffff; continue; }     // what is left of it, into another Dn
        if (r == 4 && (op & 0xff00) == 0x4a00 && sz < 3 && !m && masked >> (op & 7) & 1) continue;      // (and a tst of it)
        if (r == 4 && (op & 0xff00) == 0x4a00 && sz < 3) {                                  // tst (for its sign: the interrupt flag of the status alone)
            idle_mask = !sz && SIGN_NEXT && (n == 2 || (n == 3 && k == 1 && !m && loaded >> (op & 7) & 1)) ? 0x8080 : 0xffff; continue;
        }
        if (r == 11 && !(op & 0x100) && m == 0 && sz == 1 && idle_mask == 0xff00) {         // what is left of the chip's word, against another Dn
            int x = op & 7, y = op >> 9 & 7; if (masked >> y & 1) { int z = x; x = y; y = z; }
            if (masked >> x & 1 && !(loaded >> y & 1) && n == 4) { with = 1 + y; continue; }
        }
        if (r == 11 && (!(op & 0x100) || sz == 3)) { idle_mask = 0xffff; continue; }        // cmp
        if (r == 0 && (op & 0xff00) == 0x0c00) {                                           // cmpi
            if (m == 0 && masked >> (op & 7) & 1) { if (sz && !(code16(t[k].pc + (sz == 2 ? 4 : 2)) & 0xff)) line = code16(t[k].pc + (sz == 2 ? 4 : 2)) >> 8; continue; }
            idle_mask = 0xffff;
            if (m == 0 || (m == 7 && (ea & 7) < 2)) continue;
            return 0;
        }
        if (r == 0 && ((op & 0xffc0) == 0x0800 || (op & 0x1c0) == 0x100)) {                // btst
            if (op & 0x100) idle_mask = 0xffff; else { u32 b = 1u << (code16(t[k].pc + 2) & (m ? 7 : 31)); idle_mask |= m ? b * 0x101 : b; }
            continue;
        }
        if (r >= 1 && r <= 3 && (op >> 6 & 7) == 0 && (m == 7 || m == 2 || m == 5)) { loaded |= 1 << (op >> 9 & 7); masked &= ~(1 << (op >> 9 & 7)); if (r == 1 && n == 2 && SIGN_NEXT) idle_mask = 0x8080; continue; }   // load to Dn
        if (r == 12 && !(op & 0x100) && sz < 2 && masked >> (op >> 9 & 7) & 1 && (m == 7 || m == 2 || m == 5)) { u32 v = known[op >> 9 & 7]; idle_mask |= sz ? v & 0xffff : (v & 0xff) * 0x101; continue; }     // and.w chip,Dn
        if (r == 12 && !(op & 0x100) && sz < 3 && ea == 0x3c && loaded >> (op >> 9 & 7) & 1) { int x = op >> 9 & 7; masked |= 1 << x; known[x] = 0xffff; idle_mask |= sz == 2 ? code32(t[k].pc + 2) : code16(t[k].pc + 2); continue; }     // and #n to one, the other way to write it
        if (r == 0 && (op & 0xff00) == 0x0200 && m == 0 && loaded >> (op & 7) & 1) { masked |= 1 << (op & 7); known[op & 7] = 0xffff; idle_mask |= sz == 2 ? code32(t[k].pc + 2) : code16(t[k].pc + 2); continue; } // andi to a loaded Dn
        return 0;
    }
    // The picture line: read as a byte it holds for a line, and waiting for one given line goes there at once.
    if (kind == 2) {
        int bytes = 1; for (int k = 0; k < n; k++) { u16 op = t[k].op; int m = op >> 3 & 7;
            if (t[k].kind == K_COND || op == 0x4e71 || (op & 0xff00) == 0x6000 || m < 2 || (m == 7 && (op & 7) == 4)) continue;
            int r = op >> 12, btst = r == 0 && ((op & 0xffc0) == 0x0800 || (op & 0x1c0) == 0x100);
            if (r >= 1 && r <= 3 ? r != 1 : !btst && (op >> 6 & 3)) bytes = 0;
            if ((op & 0xffc0) == 0x44c0) bytes = 0; }
        if (bytes || idle_mask == 0xff00) idle_mask |= 0x20000;
        if (idle_mask == 0x2ff00 && line < 256 && n == 4 && t[3].op >> 8 == 0x66) idle_mask = 0x10000 | line;       // (the upper byte of a word)
        if (n == 2 && t[0].op == 0x0c39 && t[1].op >> 8 == 0x66) idle_mask = 0x10000 | (code16(t[0].pc + 2) & 0xff);
    }
    if (kind == 2 && with && t[3].op >> 8 == 0x66) idle_mask = 0x40000, idle_with = with;
    // cmp.w chip,Dn alone: the line and the place in it against a register
    if (kind == 2 && n == 2 && (t[0].op & 0xf1c0) == 0xb040) idle_mask = 0x40000, idle_with = 1 + (t[0].op >> 9 & 7);
    if (two) idle_mask = 0x100; if (!idle_mask) idle_mask = 0xffff; if (kind == 1) { idle_reg = ZR; idle_off = 0; }
    return kind;
}
void jit_idle_c(u32 cyc, u32 a, u32 mask) {
    a &= 0xffffff; s32 left = cpu68k.cycles; if (left <= 0) return;
    if (a >= 0xe00000 || a < 0x400000 || a == 0xa11100) { cpu68k.cycles = left - (left - 1) / (s32)cyc * (s32)cyc; return; }
    if (a >= 0xc00004 && a < 0xc00008) {
        if (mask == 0x100 || mask == 0x101) return;                             // the queue (branch_exit())
        mask = mask & 0x50000 || !(mask & 0xffff) ? 0xffff : mask & 0xffff;     // (idle_loop() takes every byte for the line counter)
        // the turn just over has read the chip at its start, so what it saw holds from there. (One clock more, because of the rounding: a fill
        // that was over just then seemed to be over before, and the wait went on to the next blank)
    wait:;
        u32 k = TO_68K(vdp_wait(mask, TO_MCLK(cyc) + 1)) / cyc, m = (u32)(left - 1) / cyc; if (k > 1) { k--; cpu68k.cycles -= (k < m ? k : m) * cyc; }
    }
    else if (a == 0xc00008 && mask & 0x70000) goto wait;
}

// AT into the status register. An interrupt that was held back comes now.
u8 jit_ones[256];       // twice the ones in a byte
static void set_sr(u32 next, int cyc_after) {
    andi(AT, AT, 0xa71f); fence(); jal(jit_setsr); nop(); u32 *no = cp; w(BEQ(V1, ZR)); nop();
    li(AT, next); jmp(jit_leave); addiu(CYC, CYC, -cyc_after); patch(no, cp);
}
static void emit(ins_t *i, ins_t *next, int cyc_after) {
    u16 op = i->op; int ea = op & 63, m = ea >> 3, n = ea & 7, sz = op >> 6 & 3, rx = op >> 9 & 7, r = op >> 12, need = i->need;
    xpc = i->pc + 2;
    if (i->sets) is_logic = 0;
    if (i->kind != K_COND && !(r == 5 && sz == 3)) fused = 0;
    addr_t a; int v, d;
    #define FUSABLE (next && !(jit_wary && bases(next)) && ((next->op >> 12 == 6 && (next->op >> 8 & 15) > 1) || ((next->op & 0xf0c0) == 0x50c0)) && ((next->op >> 8 & 15) < 8 || (next->op >> 8 & 15) >= 12) && (next->op >> 8 & 15) > 1)
    switch (r) {
    case 0:
        if (ea == 0x3c && sz < 2 && rx != 4 && !(op & 0x100)) {     // ORI, ANDI, EORI to CCR and SR
            jal(jit_getsr); nop(); u32 im = code16(xpc);
            if (rx == 0) ori(AT, AT, im); else if (rx == 1) andi(AT, AT, im); else xori(AT, AT, im);
            if (!sz) { fence(); jal(jit_setccr); nop(); return; }
            set_sr(i->pc + i->len, cyc_after); return;
        }
        if (op & 0x100 && m == 1) {             // MOVEP: every second byte
            int cnt = sz & 1 ? 4 : 2; a.base = AR(n); a.off = (s16)code16(xpc); a.io = 0; a.post = -1;
            if (mask_now) { clear_top(A0, a.base); a.base = A0; }
            if (a.off > 32760) { addiu(A0, a.base, a.off); a.base = A0; a.off = 0; }
            for (int k = 0; k < cnt; k++, a.off += 2) {
                int by = 8 * (cnt - 1 - k);
                if (sz & 2) { int v = DR(rx); if (by) srl(v = V0, DR(rx), by); store(v, &a, 0); }
                else { load(V1, &a, 0); andi(V1, V1, 0xff); if (!k) move(V0, V1); else { sll(V0, V0, 8); or_(V0, V0, V1); } }
            }
            if (!(sz & 2)) to_dreg(rx, V0, cnt / 2);
            return;
        }
        if (op & 0x100 || rx == 4) {            // bit operations
            int dyn = op & 0x100, bit = 0;
            if (!dyn) { bit = code16(xpc) & 0xff; xpc += 2; }
            if (m == 0) {
                d = DR(n); bit &= 31;
                if (!dyn) {
                    int hi = bit > 15; u32 mask = 1u << bit;
                    if (need & fZ) { if (!hi) andi(FZ, d, mask); else { srl(FZ, d, bit); andi(FZ, FZ, 1); } }
                    if (!sz) return;
                    if (sz == 1) { if (!hi) xori(d, d, mask); else { lui(AT, mask >> 16); xor_(d, d, AT); } }
                    else if (sz == 3) { if (!hi) ori(d, d, mask); else { lui(AT, mask >> 16); or_(d, d, AT); } }
                    else { if (!hi && bit != 15) { addiu(AT, ZR, ~mask); and_(d, d, AT); } else { li(AT, ~mask); and_(d, d, AT); } }
                } else {
                    if (sz) { andi(AT, DR(rx), 16); srl(AT, AT, 3); subu(CYC, CYC, AT); }   // the upper half takes longer
                    addiu(AT, ZR, 1); sllv(AT, AT, DR(rx));
                    if (need & fZ) and_(FZ, d, AT);
                    if (sz == 1) xor_(d, d, AT); else if (sz == 3) or_(d, d, AT); else if (sz == 2) { nor(AT, AT, ZR); and_(d, d, AT); }
                }
                return;
            }
            if (ea == 0x3c) { li(V0, code16(xpc)); a.post = -1; } else { a = ea_addr(ea, 0, A0); load(V0, &a, 0); }
            if (!dyn) li(V1, 1u << (bit & 7));
            else { andi(V1, DR(rx), 7); addiu(AT, ZR, 1); sllv(V1, AT, V1); }
            if (need & fZ) and_(FZ, V0, V1);
            if (sz) {
                if (sz == 1) xor_(V0, V0, V1); else if (sz == 3) or_(V0, V0, V1); else { nor(V1, V1, ZR); and_(V0, V0, V1); }
                store(V0, &a, 0);
            }
            post(&a); return;
        }
        {   // immediate to operand
            u32 im; if (sz == 2) { im = code32(xpc); xpc += 4; } else { im = code16(xpc); xpc += 2; im = sz ? (u32)(s16)im : (u32)(s8)im; }
            int cc = rx == 6 && FUSABLE ? next->op >> 8 & 15 : 0;
            if (m == 0) {
                d = DR(n); a.post = -1;
                if (sz < 2 && cc && cc < 8 && !need) { if (!top_is_0(d, sz)) andi(V0, d, sz ? 0xffff : 0xff), d = V0; im &= sz ? 0xffff : 0xff; }       // (equal or not, or without a sign)
                else if (sz < 2 && rx == 6) { sext(V0, d, sz); d = V0; }
            }
            else { a = ea_addr(ea, sz, A0); load(V0, &a, sz); d = V0; }
            if (rx == 6) {
                post(&a); v = im ? V1 : ZR; int as_is = cc && !need && im && cc != 6 && cc != 7 && (s32)im >= -32768 && (s32)im < 32767 && im != ~0u;
                if (im && !as_is) li(V1, im);
                if (need) both_sext = sz < 2, do_sub(AT, d, v, sz, need), both_sext = 0;
                if (cc) { fused = 1 + as_is; fa = d; fb = v; fk = im; }
                return;
            }
            int small = (rx == 0 || rx == 1 || rx == 5) && (im & 0xffff) == im;     // logical immediates are not extended
            if (sz < 2 && rx != 1) small = (rx == 0 || rx == 5), im &= sz ? 0xffff : 0xff;
            if (sz < 2 && rx == 1 && m) { small = 1; im &= sz ? 0xffff : 0xff; }
            int res = V1; if (!m && lazy_out == n && !(need & (fC | fV | fX))) res = RA;
            if (m == 0 && sz < 2 && (rx == 0 || rx == 1 || rx == 5)) {       // the upper bits stay
                u32 all = sz ? 0xffff : 0xff, v = im & all;
                if (lazy_in == n || lazy_out == n) { res = INTO(n); if (!rx) ori(res, d, v); else if (rx == 1) andi(res, d, v); else xori(res, d, v); to_dreg(n, res, sz); set_logic(res, sz, 0, need); return; }
                res = d;
                if (rx == 0) ori(d, d, v); else if (rx == 5) xori(d, d, v); else if (top_is_0(d, sz)) andi(d, d, v); else { li(AT, ~all | v); and_(d, d, AT); }
                set_logic(d, sz, 0, need); return;
            }
            if (small) { if (rx == 0) ori(res, d, im); else if (rx == 1) andi(res, d, im); else xori(res, d, im); }
            else {
                s32 si = im;
                if (rx == 2 && need == 0 && si > -32768 && si <= 32768) addiu(res, d, -si);
                else if (rx == 3 && need == 0 && si >= -32768 && si < 32768) addiu(res, d, si);
                else {
                    int ir = A0; if (m) { ir = RA; if (need && rx == 2) { if (sz < 2) im = sz ? (u32)(s16)im : (u32)(s8)im; move(V1, d); d = V1; res = V0; } }
                    // RA is free here: loads are done, stores come later
                    li(ir, im);
                    if (rx == 0) or_(res, d, ir); else if (rx == 1) and_(res, d, ir); else if (rx == 5) xor_(res, d, ir);
                    else if (rx == 3) do_add(res, d, ir, sz, need);
                    else {
                        if (ir == RA && need & fV) {    // do_sub needs RA: take the borrow and sign another way
                            if (need & (fC | fX)) { int t = need & fC ? FC : FX; if (sz == 2 || m) sltu(t, d, ir); else { sll(AT, d, SHL[sz]); sll(t, ir, SHL[sz]); sltu(t, AT, t); } if ((need & (fC | fX)) == (fC | fX)) or_(FX, FC, ZR); }
                            subu(res, d, ir); xor_(FV, d, ir); xor_(AT, d, res); and_(FV, FV, AT); if (sz < 2) sll(FV, FV, SHL[sz]);
                            set_nz(res, sz, 0, need);
                        } else both_sext = m && sz < 2, do_sub(res, d, ir, sz, need), both_sext = 0;
                    }
                }
            }
            if (rx == 0 || rx == 1 || rx == 5) set_logic(res, sz, 0, need);
            if (m == 0) to_dreg(n, res, sz); else { store(res, &a, sz); post(&a); }
            return;
        }
    case 1: case 2: case 3: {
        sz = r == 1 ? 0 : r == 3 ? 1 : 2; int dm = op >> 6 & 7, de = dm << 3 | rx;
        if (dm == 1) {                          // MOVEA
            if (m < 2) { sext(AR(rx), XR(ea), sz); return; }
            if (ea == 0x3c && !vary_now) { li(AR(rx), sz == 2 ? code32(xpc) : (u32)(s16)code16(xpc)); return; }
            a = ea_addr(ea, sz, V0);
            if (a.post == AR(rx)) { load(V0, &a, sz); post(&a); move(AR(rx), V0); }
            else { load(AR(rx), &a, sz); post(&a); }
            return;
        }
        if (dm == 0) {
            if (m >= 2 && ea != 0x3c && (sz == 2 || lazy_out == rx)) { d = sz == 2 ? REAL(rx) : RA; a = ea_addr(ea, sz, V0); load(d, &a, sz); post(&a); set_logic(d, sz, 1, need); return; }
            v = value(ea, sz, lazy_out == rx ? RA : V0, 1); to_dreg(rx, v, sz); set_logic(v, sz, m >= 2, need); return;
        }
        v = value(ea, sz, V0, 1);
        if (m == 1 && dm >= 3 && dm <= 4 && n == rx) { move(V0, v); v = V0; }
        a = ea_addr(de, sz, A0); store(v, &a, sz); post(&a);
        set_logic(v, sz, m >= 2, need); return;
    }
    case 4:
        if (!(op & 0x100) && sz == 3 && rx == 0) {                  // MOVE from SR
            jal(jit_getsr); nop(); if (m == 0) { to_dreg(n, AT, 1); return; }
            a = ea_addr(ea, 1, A0); store(AT, &a, 1); return;
        }
        if (!(op & 0x100) && sz == 3 && (rx == 2 || rx == 3)) {     // MOVE to CCR and SR
            v = value(ea, 1, V0, 1); or_(AT, v, ZR); if (rx == 2) { fence(); jal(jit_setccr); nop(); return; } set_sr(i->pc + i->len, cyc_after); return;
        }
        if (op & 0x100) {                       // LEA
            if (ea >= 0x38 && ea <= 0x3a) { li(AR(rx), const_ea(ea, i->pc + 2)); return; }  // not where it is mapped
            raw_ea = 1; a = ea_addr(ea, 2, V0); raw_ea = 0;
            if (a.off) addiu(AR(rx), a.base, a.off); else move(AR(rx), a.base);
            return;
        }
        switch (rx) {
        case 1:                                 // CLR
            if (m == 0) to_dreg(n, ZR, sz); else { a = ea_addr(ea, sz, A0); read_first(ea, i->pc + 2, &a, sz); store(ZR, &a, sz); post(&a); }
            set_logic(ZR, sz, 1, need); return;
        case 2: case 3:                         // NEG NOT
            if (m == 0) { d = DR(n); a.post = -1; } else { a = ea_addr(ea, sz, A0); load(V0, &a, sz); d = V0; }
            v = V1; if (!m && lazy_out == n && (rx == 3 || !(need & fV))) v = RA;
            if (rx == 3) { nor(v, d, ZR); set_logic(v, sz, 0, need); } else do_sub(v, ZR, d, sz, need);
            if (m == 0) to_dreg(n, v, sz); else { store(V1, &a, sz); post(&a); }
            return;
        case 4:
            if (sz == 1 && m == 0) { d = DR(n); sll(V0, d, 16); srl(V1, d, 16); or_(d, V0, V1); set_logic(d, 2, 1, need); return; }
            if (sz == 1) {                      // PEA
                if (ea >= 0x38 && ea <= 0x3a) li(V0, const_ea(ea, i->pc + 2));
                else { raw_ea = 1; a = ea_addr(ea, 2, V0); raw_ea = 0; addiu(V0, a.base, a.off); }
                addiu(AR(7), AR(7), -4); IT(SWL, V0, AR(7), 0); IT(SWR, V0, AR(7), 3); return;
            }
            if (m == 0) {                       // EXT
                if (sz == 2) { v = lazy_out == n ? RA : V0; sext(v, DR(n), 0); to_dreg(n, v, 1); set_logic(v, 2, 1, need); }
                else { sext(REAL(n), DR(n), 1); set_logic(REAL(n), 2, 1, need); }
                return;
            }
            /* fall through */
        case 6: {                               // MOVEM
            int l = 1 + (op >> 6 & 1), st = 2 * l; u32 list = code16(xpc); xpc += 2;
            if (op & 0x400) {
                if (m == 3) { a.base = AR(n); a.off = 0; a.io = 0; a.post = -1; if (mask_now) clear_top(A0, AR(n)), a.base = A0; } else a = ea_addr(ea, l, A0);
                int base = a.base, k = __builtin_popcount(list);
                if (a.io || a.off + 4 * k > 32764) { if (a.io) li(A0, a.abs); else addiu(A0, base, a.off); a.io = 0; a.base = base = A0; a.off = 0; }
                if (m != 3 && base >= 8 && base < 16 && list >> base & 1) { move(A0, base); a.base = base = A0; }
                int o = 0;
                for (int q = 0; q < 16; q++) if (list >> q & 1) {
                    addr_t b = a; b.off += o; o += st;
                    if (m == 3 && XR(q) == AR(n)) continue;     // ends as the stepped address
                    load(XR(q), &b, l);
                }
                if (m == 3) addiu(AR(n), AR(n), o);
                return;
            }
            if (m == 4) {
                int k = __builtin_popcount(list), o = -st * k;
                // lowest address last in the 68000; order doesn't matter for memory
                a.io = 0; a.post = -1; a.base = AR(n); if (mask_now) clear_top(A0, AR(n)), a.base = A0;
                for (int q = 15; q >= 0; q--) if (list >> q & 1) { a.off = o; o += st; store(XR(15 - q), &a, l); }
                addiu(AR(n), AR(n), -st * k); return;
            }
            a = ea_addr(ea, l, A0); int k = __builtin_popcount(list), o = 0;
            if (a.io || a.off + 4 * k > 32764) { if (a.io) li(A0, a.abs); else addiu(A0, a.base, a.off); a.io = 0; a.base = A0; a.off = 0; }
            for (int q = 0; q < 16; q++) if (list >> q & 1) { addr_t b = a; b.off += o; o += st; store(XR(q), &b, l); }
            return;
        }
        case 5: v = value(ea, sz, V0, 1); set_logic(v, sz, m >= 2, need); return;    // TST
        case 7:
            if (m == 2) {                       // LINK
                d = AR(n); move(V0, d); if (n == 7) addiu(V0, d, -4);
                addiu(AR(7), AR(7), -4); IT(SWL, V0, AR(7), 0); IT(SWR, V0, AR(7), 3); move(d, AR(7));
                addiu(AR(7), AR(7), (s16)code16(xpc)); return;
            }
            if (m == 3) { int b = V0; move(V0, AR(n)); if (mask_now) clear_top(b = A0, V0); IT(LWL, V1, b, 0); IT(LWR, V1, b, 3); addiu(AR(7), V0, 4); move(AR(n), V1); return; }
            if (m == 4 || m == 5) {             // MOVE USP
                fence(); IT(LBU, V1, SP_, CTX_PC + 12); u32 *yes = cp; w(BNE(V1, ZR)); nop(); jal(jit_user); nop(); patch(yes, cp);
                IT(m == 4 ? SW : LW, AR(n), SP_, 32 + 0x5c); last_mem = 0; return;
            }
            return;                             // NOP
        }
        return;
    case 5:
        if (sz == 3) {                          // Scc
            int cc = op >> 8 & 15; u32 b = cond(cc);
            fence(); u32 *at = cp; w(b); addiu(V1, ZR, -1); or_(V1, ZR, ZR); patch(at, cp); last_mem = 0;
            if (m == 0) { addu(CYC, CYC, V1); addu(CYC, CYC, V1); to_dreg(n, V1, 0); } else { a = ea_addr(ea, 0, A0); read_first(ea, i->pc + 2, &a, 0); store(V1, &a, 0); post(&a); }
            fused = 0; return;
        }
        v = rx ? rx : 8;
        if (m == 1) { addiu(AR(n), AR(n), op & 0x100 ? -v : v); return; }
        if (m == 0) { d = DR(n); a.post = -1; } else { a = ea_addr(ea, sz, A0); load(V0, &a, sz); d = V0; }
        if (!(need & (fC | fV | fX))) {
            if (m == 0 && sz == 2) { addiu(d, d, op & 0x100 ? -v : v); set_nz(d, 2, 1, need); return; }
            int to = m ? V1 : INTO(n); addiu(to, d, op & 0x100 ? -v : v); set_nz(to, sz, 0, need);
            if (m == 0) to_dreg(n, to, sz); else { store(V1, &a, sz); post(&a); }
            return;
        }
        {
            // C and V from the change of sign: cheaper than the general way
            addiu(V1, d, op & 0x100 ? -v : v);
            if (need & (fC | fX)) {
                int t = need & fC ? FC : FX;
                if (op & 0x100) { if (sz == 2 || m) sltiu(t, d, v); else { andi(t, d, sz ? 0xffff : 0xff); sltiu(t, t, v); } }
                else { if (sz == 2) sltiu(t, V1, v); else { andi(t, V1, sz ? 0xffff : 0xff); sltiu(t, t, v); } }
                if ((need & (fC | fX)) == (fC | fX)) or_(FX, FC, ZR);
            }
            if (need & fV) {
                if (op & 0x100) { nor(FV, V1, ZR); and_(FV, FV, d); } else { nor(FV, d, ZR); and_(FV, FV, V1); }
                if (sz < 2) sll(FV, FV, SHL[sz]);
            }
            set_nz(V1, sz, 0, need);
            if (m == 0) to_dreg(n, V1, sz); else { store(V1, &a, sz); post(&a); }
            return;
        }
    case 7: { s32 im = (s8)op; addiu(REAL(rx), ZR, im); set_logic(REAL(rx), 2, 1, need); return; }
    case 9: case 13:
        if (sz == 3) {
            int l = 1 + (op >> 8 & 1);
            if (ea == 0x3c && !vary_now) { s32 im = l == 2 ? (s32)code32(xpc) : (s16)code16(xpc); if (r == 9) im = -im; if (im >= -32768 && im < 32768) { addiu(AR(rx), AR(rx), im); return; } }
            v = value(ea, l, V0, 0);
            if (r == 9) subu(AR(rx), AR(rx), v); else addu(AR(rx), AR(rx), v);
            return;
        }
        if ((op & 0x130) == 0x100) {            // ADDX SUBX: both operands and X in the top bits
            if (m) { a = ea_addr(0x20 | n, sz, V1); load(V1, &a, sz); a = ea_addr(0x20 | rx, sz, V0); load(V0, &a, sz); fence(); } else { move(V0, DR(rx)); move(V1, DR(n)); }
            int s = SHL[sz], x = FX; if (s) { sll(V0, V0, s); sll(V1, V1, s); sll(RA, FX, s); x = RA; }
            if (r == 13) { addu(AT, V0, V1); sltu(A0, AT, V1); addu(AT, AT, x); if (need & (fC | fX)) { sltu(RA, AT, x); or_(A0, A0, RA); } }
            else { sltu(A0, V0, V1); subu(AT, V0, V1); if (need & (fC | fX)) { sltu(FC, AT, x); or_(A0, A0, FC); } subu(AT, AT, x); }
            if (need & fV) { xor_(FV, V0, r == 13 ? AT : V1); xor_(V1, r == 13 ? V1 : V0, AT); and_(FV, FV, V1); }
            if (need & fC) or_(FC, A0, ZR); if (need & fX) or_(FX, A0, ZR);
            if (need & fN) or_(FN, AT, ZR); if (need & fZ) or_(FZ, FZ, AT);
            if (s) srl(AT, AT, s);
            if (m) { if (mask_now) clear_top(V0, AR(rx)); store(AT, &a, sz); } else to_dreg(rx, AT, sz);
            return;
        }
        goto alu;
    case 11:
        if (sz == 3) {
            int l = 1 + (op >> 8 & 1); v = value(ea, l, V1, 0);
            if (need) do_sub(AT, AR(rx), v, 2, need);
            if (FUSABLE) { fused = 1; fa = AR(rx); fb = v; }
            return;
        }
        if ((op & 0x138) == 0x108) {            // CMPM
            a = ea_addr(3 << 3 | n, sz, 0); load(V1, &a, sz); post(&a);
            a = ea_addr(3 << 3 | rx, sz, 0); load(V0, &a, sz); post(&a);
            if (need) both_sext = sz < 2, do_sub(AT, V0, V1, sz, need), both_sext = 0;
            if (FUSABLE) { fused = 1; fa = V0; fb = V1; }
            return;
        }
        if (!(op & 0x100)) {
            int fz = FUSABLE; v = value(ea, sz, V1, !fz); d = DR(rx);
            if (sz < 2 && fz) {
                if (m == 0 && !need && (next->op >> 8 & 15) < 8) { cp -= 2; andi(V1, DR(n), sz ? 0xffff : 0xff); v = V1; andi(V0, d, sz ? 0xffff : 0xff); }
                else sext(V0, d, sz);
                d = V0; both_sext = 1;
            }
            if (need) do_sub(AT, d, v, sz, need);
            both_sext = 0;
            if (fz) { fused = 1; fa = d; fb = v; }
            return;
        }
        goto alu;
    case 8: case 12:
        if (sz == 3 && r == 8) {                // DIV
            v = value(ea, 1, V0, 0); or_(V0, v, ZR); or_(V1, DR(rx), ZR); fence(); jal(op & 0x100 ? jit_divs : jit_divu); nop();
            u32 *ok = cp; w(BEQ(V0, ZR)); or_(DR(rx), V1, ZR); li(AT, i->pc + i->len); jmp(jit_div0); addiu(CYC, CYC, -cyc_after); patch(ok, cp); return;
        }
        if (sz == 3) {                          // MUL
            v = value(ea, 1, V0, 0);
            if (op & 0x100) { sext(V1, DR(rx), 1); w(v << 21 | V1 << 16 | 0x18); }
            else { andi(V0, v, 0xffff); andi(V1, DR(rx), 0xffff); w(V0 << 21 | V1 << 16 | 0x19); }
            // the time goes by the ones in the operand, or by its changes from bit to bit
            if (op & 0x100) { sll(AT, v, 1); xor_(AT, AT, v); andi(V0, AT, 0xffff); }
            lui(V1, ((u32)jit_ones + 0x8000) >> 16); andi(AT, V0, 0xff); addu(AT, AT, V1); srl(V0, V0, 8); addu(V0, V0, V1);
            IT(LBU, AT, AT, (u32)jit_ones); IT(LBU, V0, V0, (u32)jit_ones); subu(CYC, CYC, AT); subu(CYC, CYC, V0);
            w(REAL(rx) << 11 | 0x12); set_logic(REAL(rx), 2, 1, need); return;
        }
        if (r == 12 && (op & 0x130) == 0x100 && m < 2) {    // EXG
            int t = op >> 3 & 31, x = t == 9 ? AR(rx) : DR(rx), y = t == 8 ? DR(n) : AR(n);
            move(V0, x); move(x, y); move(y, V0); return;
        }
    alu: {
        int logic = r == 8 || r == 12 || r == 11;
        if (op & 0x100) {                       // Dn to operand
            int s = DR(rx);
            if (m == 0) { d = DR(n); a.post = -1; } else { a = ea_addr(ea, sz, A0); load(V0, &a, sz); d = V0; }
            if (logic && !m && sz < 2) { set_logic(logic_dreg(r == 12 ? 0 : r == 8 ? 1 : 2, n, s, sz), sz, 0, need); return; }
            if (r == 8) or_(V1, d, s); else if (r == 12) and_(V1, d, s); else if (r == 11) xor_(V1, d, s);
            else if (r == 9) do_sub(V1, d, s, sz, need); else do_add(V1, d, s, sz, need);
            if (logic) set_logic(V1, sz, 0, need);
            if (m == 0) to_dreg(n, V1, sz); else { store(V1, &a, sz); post(&a); }
            return;
        }
        v = value(ea, sz, V0, 1); d = DR(rx);
        if (sz == 2) {
            if (logic) { if (r == 8) or_(d, d, v); else and_(d, d, v); set_logic(d, 2, 1, need); return; }
            if (!(need & (fC | fV | fX))) { if (r == 9) subu(d, d, v); else addu(d, d, v); set_nz(d, 2, 1, need); return; }
        }
        if (logic) { set_logic(logic_dreg(r == 12 ? 0 : 1, rx, v, sz), sz, 0, need); return; }
        int to = need & (fC | fV | fX) ? V1 : INTO(rx); if (r == 9) do_sub(to, d, v, sz, need); else do_add(to, d, v, sz, need);
        to_dreg(rx, to, sz); return;
    }
    case 14: {
        if (sz == 3) {                          // a word in memory, by one
            int left = op >> 8 & 1, type = rx & 3; a = ea_addr(ea, 1, A0); load(V0, &a, 1);
            if (left) {
                sll(V1, V0, 1); if (type == 2) or_(V1, V1, FX); else if (type == 3) { srl(AT, V0, 31); or_(V1, V1, AT); }
            } else if (type == 0) sra(V1, V0, 1);
            else { andi(V1, V0, 0xffff); srl(V1, V1, 1); if (type > 1) { sll(AT, type == 2 ? FX : V0, 15); or_(V1, V1, AT); } }
            if (need & (fC | (type == 3 ? 0 : fX))) {
                int t = need & fC ? FC : FX; if (left) srl(t, V0, 31); else andi(t, V0, 1);
                if (type != 3 && (need & (fC | fX)) == (fC | fX)) or_(FX, FC, ZR);
            }
            if (need & fV) { if (left && type == 0) { xor_(FV, V0, V1); sll(FV, FV, 16); } else or_(FV, ZR, ZR); }
            store(V1, &a, 1); set_nz(V1, 1, 0, need); post(&a); return;
        }
        // shifts of Dn
        int type = op >> 3 & 3, left = op >> 8 & 1, c = rx ? rx : 8, bits = 8 << sz, cf = need & (fC | fX);
        int ct = need & fC ? FC : FX; d = DR(n);
        if (op & 0x20 && type == 3) {           // rolling by a register: 32 bits of the same, over and over
            andi(AT, DR(rx), 63); subu(CYC, CYC, AT); subu(CYC, CYC, AT); int v = d;
            if (sz < 2) { andi(V0, d, sz ? 0xffff : 0xff); if (!sz) { sll(V1, V0, 8); or_(V0, V0, V1); } sll(V1, V0, 16); or_(V0, V0, V1); v = V0; }
            subu(A0, ZR, AT); if (left) { sllv(V1, v, AT); srlv(A0, v, A0); } else { srlv(V1, v, AT); sllv(A0, v, A0); } or_(V1, V1, A0);
            if (need & fC) { sltu(FC, ZR, AT); if (!left) srl(A0, V1, 31); and_(FC, FC, left ? V1 : A0); }
            if (need & fV) or_(FV, ZR, ZR);
            set_nz(V1, sz, 0, need); to_dreg(n, V1, sz); return;
        }
        if (type == 2 && (op & 0x20 || c != 1)) {       // rolling through X: a word of 33, 17 or 9 bits, X on top
            if (op & 0x20) {
                andi(AT, DR(rx), 63); subu(CYC, CYC, AT); subu(CYC, CYC, AT);
                if (sz == 2) { sltiu(V0, AT, 33); fence(); u32 *b = cp; w(BNE(V0, ZR)); nop(); addiu(AT, AT, -33); patch(b, cp); }
                else { addiu(RA, ZR, bits + 1); w(AT << 21 | RA << 16 | 0x1b); w(AT << 11 | 0x10); nop(); nop(); }     // divu, mfhi
            } else addiu(AT, ZR, c);
            if (sz == 2) { dsll32(V0, d, 0); dsrl32(V0, V0, 0); dsll32(V1, FX, 0); } else { andi(V0, d, sz ? 0xffff : 0xff); sll(V1, FX, bits); }
            or_(V0, V0, V1); addiu(RA, ZR, bits + 1); subu(RA, RA, AT);
            if (left) { dsllv(V1, V0, AT); dsrlv(V0, V0, RA); } else { dsrlv(V1, V0, AT); dsllv(V0, V0, RA); }
            or_(V1, V1, V0); if (cf) { if (sz == 2) dsrl32(V0, V1, 0); else srl(V0, V1, bits); andi(V0, V0, 1); }
            sll(V1, V1, 0); if (need & fC) or_(FC, V0, ZR); if (need & fX) or_(FX, V0, ZR);
            if (need & fV) or_(FV, ZR, ZR);
            set_nz(V1, sz, 0, need); to_dreg(n, V1, sz); return;
        }
        if (op & 0x20) {                        // by a register, up to 63: 64-bit shifts keep the last bit out
            int cnt = AT; andi(AT, DR(rx), 63); subu(CYC, CYC, AT); subu(CYC, CYC, AT);
            if (left) {
                sll(V0, d, SHL[sz]); if (type == 0 && need & fV) move(A0, V0);
                dsll32(V0, V0, 0); dsrl32(V0, V0, 0);
                dsllv(V1, V0, cnt); if (cf) { dsrl32(V0, V1, 0); andi(V0, V0, 1); }
                sll(V1, V1, 0);
                if (type == 0 && need & fV) {   // did the sign ever change? shift back and compare
                    // for counts of the full width and more: V when the value wasn't 0
                    sltiu(RA, AT, bits); fence(); u32 *b1 = cp; w(BEQ(RA, ZR)); sltu(FV, ZR, A0);
                    if (sz == 2) { sllv(RA, A0, cnt); w(0 | RA << 16 | RA << 11 | cnt << 21 | 7); }
                    else { sllv(RA, A0, cnt); w(0 | RA << 16 | RA << 11 | cnt << 21 | 7); }
                    xor_(FV, RA, A0); sltu(FV, ZR, FV);
                    patch(b1, cp); sll(FV, FV, 31);
                }
            } else {
                if (type == 0) sext(V0, d, sz); else if (sz == 2) { dsll32(V0, d, 0); dsrl32(V0, V0, 0); } else andi(V0, d, sz ? 0xffff : 0xff);
                dsll(V0, V0, 1);
                if (type == 0) dsrav(V1, V0, cnt); else dsrlv(V1, V0, cnt);
                if (cf) andi(V0, V1, 1);
                if (type == 0) w(V1 << 16 | V1 << 11 | 1 << 6 | 0x3b); else dsrl(V1, V1, 1);    // dsra / dsrl
                sll(V1, V1, sz == 2 ? 0 : SHL[sz]);
                if (type == 0 && need & fV) or_(FV, ZR, ZR);
            }
            if (type != 0 && need & fV) or_(FV, ZR, ZR);
            if (need & fX) { u32 *b = (fence(), cp); w(BEQ(cnt, ZR)); nop(); or_(FX, V0, ZR); patch(b, cp); }
            if (need & fC) or_(FC, V0, ZR);
            // V1 holds the result in the top bits
            set_nz(V1, sz, 1, need);
            if (sz == 2) move(d, V1); else { srl(V1, V1, SHL[sz]); to_dreg(n, V1, sz); }
            return;
        }
        int res = V1, ext = 0;
        if (type == 3) {                        // ROL ROR
            c &= bits - 1;
            if (sz == 2) { if (left) { sll(V0, d, c); srl(V1, d, 32 - c); } else { srl(V0, d, c); sll(V1, d, 32 - c); } or_(V1, V0, V1); }
            else if (!c) andi(V1, d, 0xff);
            else { andi(V0, d, sz ? 0xffff : 0xff); int l = left ? c : bits - c; sll(V1, V0, l); srl(V0, V0, bits - l); or_(V1, V0, V1); }
            if (need & fC) { if (left) andi(FC, V1, 1); else { srl(FC, V1, bits - 1); if (sz < 2) andi(FC, FC, 1); } }
            if (need & fV) or_(FV, ZR, ZR);
        } else if (type == 2) {                 // ROXL ROXR by 1
            if (left) { if (cf) { srl(V0, d, bits - 1); if (sz < 2) andi(V0, V0, 1); } sll(V1, d, 1); or_(V1, V1, FX); }
            else { if (sz == 2) srl(V1, d, 1); else { andi(V1, d, sz ? 0xffff : 0xff); srl(V1, V1, 1); } sll(AT, FX, bits - 1); or_(V1, V1, AT); if (cf) andi(V0, d, 1); }
            if (need & fC) or_(FC, V0, ZR); if (need & fX) or_(FX, V0, ZR);
            if (need & fV) or_(FV, ZR, ZR);
        } else if (left) {
            if (cf) { srl(ct, d, bits - c); if (bits != 32 || 1) andi(ct, ct, 1); if (cf == (fC | fX)) or_(FX, FC, ZR); }
            if (need & fV) {
                if (type) or_(FV, ZR, ZR);
                else { sll(V0, d, SHL[sz]); sra(V0, V0, 31 - c); sra(AT, V0, 31); xor_(V0, V0, AT); sltu(V0, ZR, V0); sll(FV, V0, 31); }
            }
            sll(res = INTO(n), d, c);
        } else {
            int s = d;
            if (sz < 2) { s = V0; if (type == 0) sext(V0, d, sz); else andi(V0, d, sz ? 0xffff : 0xff); }
            if (cf) { if (c > 1) { srl(ct, s, c - 1); andi(ct, ct, 1); } else andi(ct, s, 1); if (cf == (fC | fX)) or_(FX, FC, ZR); }
            if (need & fV) or_(FV, ZR, ZR);
            res = INTO(n); if (type == 0) { sra(res, s, c); ext = 1; } else srl(res, s, c);
        }
        set_nz(res, sz, ext, need); to_dreg(n, res, sz); return;
    }
    }
}

// (side by side: both are asked about the same place, and apart they pushed each other out of the data cache)
#define at_place jit_at_place
struct { u32 start, row; } at_place[8192] __attribute__((aligned(16)));       // a bit for each word of 512 KB: a block may start there; one with instructions of its own
static u8 *reach;       // for each word of 32 KB: how many words the longest one that started there has, at most 255
static block_t *find(u32 pc) {
    if (!(at_place[pc >> 6 & 8191].start >> (pc >> 1 & 31) & 1)) return 0;
    for (block_t *b = hash[pc >> 1 & (HASH - 1)]; b; b = b->next) if (b->pc == pc) return b;
    return 0;
}
// ---- where a game keeps the addresses of its code ----
// Most of what a game reaches for the first time it reaches through a table or a pointer. Whatever is made code of is
// searched for these, and what they lead to is made ahead too, if it reads like code.
static int hunt, was_wary; static u32 rom_end, scan_at;
static struct { u32 at, base, stop; u16 left; u8 kind; } jobs[256]; static u32 njobs, jobs_out;
static void job(u32 at, u32 base, int kind) {
    if (at & 1 || at >= rom_end || njobs - jobs_out >= 256 || !is_new(at >> 1 ^ (0x2aaaa + kind * 0x1111))) return;
    jobs[njobs & 255].at = at; jobs[njobs & 255].base = base; jobs[njobs & 255].stop = rom_end; jobs[njobs & 255].left = 512; jobs[njobs++ & 255].kind = kind;
}
static int reads_like_code(u32 pc, int strict) {
    if (pc & 1 || pc < 0x200 || pc >= rom_end) return 0;
    for (int k = 0; k < 24; k++) {
        ins_t i; if (find(pc)) return 1;
        look(pc, &i); u32 op = i.op; if (op == 0 || op == 0xffff || pc >= rom_end) return 0;
        if (i.kind == K_STEPEND && op != 0x4e72 && op != 0x46fc && (op & 0xfff0) != 0x4e40) return 0;
        if (strict && (i.kind >= K_STEP || op < 0x40 || (op >> 12 == 0 && !(op & 0x1c0) && code16(pc + 2) > 0xff))) return 0;
        if (i.kind == K_END) return !strict || k > 1 || ((op & 0xfffe) == 0x4ef8 || op == 0x4efa || op == 0x6000 ? reads_like_code(goes_to(pc, op), 0) : 0);     // (a row of jumps)
        if (i.kind == K_COND) { u32 t = pc + 2 + ((op & 0xf000) == 0x6000 && op & 0xff ? (s8)op : (s16)code16(pc + 2)); if (t & 1 || t >= rom_end) return 0; }
        pc += i.len;
    }
    return 1;
}
static RARE void hunt_in(const ins_t *i) {
    u32 op = i->op, pc = i->pc & 0xffffff, t;
    if ((op & 0xf1fe) == 0x41f8 || (op & 0xf1ff) == 0x41fa) {                               // LEA
        t = op & 2 ? pc + 2 + (s16)code16(pc + 2) : op & 1 ? code32(pc + 2) : (u32)(s16)code16(pc + 2);
        if (t < rom_end) {
            job(t, t, 0), job(t, 0, 1), job(t, t, 2);
            // or the end of an unrolled loop that is entered from behind: where the repeating begins
            if (!(t & 1) && t > 0x400) for (int l = 2; l <= 16; l += 2) {
                u32 a = t - 2 - l, low = t > 0x1200 ? t - 0x1000 : 0x200; while (a > low && (code16(a) == code16(a + l) || (code16(a - 2) == 0x6100 && code16(a - 2 + l) == 0x6100 && (u16)(code16(a) - l) == code16(a + l)))) a -= 2;
                if (a + 2 + 5 * l > t) continue;
                if (a <= low) break;       // (nothing but filling)
                for (a += 2; a < t - 4 * l; a += 2) if ((t - a) % l == 0) { if (reads_like_code(a, 0)) later(a); break; }
                break;
            }
        }
    } else if ((op & 0xf03f) == 0x203c || op == 0x4879) job(code32(pc + 2), 0, 0);          // a number that may be an address
    else if ((op & 0xf1ff) == 0x207b || (op & 0xf1ff) == 0x203b) job(pc + 2 + (s8)code16(pc + 2), 0, 1);       // MOVE.L t(PC,Dn)
    else if ((op & 0xf1ff) == 0x303b || (op & 0xf1ff) == 0xd0fb) {                          // MOVE.W t(PC,Dn), then JMP b(PC,Dn)
        t = pc + 2 + (s8)code16(pc + 2); job(t, t, 2); u32 p = pc + 4;
        for (int z = 0; z < 6; z++) { ins_t n; look(p, &n); if ((n.op & 0xffbf) == 0x4ebb) { job(t, p + 2 + (s8)code16(p + 2), 3); break; } if (n.kind >= K_END) break; p += n.len; }
    } else if ((op & 0xffbf) == 0x4ebb) job(pc + 2 + (s8)code16(pc + 2), 0, 4);             // JMP t(PC,Dn): a row of branches
}
static int ends_before(u32 pc) {            // something ends right before it
    u32 a = code16(pc - 2), b = code16(pc - 4);
    return a == 0x4e75 || a == 0x4e73 || a >> 8 == 0x60 || b == 0x6000 || b == 0x4efa || b == 0x4ef8 || code16(pc - 6) == 0x4ef9 || (a & 0xfff8) == 0x4ed0;
}
// one block after the other, for one of two who go through them; 0: nothing new
static block_t *walk(int who) {
    parts[here].n = nblocks; for (int p = 0; p < nparts; p++) if (parts[p].walked[who] < parts[p].n) return &blocks[parts[p].walked[who]++];
    return 0;
}
// a little of it; 0: nothing left
static int hunt_step(void) {
    if (njobs != jobs_out) {
        typeof(jobs[0]) *j = &jobs[jobs_out & 255]; u32 v, t = j->at; int more = 0;
        for (int k = 0; k < 6; k++, t = j->at) {
            more = 0; if (t >= rom_end) break;
            switch (j->kind) {
            case 0: if (reads_like_code(t, 0)) later(t); break;
            case 1: v = code32(t); j->at = t + 4; if (v == 0) more = 1; else if (reads_like_code(v, 0)) later(v), more = 1; break;
            case 2: case 3: v = j->base + (s16)code16(t); j->at = t + 2; if (t < j->stop && v != j->base && reads_like_code(v, 0)) { if (v > t && v < j->stop) j->stop = v; later(v); more = 1; } break;
            case 4: { u32 o = code16(t); if (o >> 8 == 0x60 || o == 0x4ef9 || o == 0x4efa) { later(t); j->at = t + (o == 0x4ef9 ? 6 : o >> 8 == 0x60 && o & 0xff ? 2 : 4); more = 1; } else if (j->left == 512 && reads_like_code(t, 0)) later(t); break; }
            }
            if (!more || !--j->left) { jobs_out++; return 1; }
        }
        if (!more) jobs_out++;
        return 1;
    }
    // at last: pointers anywhere, to places behind the end of something
    if (scan_at + 4 >= rom_end) {
        // after that, what lies behind the end of known code: games keep their routines side by side
        block_t *b = 0; for (int k = 0; k < 32 && (b = walk(0)); k++) {
            u32 pc = b->pc + b->len; if (b->pc & 1 || b->pc >= rom_end || pc + 16 >= rom_end || !ends_before(pc)) continue;
            for (int z = 0; z < 8 && (code16(pc) == 0 || code16(pc) == 0xffff || code16(pc) == 0x4e71); z++) pc += 2;
            if (!find(pc) && reads_like_code(pc, 1)) later(pc);
        }
        return b || soon[0].in != soon[0].out;
    }
    for (int k = 0; k < 256 && scan_at + 4 < rom_end; k++, scan_at += 2) {
        u32 w = code32(scan_at); if (w < 0x200 || w >= rom_end || w & 1) continue;
        if (ends_before(w) && reads_like_code(w, 1)) later(w);
    }
    return 1;
}

// ---- making a block ----
static void flush_icache(void *a, u32 len) {
    data_cache_hit_writeback(a, len); inst_cache_hit_invalidate(a, len);
}
// Code in work RAM that a game writes into while it runs: an instruction whose operand has kept changing is left to
// the interpreter, a stretch whose instructions have kept changing too.
#define VARIES 256
static __attribute__((section(".bss.apart"))) struct { u16 pc, op; } vary[VARIES]; static u32 vary_at[32]; static int nvary;     // (vary_at: a bit for each place that may be in the list)
static u32 churn_pc[256]; static u8 churn[256];
static int varies(u32 pc, u16 op) { if (!(vary_at[pc >> 6 & 31] >> (pc >> 1 & 31) & 1)) return 0; for (int k = 0; k < nvary; k++) if (vary[k].pc == (u16)pc && vary[k].op == op) return 1; return 0; }
static int churned(u32 pc) { int h = pc >> 1 & 255; return churn[h] >= 3 && churn_pc[h] == (pc & ~1); }
// The start of each 16 KB is kept from most translated code (see new_thunk).
// Those pieces of the buffer are used too, in a row of their own (lane 1): for code that was found ahead and may never run,
// and when the rest is full.
static u32 hot; static int lane; int jit_want_lane; static u32 *lcp[2], *cp_end;
static u16 first_in[8 * 64 * 16];           // of each KB of code, the first block that starts there, plus one
#define LANE(a) (((u32)(a) & 0x3fff) < hot)
static u8 thunks_in[2][8 * 64 * 16 / 8];     // of each KB of a lane, whether thunks are there
static u32 *side_thunks;                    // the next one in lane 1
#define SPARE_THUNKS 0xc000                 // some at the end of the buffer for when a part has no room for more: long unrolled code asks for hundreds before it can be stopped (Red Zone)
static u32 *pack_from, *pack_end, *pack_thunks;     // see jit_pack(): the newest stretches there, up to the KB with their thunks; the next one there
#define KB_OF(a) ((u32)(a) / 1024 - (u32)code_base / 1024)
#define IS_THUNK(a) ((u32 *)(a) >= code_base && (u32 *)(a) < code_end && (thunks_in[LANE(a)][KB_OF(a) / 8] >> (KB_OF(a) & 7) & 1))
static void thunks_at(u32 a) { thunks_in[LANE(a)][KB_OF(a) / 8] |= 1 << (KB_OF(a) & 7); }
// (the KB in which one lane goes over into the other is lane 1's: for lane 0 the next one stands for it)
static u32 kb_slot(u32 a) { return KB_OF(a) + (!LANE(a) && hot & 1023 && (a & 0x3c00) == (hot & 0x3c00)); }
static block_t *block_at(u32 *a) {          // whose code this is
    static block_t *was; static u32 *upto; static u32 gen; int l = LANE(a), k;
    if (was && gen == jit_flushes && a >= was->start && a < upto && LANE(was->start) == l) return was;      // (another lane's code may lie in between)
    block_t *b = parts[PART_OF(a)].last[l], *next = 0;
    if (b->start > a) {
        u32 kb = kb_slot((u32)a); while (!first_in[kb] || blocks[first_in[kb] - 1].start > a) kb--;
        for (k = first_in[kb], b = &blocks[k - 1]; ; k++) if (LANE(blocks[k].start) == l) { if (blocks[k].start > a) break; b = &blocks[k]; }
        next = &blocks[k];
    }
    upto = next ? next->start : a + 1; was = b; gen = jit_flushes; return b;
}
static u32 side_size;
u32 jit_code_used(void) {
    u32 n = 0; parts[here].lcp[0] = lcp[0]; parts[here].lcp[1] = lcp[1]; parts[here].thunk_lo = thunk_lo;
    for (struct part *p = parts; p < parts + nparts; p++) { u32 a = (u8 *)p->lcp[0] - (u8 *)p->base, b = (u8 *)p->lcp[1] - (u8 *)p->base; n += a / 0x4000 * (0x4000 - hot) + b / 0x4000 * hot + ((u8 *)p->end - (u8 *)p->thunk_lo); }
    return n;
}
static int clearing;
static int side_left(void) { return (u8 *)(marks - nmarks) - (u8 *)(blocks + nblocks); }
// What a lane leaves free before `to` holds no old code: jit_pack() reads from each stretch to the next one.
static void clear_up_to(int l, u32 to) {
    u32 a = (u32)lcp[l], o = a & 0x3fff, end = (a & ~0x3fff) + (l ? hot : 0x4000); if (l ? o >= hot : o < hot) return;
    if (end > to) end = to; memset(lcp[l], 0, end - a);
}
// sets lane, its lcp and cp_end to what is free of it; 0: it's full
static int take_lane(int l) {
    u32 a = (u32)lcp[l], from = l ? 0 : hot, to = l ? hot : 0x4000, o = a & 0x3fff;
    if (o < from) a += from - o; else if (o + 1024 > to) a = (a & ~0x3fff) + 0x4000 + from;
    if (l ? hot < 2048 || a >= (u32)parts[here].end : (a & ~0x3fff) + (ahead ? 0x4000 : 0x8000) > (u32)thunk_lo) return 0;       // (the last piece is for the thunks of what runs)
    if (a > (u32)lcp[l]) clear_up_to(l, a);
    lane = l; lcp[l] = (u32 *)a; cp_end = (u32 *)((a & ~0x3fff) + to); return 1;
}
// ---- loops that fill or copy into the video memory (bulk.c) ----
// d: clocks a turn << 16 | clocks the first instruction needs left; words a turn << 16 | instructions << 8 | register read from << 3 |
// counter; for each instruction: where it takes the value (0 a register, 1 memory, 2 the next word) << 8 | long 0x80 |
// always the data port 0x40 | register << 3 | address register, and in the upper half what is added to that; and the value.
// Rows of move (An)+,(Am), as games write colours and patterns with: all but the last in one go if Am is the data port (vdp.c).
// n: An | Am << 3 | how many << 6 | long << 12 | clocks of one << 16
extern int jit_row_c(u32 n) __attribute__((weak)); extern void jit_row(void);
#define MAY_ROW(op) (((op) & 0xe1f8) == 0x2098)
static RARE int row_of(const ins_t *t, int n) {
    u16 op = t->op; int k = 1; if (!jit_row_c || (op & 7) == (op >> 9 & 7)) return 0;
    while (k < n && t[k].op == op && t[k].kind == K_NORMAL) k++;
    return k < 4 ? 0 : k;
}
extern void jit_bulk_c(const u32 *d) __attribute__((weak)); extern void jit_bulk(void);
static u32 bulkers[256]; static int nbulkers;
static int is_bulker(u32 pc) { for (u32 h = pc >> 1 & 255; bulkers[h]; h = (h + 1) & 255) if (bulkers[h] == pc) return 1; return 0; }
static u32 bulk[36]; static int bulk_more; static u32 bulk_to;       // the clocks of what is in front of the stretch
// Many games ask before each word whether the chip's queue is full: btst #0,status / bne back, or with the status in a data register
// first. How many instructions that is, 0: none. *word: where the status is read from, as in the words of bulk[].
static int asks_full(const ins_t *t, int n, u32 *word, int *reg) {
    u32 op = t->op; int m = op >> 3 & 7, k = 1; *reg = -1; if (n < 2 || t->vary) return 0;
    if ((op & 0xffc0) == 0x800) { if (code16(t->pc + 2) & 7) return 0; }
    else if ((op & 0xf1c0) == 0x3000 && m) {
        *reg = op >> 9 & 7; k = 2; u32 q = t[1].op; if (t[1].vary) return 0;
        if (!(q == 0x800 + *reg && (code16(t[1].pc + 2) & 31) == 8) && !(q == 0x240 + *reg && code16(t[1].pc + 2) == 0x100)) return 0;
    } else return 0;
    u32 off = t->pc + (k == 1 ? 4 : 2); if (k >= n || t[k].kind != K_COND || t[k].op >> 8 != 0x66 || t[k].pc + 2 + (t[k].op & 0xff ? (s8)t[k].op : (s16)code16(t[k].pc + 2)) != t->pc) return 0;
    if (m == 2) *word = op & 7; else if (m == 5) *word = (op & 7) | code16(off) << 16; else if ((op & 63) == 0x39 && (code32(off) & 0xfffffc) == 0xc00004 && !(k == 1 && code32(off) & 1)) *word = 0x40; else return 0;
    return k + 1;
}
// If such a loop starts here, or goes on here behind its question: where it ends. It has to be one stretch, whatever is there already.
static RARE u32 asking_loop2(u32 pc) {
    static ins_t t[12]; u32 p = pc, ask; int n = 0, asks = 0, reg;
    do { look(p, &t[n]); t[n].vary = 0; p += t[n].len; if (t[n].kind > K_COND) return 0; } while ((t[n++].op & 0xfff8) != 0x51c8 && n < 12);
    if ((t[n - 1].op & 0xfff8) != 0x51c8) return 0;
    u32 to = p - 2 + (s16)code16(p - 2);
    if (to != pc) {
        if (to > pc || to < pc - 14) return 0;
        u32 q = to; int k = 0; for (ins_t f[3]; k < 3 && q < pc; k++) { look(q, &f[k]); f[k].vary = 0; q += f[k].len; if (q == pc) asks = asks_full(f, k + 1, &ask, &reg) == k + 1; }
    } else for (int k = 1; k < n - 1 && !asks; k++) asks = asks_full(t + k, n - k, &ask, &reg);
    return asks ? p : 0;
}
static inline u32 asking_loop(u32 pc) {
    u32 op = code16(pc); return op >> 13 != 1 || ((op >> 6 & 7) != 2 && (op >> 6 & 7) != 5 && (op & 0xfc0) != 0x3c0) ? 0 : asking_loop2(pc);       // (no word written)
}
#define KIND_OF(x) ((x) >> 8 & 3)
static int bulk_find(const ins_t *t, int n) {       // words of bulk[]; 0: it isn't one
    if (!jit_bulk_c || n < 2 || n > 17 || t[n - 1].kind != K_COND || (t[n - 1].op & 0xfff8) != 0x51c8 || t[0].vary) return 0;
    u32 to = t[n - 1].pc + 2 + (s16)code16(t[n - 1].pc + 2); static ins_t front[3]; int before = 0;
    bulk_to = to; if (to != t[0].pc) {                // the question is in front: a stretch of its own, as it goes back to itself
        u32 q = to; if (to >= t[0].pc || to < t[0].pc - 14) return 0;
        while (before < 3 && q < t[0].pc) look(q, &front[before]), front[before].vary = 0, q += front[before++].len;
        if (q != t[0].pc) return 0;
    }
    bulk_more = 0; int count = t[n - 1].op & 7, from = 0, words = 0, known = 1, asks = 0, all = 0, wrote_at = -1, reg = -1; u32 *o = bulk + 2, ask = 0;
    if (before) {
        if ((asks = asks_full(front, before, &ask, &reg)) != before || reg == count) return 0;
        known = ask & 0x40 || (chip_regs >> (ask & 7) & 1 && ((chip_at[ask & 7] + ((s32)ask >> 16)) & 0x1d) == 4);
        for (int k = 0; k < before; k++) all += front[k].cyc;
    }
    #define DATA_PORT(a) (chip_regs >> (a) & 1 && !(chip_at[a] & 0x1c))
    for (int k = 0; k < n - 1; k++) {
        if (!asks && (asks = asks_full(t + k, n - k, &ask, &reg))) {
            if (reg == count) return 0;
            if (!(ask & 0x40)) known &= chip_regs >> (ask & 7) & 1 && ((chip_at[ask & 7] + ((s32)ask >> 16)) & 0x1d) == 4;
            for (int q = 0; q < asks; q++) all += t[k + q].cyc;
            k += asks - 1; continue;
        }
        if (wrote_at < 0) wrote_at = all;
        all += t[k].cyc; u32 op = t[k].op, m = op >> 3 & 7, a = op >> 9 & 7, x, len = 2; if (t[k].kind != K_NORMAL || t[k].vary || (op >> 12 != 2 && op >> 12 != 3)) return 0;
        int l = op >> 12 == 2; o[1] = 0;
        if (m == 0) { if ((op & 7) == count) return 0; x = (op & 7) << 3; }
        else if (m == 3) { if (from && from != 8 + (op & 7)) return 0; from = 8 + (op & 7); x = 0x100; }
        else if ((op & 0x3f) == 0x3c) { x = 0x200; o[1] = l ? code32(t[k].pc + 2) : code16(t[k].pc + 2); len = l ? 6 : 4; }
        else return 0;
        if ((op >> 6 & 7) == 2) x |= a, known &= DATA_PORT(a); else if ((op >> 6 & 7) == 5) x |= a | code16(t[k].pc + len) << 16, known = 0; else if ((op >> 6 & 7) == 7 && a == 1 && (code32(t[k].pc + len) & 0xffffff) == 0xc00000) x |= 0x40; else return 0;
        o[0] = x | l << 7; words += 1 + l; o += 2;
    }
    n = (o - bulk) / 2; if (n < 2) return 0;
    for (int k = 0; k < n - 1; k++) if (reg >= 0 && KIND_OF(bulk[2 + k * 2]) == 0 && (int)(bulk[2 + k * 2] >> 3 & 7) == reg) return 0;
    for (int k = 0; k < n - 1; k++) if (from && !(bulk[2 + k * 2] & 0x40) && 8 + (bulk[2 + k * 2] & 7) == from) return 0;
    if (!known && !is_bulker(t[0].pc)) return 0;
    bulk[1] = words << 16 | (n - 1) << 8 | from << 3 | count; if (!asks) return 2 * n;
    bulk[1] |= 0x8000; o[0] = ask; o[1] = wrote_at; if (before) for (int k = 0; k < before; k++) bulk_more += front[k].cyc;
    return 2 * n + 2;
}
static int is_cleared(void);
static int hidden = -1;       // see jit_hide()
const u8 *jit_window_at(u32 a) { const u8 *w = win[a >> 19]; return w && (int)(a >> 19) != hidden ? w + (a & 0x7ffff) : 0; }
void jit_flush(void), jit_next(void);
// Who jumps into a part from a newer one, so that he can be made to ask again when it is cleared (the third word of an exit
// still says where it goes). Lowest bit: whether the part he lies in has been cleared an odd number of times.
struct links { struct links *next; u32 n, at[30]; }; static struct links *link_pool, *link_free; static u32 link_room;
static void links_reset(void) { link_free = 0; for (u32 k = 0; k < link_room; k++) link_pool[k].next = link_free, link_free = &link_pool[k]; }
static int is_newer(int a, int b) { int x = front - a, y = front - b; return around ? (x < 0 ? x + nparts : x) < (y < 0 ? y + nparts : y) : a > b; }     // (will be cleared later)
static int note_link(u32 *from, const void *to) {       // 0: no room
    int f = PART_OF(from), p = PART_OF(to); if (!is_newer(f, p)) return 1;
    struct links *l = parts[p].links; if (!l || l->n == 30) { if (!(l = link_free)) { jit_want_flush |= 1; return 0; } link_free = l->next; l->next = parts[p].links; l->n = 0; parts[p].links = l; }
    l->at[l->n++] = (u32)from | (parts[f].age & 1); return 1;
}
static block_t *end_of(int p) { return &blocks[p == here ? nblocks : parts[p].n]; }
static void empty_part(struct part *a) { a->n = a->walked[0] = a->walked[1] = a->first; a->marks = a->marks0; a->lcp[0] = a->lcp[1] = a->base; a->thunk_lo = a->end; a->side_thunks = 0; a->last[0] = a->last[1] = 0; a->links = 0; a->age++; }
static void enter_part(int p) {
    struct part *a = &parts[p]; here = p; nblocks = a->n; nmarks = a->marks; blocks[nblocks].mark = nmarks; lcp[0] = a->lcp[0]; lcp[1] = a->lcp[1]; thunk_lo = a->thunk_lo; side_thunks = a->side_thunks; last_mem = 0;
}
static void leave_part(void) { struct part *a = &parts[here]; a->n = nblocks; a->marks = nmarks; a->lcp[0] = lcp[0]; a->lcp[1] = lcp[1]; a->thunk_lo = thunk_lo; a->side_thunks = side_thunks; }
// Before the oldest part is cleared, what the others have left is used up: jit_pack() leaves a part when lane 0 is full.
static int has_room(void) { return side_left() >= 1024 && (take_lane(jit_want_lane) || take_lane(!jit_want_lane)); }
static RARE void find_room(void) {
    int next = front + 1; if (next == nparts) next = 0;
    if (nparts > 2 && !ahead && (around || !next)) {
        leave_part(); for (int p = front; p != next; p = p ? p - 1 : nparts - 1) { enter_part(p); if (has_room()) return; }
        enter_part(front);
    }
    jit_next(); take_lane(0);
}
static inline void take_room(void) { if (!has_room()) find_room(); }
int jit_odd = 5; static u8 odd_seen[1024];     // (odd: a stretch that can stop anywhere)
// Such a stretch can be entered at each of its instructions too, so most don't need one of their own: where they lie, by address.
#define INSIDES 1024
static struct inside { u32 pc, *to; } *insides;
#define warmth jit_warmth
static int clearing = -1, clear_at;       // (see clear_some: the part that is being cleared, -1: none; how far)
u8 warmth[0x4000]; int jit_warm = WARM, jit_made;      // see get()
void jit_flush(void) {
    debugf("jit: flush after %d stretches, %d marks, %lu of %d KB\n", nblocks, nmarks, jit_code_used() >> 10, ((u8 *)code_end - (u8 *)code_base) >> 10);
    memset(win_blocks, 0, sizeof win_blocks); jit_want_flush &= BAD; changed = 0; ways_gone();
    memset(hash, 0, sizeof hash); around = 0; clearing = -1; pack_from = pack_end = pack_thunks = 0; memset(thunks_in, 0, sizeof thunks_in); memset(first_in, 0, sizeof first_in);
    for (int i = 0; i < nparts; i++) empty_part(&parts[i]); links_reset(); front = behind = 0; clearing = -1; enter_part(0);
    spare_thunks = parts[nparts - 1].end; for (u32 a = (u32)spare_thunks; a < (u32)code_end; a += 1024) thunks_at(a & ~1023), thunks_at(a | 1023); if (hot & 1023) for (u32 a = (u32)spare_thunks; a < (u32)code_end; a += 0x4000) thunks_at(a + hot), thunks_at(a + hot - 4); memset(at_place, 0, sizeof at_place); memset(reach, 0, 16384);
    memset(warmth, 0, sizeof warmth); for (int i = 0; i < 0x4000; i++) jit_table[i].pc = 1;       // odd: never looked up
    memset(soon, 0, sizeof soon); if (jit_flushes && (was_wary || !jit_wary)) hunt = 0; was_wary = jit_wary; njobs = jobs_out = 0; memset(listed, 0, sizeof listed); memset(lived, 0xff, sizeof lived); memset(odd_seen, 0, sizeof odd_seen); memset(insides, 0, INSIDES * sizeof *insides); nvary = 0; memset(vary_at, 0, sizeof vary_at); memset(churn, 0, sizeof churn);
    jit_flushes++;
}

// A write to the VDP's control port can stop the 68000 for long (DMA) or let an interrupt in, so a
// stretch ends behind it. Where the address is in a register, that's known once it has happened.
static u32 enders[1024], may_end; static int nenders;      // (may_end: a bit for each 32nd of them, as every instruction is looked for)
static int ends_here(const ins_t *i) {
    u16 op = i->op; int r = op >> 12, x = op >> 9 & 7;
    if (chip_regs >> x & 1 && (r == 2 || r == 3) && ((op >> 6 & 7) == 2 || (op >> 6 & 7) == 5) && (chip_at[x] + ((op >> 6 & 7) == 5 ? (s16)code16(i->pc + i->len - 2) : 0) & 0x1c) == 4) {
        // (values that only set up a copy or where to write don't end it)
        if ((op & 0x3f) != 0x3c) return 1;
        for (int k = 0; k < (r == 2 ? 2 : 1); k++) { u16 v = code16(i->pc + 2 + k * 2); if ((v & 0xc000) == 0x8000 ? (v & 0x7f00) < 0x200 : v & 0x80) return 1; }
        return 0;
    }
    if (r >= 1 && r <= 3 && (op >> 6 & 7) == 7) { int rx = op >> 9 & 7; u32 a = rx == 1 ? code32(i->pc + i->len - 4) : (u32)(s16)code16(i->pc + i->len - 2); if (rx < 2 && (a & 0xfffffc) == 0xc00004) return 1; }
    if (may_end >> (i->pc >> 1 & 31) & 1) for (u32 h = i->pc >> 1 & 1023; enders[h]; h = (h + 1) & 1023) if (enders[h] == i->pc) return 1;
    return 0;
}
// The instruction cache holds 16 KB, each place of memory in one place of it. The functions that run at every
// line interrupt lie at the start of it (src/hot.txt, up to jit_hot_end), and translated code stays out of there.
static void added(block_t *b) {
    at_place[b->pc >> 6 & 8191].start |= 1u << (b->pc >> 1 & 31); if (b->len) { at_place[b->pc >> 6 & 8191].row |= 1u << (b->pc >> 1 & 31); u8 *l = &reach[b->pc >> 1 & 16383]; int n = b->len >> 1; if (n > 255) n = 255; if (n > *l) *l = n; }
    u16 *f = &first_in[kb_slot((u32)b->start)]; if (!*f) *f = b - blocks + 1; parts[here].last[lane] = b; lcp[lane] = cp; blocks[nblocks].mark = nmarks; }
// for: the code that goes there, which must not push it out of the instruction cache
static void back_to(int p);
static u32 *new_thunk(const u32 *from) {
    int was = here, p = PART_OF(from); if (p < nparts && p >= 0 && is_newer(p, was)) { back_to(p); u32 *n = new_thunk(from); back_to(was); return n; }      // (never in an older part, which is cleared sooner)
    u32 t = (u32)thunk_lo;
    if (from >= pack_from && from < pack_end && pack_thunks < pack_end + 256) { t = (u32)pack_thunks; pack_thunks += 16; return (u32 *)t; }
    // They come closer to the code while more of that goes to lane 1: then they go there too, a KB at a time. (Nothing may
    // stop here: the place that needs one is running.)
    if (t < ((u32)lcp[0] & ~0x3fff) + 0x8000) {
        if (!((u32)side_thunks & 1023)) {
            u32 a = ((u32)lcp[1] + 1023) & ~1023; if ((a & 0x3fff) + 1024 > hot) a = (a & ~0x3fff) + 0x4000;
            if (hot < 2048 || a >= (u32)parts[here].end) {
                if (code_end - spare_thunks < SPARE_THUNKS / 8) jit_want_flush |= 1;
                assertf(spare_thunks < code_end, "no room for a call"); spare_thunks += 16; return spare_thunks - 16;
            }
            clear_up_to(1, a); memset((u32 *)a, 0, 1024); thunks_at(a); lcp[1] = (u32 *)(a + 1024); side_thunks = (u32 *)a;
        }
        t = (u32)side_thunks; side_thunks += 16; return (u32 *)t;
    }
    do { t = (t - 64) & ~63; if ((t & 0x3fff) < hot) t = (t & ~0x3fff) - 64; } while (((t - (u32)from + 128) & 0x3fff) < 192);
    thunks_at(t); return thunk_lo = (u32 *)t;
}
#ifdef SPIKE
u32 jit_t; static block_t *compile2(u32 pc);
static block_t *compile(u32 pc) { u32 t = TICKS_READ(); block_t *b = compile2(pc); jit_t += TICKS_READ() - t; return b; }
#define compile compile2
#endif
// The place of an instruction inside a stretch from the cartridge that is there: its number, its code, the clocks before it.
typedef struct { block_t *of; int nth, cyc, at; } place_t;
static u32 *code_of(block_t *o, int nth, int at) {
    // the word behind an access that has become a call lies in there
    u32 *to = o->start + at; if (nth && to[-1] >> 26 == 2 && to[0] == 0) { u32 *th = (u32 *)(((u32)code_base & 0xf0000000) | (to[-1] & 0x3ffffff) << 2); if (IS_THUNK(th)) to = th + 8; }
    return to;
}
// (Not into a loop that waits: at its end it counts on having asked just now. An interrupt between the question and the branch may have
// changed the answer, and the wait would go on to the next event all the same.)
static int middle(u32 pc, place_t *r) {
    for (u32 s = pc - 2; s >= pc - 200 && s < pc; s -= 2) {
        u32 near = at_place[s >> 6 & 8191].row << (31 - (s >> 1 & 31)); if (!near) { s &= ~63; continue; }      // none here or below
        for (; (s32)near >= 0; near <<= 1) s -= 2;
        if (s < pc - 200) break;
        if (s + 2 * reach[s >> 1 & 16383] <= pc && reach[s >> 1 & 16383] < 255) continue;      // (most of them end before it)
        block_t *o = find(s); if (!o || !o->len || o->idle || s + o->len <= pc) continue;
        const u32 *m = &marks[-o->mark]; int at = *m & 0x7fff, cyc = 0, k = 0; u32 p = s + STEP(*m);
        for (;; p += STEP(*m)) { k++; m--; at += *m & 255; cyc += *m >> 7 & 0xfe; if (p >= pc) break; }
        if (p != pc || *m >> 15 & 1 || *m >> 31) continue;
        r->of = o; r->nth = k; r->cyc = cyc; r->at = at; return 1;
    }
    return 0;
}
// Games with long unrolled rows (Duke Nukem 3D's walls) enter them at many places. If a stretch that is there already
// goes over this one, a small one that gives back the clocks of the part left out and jumps into it will do.
u32 jit_middles;
static block_t *small_one(u32 pc, place_t *q);
static block_t *enter_middle(u32 pc, ins_t *t, int n, place_t *at) {
    for (int k = 0; k < n; k++) {               // a loop gets its own
        u16 op = t[k].op; if (t[k].kind != K_COND && !(t[k].kind == K_END && (op & 0xff00) == 0x6000)) continue;
        if (t[k].pc + 2 + ((op & 0xf000) == 0x6000 && op & 0xff ? (s8)op : (s16)code16(t[k].pc + 2)) == pc) return 0;
    }
    return small_one(pc, at);
}
static block_t *small_one(u32 pc, place_t *q) {
    place_t at = *q; block_t *o = at.of, *b = &blocks[nblocks++]; w(pc | 1); u32 *start = cp, *to = code_of(o, at.nth, at.at); int first = o->first - at.cyc;
    b->pc = pc; b->len = 0; b->start = cp; b->mark = nmarks; b->ways = 0; b->src = (u16 *)to; b->used = 1; b->redo = b->through = b->gone = 0; b->more = o->more; o->more = b;
    w(HEAD(first)); b->miss = cp; jmp(to); addiu(CYC, CYC, at.cyc); nop();        // (room for ask_again())
    flush_icache(start, (u8 *)cp - (u8 *)start);
    block_t **h = &hash[pc >> 1 & (HASH - 1)]; b->next = *h; *h = b; jit_blocks++; jit_middles++; added(b); return b;
}
// Loops that wait, of the kinds that idle_loop() doesn't know (wait.c). One is found from where the 68000 is at the end of the
// shown lines, picture after picture; a place that each of its turns jumps to is made again with a call to jit_wait in front.
#define WAITS 32
extern void jit_wait(void);
#define TURNS 8
static struct { u32 pc; u16 rest; u8 fails; u8 span; s32 worth; } waits[WAITS]; static struct { wait_t w; u8 apart[1024 - sizeof(wait_t)]; } turn[TURNS + 2] PLACE(turn); static int nwaits; static u8 wait_known[1024];
static u8 short_ones[WAITS], streak[WAITS];
u8 jit_quiet[32];       // by the 68000's address: how many times jit_wait goes on without asking
#define QUIET_AT(pc) jit_quiet[(pc) >> 1 & 31]
static int wait_no(u32 pc) { int k = 0; while (k < nwaits && waits[k].pc != pc) k++; return k; }
// does this stretch wait in a way that idle_loop() knows, going back to its start at the end?
static int idles(ins_t *t, int n) {
    ins_t *i = &t[n - 1]; u16 op = i->op; u32 to;
    if ((op & 0xf000) == 0x6000) to = i->pc + 2 + (op & 0xff ? (s8)op : (s16)code16(i->pc + 2));
    else if (op == 0x4ef9) to = code32(i->pc + 2); else if (op == 0x4ef8) to = (s16)code16(i->pc + 2); else return 0;
    return to == t[0].pc && idle_loop(t, n);
}
// (Called where compile() would call something anyway: it and what lies behind it have to keep their places in the instruction cache.)
static __attribute__((noinline)) int stops_here(ins_t *i) {
    if (!at_odd(i->pc, i)) return ends_here(i);
    i->kind = K_STEPEND, i->uses = i->sets = fALL, i->cyc = i->dyn = 0; return 1;
}
// Where a branch goes, for compile(). A loop that waits as long as the video chip's queue is full: straight on, as the next word waits just
// as long by itself (full_loop in vdp.c). move status,Dn; btst #8,Dn; bne, or btst #0,status; bne, with the address in or by an
// address register, or fixed. (cyc is 0 behind a call of jit_idle, which leaves these to us.)
static __attribute__((noinline)) void branch_exit(u32 pc, int cyc) {
    if (pc & 1) { emit_exit(pc, cyc); return; }         // (data that was taken for a program)
    u32 op = code16(pc), by = op >> 3 & 7, reg = op & 7, len = by == 2 ? 0 : by == 5 ? 2 : 4, at = pc + 2, end; int q = 0;
    if (by != 2 && by != 5 && (op & 0x3f) != 0x39) goto plain;
    if ((op & 0xf1c0) == 0x3000) { at += len; if (code16(at) != (0x800 | (op >> 9 & 7)) || (code16(at + 2) & 31) != 8) goto plain; end = at + 4; at -= len; }
    else if ((op & 0xffc0) == 0x800 && !(code16(at) & 7)) { at += 2; end = at + len; }
    else goto plain;
    if ((code16(end) & 0xff00) != 0x6600 || end + 2 + (s8)code16(end) != pc) goto plain;
    if (cyc) {      // is it that branch that we come from?
        while (q < nexits && !(exits[q].at && exits[q].pc == pc && exits[q].at + 1 + (s16)*exits[q].at == cp)) q++;
        if (q == nexits) goto plain;
        u32 is = block_pc & ~1; ins_t i; for (int k = 0; k < exits[q].nth; k++) look(is, &i), is += i.len;
        if (is != end) goto plain;
    }
    if (by == 7) li(AT, code32(at)); else addiu(AT, AR(reg), by == 5 ? (s16)code16(at) : 0);
    sll(AT, AT, 8); li(V1, 0xc0000400); u32 *no = cp; w(BNE(AT, V1)); nop(); emit_exit(end + 2, cyc - 2); patch(no, cp);
plain: emit_exit(pc, cyc);
}
// ---- results that are written over ----
// In most games every third result of a byte or word instruction is written over by one of the next few, and the three words that put
// it into the data register's low part are for nothing: `move.w (a0),d0; add.w d0,d0; add.w d1,d0`. Nobody may come in or stop
// in between then. What an instruction reads of the data registers (3 bits each: 1 a byte, 2 a word, 3 the long) and which one it writes; 0:
// it calls something, needs RA, or isn't known here.
typedef struct { u32 reads; s8 d, size, ok; } part_t;
static void reads(part_t *p, int n, u32 size) { n *= 3; if ((p->reads >> n & 7) < size) p->reads = (p->reads & ~(7u << n)) | size << n; }
#define READS(n, size) reads(p, n, size)
static int part_ea(part_t *p, int ea, int sz, u32 at) {
    int m = ea >> 3, n = ea & 7; if (!m) { READS(n, sz + 1); return 1; }
    if (m == 6 || ea == 0x3b) { u32 x = code16(at); if (!(x >> 15)) READS(x >> 12 & 7, x & 0x800 ? 3 : 2); return 1; }
    if (ea == 0x38 || ea == 0x39) { u32 a = const_ea(ea, at) & 0xffffff; return a < 0x400000 || a >= 0xe00000; }
    return ea <= 0x3c;
}
static __attribute__((noinline)) int part_new(const ins_t *i, part_t *p) {
    int op = i->op, r = op >> 12, sz = op >> 6 & 3, rx = op >> 9 & 7, ea = op & 63, m = ea >> 3, n = ea & 7, up = op >> 8 & 1; u32 at = i->pc + 2;
    p->reads = 0; p->d = -1; p->size = 0; if (i->kind != K_NORMAL || i->vary || loads(i)) return 0;
    { u32 was = chip_regs; chip_regs = 0; chips_guess(i); chips_after(i); int is = chip_regs; chip_regs = was; if (is) return 0; }
#define WRITES(n, z) (p->d = (n), p->size = (z))
    switch (r) {
    case 0:
        if (ea == 0x3c || (up && m == 1) || rx == 7) return 0;
        if (up || rx == 4) {
            if (up) READS(rx, 1); else at += 2;
            if (m) return part_ea(p, ea, 0, at);
            if (sz) return 0;
            READS(n, up ? 3 : (code16(i->pc + 2) & 31) < 8 ? 1 : (code16(i->pc + 2) & 31) < 16 ? 2 : 3); return 1;
        }
        if (sz == 3) return 0;
        if (m) return (rx == 6 || (sz < 2 && (rx < 2 || rx == 5))) && part_ea(p, ea, sz, at + (sz == 2 ? 4 : 2));
        READS(n, sz + 1); if (rx != 6) WRITES(n, sz + 1); return 1;
    case 1: case 2: case 3: {
        int dm = op >> 6 & 7; sz = r == 1 ? 0 : r == 3 ? 1 : 2; if ((op & 0x1f8) == 0x98) return 0;
        if (!part_ea(p, ea, sz, at)) return 0;
        if (!dm) WRITES(rx, sz + 1); else if (dm > 1) return part_ea(p, dm << 3 | rx, sz, at + ea_len(ea, sz));
        return 1;
    }
    case 4:
        if (up) return sz == 3 && (ea == 0x39 || part_ea(p, ea, 2, at));
        if (rx == 4 && sz == 3 && !m) { READS(n, 2); WRITES(n, 3); return 1; }
        if (sz == 3 || (rx == 4 && sz != 1 && m) || rx > 5 || !rx) return 0;
        if (rx == 4 && !m) { if (sz != 2 && sz != 1 && sz != 3) return 0; READS(n, sz == 1 ? 3 : 1); WRITES(n, sz == 1 ? 3 : 2); return 1; }
        if (rx == 1) { if (m) return part_ea(p, ea, sz, at); WRITES(n, sz + 1); return 1; }
        if (!part_ea(p, ea, rx == 4 ? 2 : sz, at)) return 0;
        if (!m && rx < 4) WRITES(n, sz + 1);
        return 1;
    case 5: if (sz == 3 || (m && !part_ea(p, ea, sz, at))) return 0; if (!m) READS(n, sz + 1), WRITES(n, sz + 1); return 1;
    case 7: WRITES(rx, 3); return 1;
    case 9: case 13:
        if (sz == 3) return part_ea(p, ea, 1 + up, at);
        if ((op & 0x130) == 0x100) return 0;
        goto alu;
    case 11:
        if (sz == 3) return part_ea(p, ea, 1 + up, at);
        if ((op & 0x138) == 0x108) return 1;
        if (!up) { READS(rx, sz + 1); return part_ea(p, ea, sz, at); }
        goto alu;
    case 8: case 12:
        if (sz == 3) { if (r == 8) return 0; READS(rx, 2); if (!part_ea(p, ea, 1, at)) return 0; WRITES(rx, 3); return 1; }
        if ((op & 0x130) == 0x100 && m < 2) return 0;
    alu:
        READS(rx, sz + 1); if (!part_ea(p, ea, sz, at)) return 0;
        if (!up) WRITES(rx, sz + 1); else if (!m) WRITES(n, sz + 1);
        return 1;
    case 14: if (sz == 3 || op & 0x20 || ((op >> 3 & 3) == 2 && rx != 1)) return 0; READS(n, sz + 1); WRITES(n, sz + 1); return 1;
    }
    return 0;
}
// As one word: reads, d << 24, size << 28, ok << 30. Most of them are the same for each instruction with that first word.
static int lazy_reg; static u32 parts_of[65]; static int nparts_of;
static __attribute__((noinline)) u32 part_ask(const ins_t *i) {
    part_t p; int ok = part_new(i, &p); u32 op = i->op, h = LOOKED(op), v = !ok ? 0 : p.reads | (p.d & 15) << 24 | p.size << 28 | 1u << 30;
    if (looked[h].op == op && op >> 12 && !i->vary && (op & 0x38) < 0x30 && (op >> 14 || (op >> 6 & 7) < 6)) looked_part[h] = v | 1u << 31;
    return v;
}
static inline u32 part_of(const ins_t *t, int k) {
    while (nparts_of <= k) {
        const ins_t *i = &t[nparts_of]; u32 op = i->op, h = LOOKED(op), v = looked_part[h];
        parts_of[nparts_of++] = (s32)v < 0 && looked[h].op == op && !i->vary ? v : part_ask(i);
    }
    return parts_of[k];
}
static inline int may_lazy(u32 op) {      // it may write a byte or a word to a data register
    u32 r = op >> 12; if (r == 1 || r == 3) return !(op & 0x1c0); if ((op & 0xfff8) == 0x4880) return 1;
    return 0x7b31 >> r & 1 && (op >> 6 & 3) < 2 && (r == 14 || !(op & 0x38) || (r >= 8 && !(op & 0x100)));
}
// If what t[k] puts into a data register's low part is written over before anybody can see it: by which instruction, else 0.
static int lazy(const ins_t *t, int k, int n, const u8 *label) {
    if (chip_regs || jit_wary || !may_lazy(t[k].op)) return 0;
    u32 p = part_of(t, k); int d = lazy_reg = p >> 24 & 15; u32 size = p >> 28 & 3; if (!(p >> 30 & 1) || d > 7 || size > 2) return 0;
    for (int j = k + 1; j < n && j < k + 7 && !label[j]; j++) {
        p = part_of(t, j); if (!(p >> 30 & 1) || (p >> d * 3 & 7) > size) return 0;
        if ((p >> 24 & 15) == d) return (p >> 28 & 3) >= size ? j : 0;
    }
    return 0;
}

static RARE u32 *write_row(u32 op, int cyc, int m) {        // for m of them; the way around the single ones, to be patched
    int a = AR(op >> 9 & 7); u32 *no, *out; fence();
    sll(V0, a, 8); srl(V0, V0, 10); lui(V1, 0x30); no = cp; w(BNE(V0, V1)); nop(); clock_on();
    li(AT, (op & 7) | (op >> 9 & 7) << 3 | m << 6 | (op >> 12 == 2) << 12 | cyc << 16); jal(jit_row); nop(); clock_off(); out = cp; w(BNE(AT, ZR)); nop(); patch(no, cp); return out;
}
// Before what is made from work RAM: is it still the same? (at/v0/v1/a0 are free at a stretch's start.)
static RARE void write_check(const ins_t *t, int n, u32 pc, u32 words) {
    u32 vb = 0xffff0000 | (pc & 0xffff), k = 0; static u8 skip[260]; memset(skip, 0, words);
    if (nvary) for (int q = 0; q < n; q++) if (varies(t[q].pc, t[q].op)) memset(skip + (t[q].pc - pc) / 2 + 1, 1, t[q].len / 2 - 1);
    li(A0, vb);
    while (k < words) {         // (behind each branch the next word is read already)
        u32 o = k * 2;
        if (skip[k]) { k++; continue; }
        if (!((vb + o) & 3) && k + 1 < words && !skip[k + 1]) { IT(LW, V0, A0, o); li(V1, code32(pc + o)); k += 2; }
        else { IT(LHU, V0, A0, o); li(V1, code16(pc + o)); k++; }
        while (k < words && skip[k]) k++;
        src_miss[nsrc_miss++] = cp; w(BNE(V0, V1)); if (k == words) nop();
    }
}
static RARE void write_idle(u32 pc, int cyc) {
    addiu(CYC, CYC, -cyc); li(V1, idle_mask); if (idle_reg) addiu(AT, idle_reg, idle_off); else li(AT, idle_off);
    if (idle_with) andi(V0, DR(idle_with - 1), 0xffff), or_(V1, V1, V0);
    jal(jit_idle); li(V0, cyc); branch_exit(pc, 0);
}
static RARE void write_bulk(int nbulk, int cyc) {
    addiu(CYC, CYC, -cyc); u32 *a = cp; nop(); nop(); jal(jit_bulk); nop(); if (bulk_more) emit_exit(bulk_to, 0); else jmp(block_code), nop();
    u32 *d = cp; cp = a; lui(AT, (u32)d >> 16); ori(AT, AT, (u32)d & 0xffff); cp = d;
    for (int q = 0; q < nbulk; q++) w(bulk[q]);
}
static RARE void vary_in(ins_t *i) {
    if (vary_can(i)) i->vary = 1; else { i->kind = i->kind == K_NORMAL || i->kind == K_STEP ? K_STEP : K_STEPEND; i->uses = i->sets = fALL; i->cyc = i->dyn = 0; }
}

static ins_t the_ins[65] PLACE(jit.a) __attribute__((aligned(16))); static u8 live_in[65] PLACE(jit.b), label[65] PLACE(jit.b);        // (label: a branch further up goes there)
static u32 the_end; static int goes_through; static block_t *there;
// Is this the start of a short loop that waits, of which there is a stretch for the rest (an interrupt has come back into it)?
static __attribute__((noinline, section(".text.asks"))) int whole_wait(ins_t *t, int n, u32 p) {
    while (n < 6) { look(p, &t[n]); p += t[n].len; n++; if (t[n - 1].kind == K_COND || t[n - 1].kind == K_END) return idles(t, n); if (t[n - 1].kind != K_NORMAL) break; }
    return 0;
}
// First what the stretch consists of, and which flags count. How many instructions; 0: something that is there will do (there)
static __attribute__((noinline)) int gather(u32 pc, int single, int max) {
    ins_t *t = the_ins; int n = 0; u32 p = pc;
    // (nothing in the stretch over this one goes back, so there is no loop to look for)
    place_t over; int within = !in_ram && !single && !jit_wary && wait_no(pc) == nwaits && middle(pc, &over);
    if (within && over.of->through && over.of->pc + over.of->len > pc + 24) { there = small_one(pc, &over); return 0; }
    int through = 1, whole = 0;
    u32 row = single || in_ram || jit_wary ? 0 : asking_loop(pc);
    while (n < max) {
        look(p, &t[n]); if (in_ram && nvary && varies(p, t[n].op)) vary_in(&t[n]);
        if (!single) chips_guess(&t[n]);
        p += t[n].len; n++;
        if (t[n - 1].kind == K_END || t[n - 1].kind == K_STEPEND || stops_here(&t[n - 1])) break;
        if (!single) chips_after(&t[n - 1]);
        if (row) { if (p >= row) break; continue; }
        if (!single && !whole && find(p) && !(n < 6 && (wait_no(pc) < nwaits || (!in_ram && idle_loop(t, n) && (whole = whole_wait(t, n, p)))))) break;      // (games jump into the middle of long rows of instructions; a short wait has to be in one)
        // an endless or backward conditional loop ends the stretch
        if (t[n - 1].kind == K_COND) {
            u16 op = t[n - 1].op; u32 tgt = t[n - 1].pc + 2 + ((op & 0xf000) == 0x6000 && op & 0xff ? (s8)op : (s16)code16(t[n - 1].pc + 2));
            if (tgt < p) through = 0;
            if (tgt == pc) break;
        }
    }
    if (within && n >= 2) { there = enter_middle(pc, t, n, &over); if (there) return 0; }
    if (hunt && !in_ram && !single) for (int k = 0; k < n; k++) hunt_in(&t[k]);
    // flags, from the end backwards
    int live = fALL;
    for (int k = n - 1; k >= 0; k--) {
        ins_t *i = &t[k]; label[k] = 0;
        if (i->kind == K_COND) {
            u16 op = i->op; u32 tgt = i->pc + 2 + ((op & 0xf000) == 0x6000 && op & 0xff ? (s8)op : (s16)code16(i->pc + 2));
            int l, to = k + 1; while (to < n && t[to].pc < tgt) to++;
            if (tgt > i->pc && to < n && t[to].pc == tgt) l = live_in[to], label[to] = !in_ram && !jit_wary && !single; else l = live_at(tgt, 2);
            if (k == n - 1) live = live_at(i->pc + i->len, 2);
            live |= l;
        } else if (k == n - 1) {
            if (i->kind == K_NORMAL || i->kind == K_STEP) live = in_ram ? fALL : live_at(p, 2);      // (in work RAM it mostly ends here because what follows keeps changing)
            else { u32 to = goes_to(i->pc, i->op); if (!(to & 1)) live = live_at(to, 2); }
        }
        i->need = live & i->sets; live_in[k] = (live & ~i->sets) | i->uses; if (single) { live = live_in[k]; continue; }
        // a compare right before its branch is folded into it
        int fz = 0;
        if (k > 0 && !(jit_wary && bases(i)) && ((i->op >> 12 == 6 && (i->op >> 8 & 15) > 1) || ((i->op & 0xf0c0) == 0x50c0)) && ((i->op >> 8 & 15) < 8 || (i->op >> 8 & 15) >= 12) && (i->op >> 8 & 15) > 1) {
            u16 q = t[k - 1].op;
            fz = t[k - 1].kind == K_NORMAL && ((q >> 12 == 11 && (!(q & 0x100) || (q >> 6 & 3) == 3 || (q & 0x138) == 0x108)) || (q & 0xff00) == 0x0c00);
        }
        live = (live & ~i->sets) | (fz ? 0 : i->uses);
        if (fz) { t[k - 1].need = live & t[k - 1].sets; }
    }
    the_end = p; goes_through = through; return n;
}

static block_t *compile(u32 pc) {
    ins_t *t = the_ins; int most = jit_max_insns;
    again: take_room(); cp = lcp[lane];
    // an odd address: one that can stop behind any instruction, for when there are too few clocks left for a whole one
    int single = pc & 1; pc &= ~1;
    in_ram = (pc & 0xffffff) >= 0xe00000; int chips = !single && !ahead; chips_now(chips); if (ahead && !single && !in_ram) chips_ahead(pc); u32 chips_first = chip_regs;
    int n = gather(pc, single, single ? 12 : most); if (!n) return there;
    if (!ahead && jit_warm == WARM && (jit_made += n) >= 40) jit_warm = WARM_LATE;
    u32 p = the_end; int through = goes_through, tail = t[n - 1].kind;

    if (!in_ram) w(pc | 1);
    block_t *b = &blocks[nblocks++]; b->pc = pc | single; b->len = p - pc; b->start = cp; b->mark = nmarks; b->more = 0; b->miss = 0; b->src = 0; b->used = !ahead; b->redo = b->idle = b->gone = 0; b->through = through && !single && (n == most || t[n - 1].kind == K_END) && !((t[n - 1].op & 0xff00) == 0x6000 || (t[n - 1].op & 0xfffe) == 0x4ef8);
    u32 *start = cp; block_pc = pc | single; nexits = 0; nways = 0; way_last = start; nsrc_miss = 0; last_mem = 0; is_logic = 0; fused = 0; top16 = top8 = 0; tops = tops_from = 0;
#define FITS(words) if (cp_end - cp < (words) + 96) goto again_next      // (nothing is written over the end: other code may be there)
    if (in_ram) {
        FITS(b->len / 2 * 4 + b->len / 4 + 16);
        // a block made from work RAM first checks that its source is still the same
        b->code = cp;
        write_check(t, n, pc, b->len / 2);
    }
    block_code = cp; if (!in_ram) b->code = cp;
    if (nwaits && !single && wait_no(pc) < nwaits && !idles(t, n)) { li(AT, pc); jal(jit_wait); nop(); }
    // the last instruction must find clocks left, as if they were counted one by one
    int first = 1; b->first = 1; if (!single) for (int k = 0; k < n - 1; k++) first += t[k].cyc + (t[k].kind == K_STEP ? 134 : t[k].dyn);
    b->first = first; if (in_ram || cp != start) w(carry(pc)); w(HEAD(first));
    chips_now(chips); if (ahead) chip_regs = chips_first; int lazy_to = 0, lazy_d = 0; nparts_of = 0; int cyc = 0, row_end = -1, seen = 0, pend = 0; u32 *stop[16], *at = start, *row_out = 0;
    for (int k = 0; k < n; k++) {
        ins_t *i = &t[k]; u16 op = i->op; int ea = op & 63; addr_t a; FITS(0); if (!single) chips_guess(i);
        if (single && k) { addiu(CYC, CYC, -cyc); cyc = 0; stop[k] = cp; w(carry(i->pc)); w(HEAD(1)); }
        if (row_out && k == row_end) { fence(); last_mem = 0; patch(row_out, cp); row_out = 0; top16 = top8 = 0; tops_from = k; }
        if (label[k]) {
            // a branch from further up comes straight here: the clocks of what it leaves out go back (its mark says how far it goes)
            fence(); last_mem = 0; if (!fused) is_logic = 0; top16 = top8 = 0; tops_from = k;
            if (!fused) for (int q = 0; q < nexits; q++) if (exits[q].pc == i->pc && cyc >= exits[q].cyc && exits[q].at) { u32 *e = exits[q].at; exits[q].at = 0; *e += *e >> 26 == 1 ? 2 << 16 : 16u << 26; e[1] = 9u << 26 | CYC << 21 | CYC << 16 | (cyc - exits[q].cyc); patch(e, cp); marks[-(b->mark + exits[q].nth)] |= (k - exits[q].nth) << 21; }
        }
        nth_ins = k; tops = !single; ins_code[k & 15] = cp;
        xpc = i->pc + 2; cyc_b = cyc; int mid = !!fused || (k && k <= lazy_to); if (is_logic) for (int q = k; q < n && !mid; q++) if (t[q].uses) mid = 1; else if (t[q].sets) break;
        marks[-nmarks] = (pend & 0x7f ? 1u << 31 : 0) | (!i->dyn && (i->kind == K_NORMAL || (i->kind == K_COND && op >> 12 == 6))) << 20 | i->len / 2 << 16 | mid << 15 | (k && !single ? t[k - 1].cyc << 7 : 0) | (cp - at); assertf(k == 0 || (cp - at < 256 && !(t[k - 1].cyc & 1)), "mark %d %d", cp - at, t[k - 1].cyc); at = cp; nmarks++; cyc += i->cyc;
        if (single && jit_wary) pend &= 0x80; look_at(pend, 0, i->pc); seen |= pend; pend = 0;
        if (i->kind == K_NORMAL) {
            if (jit_wary) { int b = bases(i) & ~seen; if (b && is_tagged(i->pc)) mask_now = 1; else look_at(b, 0, 0), seen |= b; pend = loads(i); seen &= ~pend; pend &= 0x80; }
            else pend = loads(i);
        } else if (i->kind == K_STEP) { pend = loads(i); seen &= ~pend; }
        switch (i->kind) {
        case K_NORMAL:
            if (MAY_ROW(op) && !single && k > row_end && !i->vary && (row_end = row_of(i, n - k))) { row_out = write_row(op, i->cyc, row_end - 1); row_end += k - 1; } else if (k > row_end) row_end = -1;
            if (k && k <= lazy_to) lazy_in = lazy_d, DR(lazy_d) = RA;
            if (k >= lazy_to && !single && !in_ram && (lazy_to = lazy(t, k, n, label))) lazy_out = lazy_d = lazy_reg;
            vary_now = i->vary; emit(i, k + 1 < n && !single ? &t[k + 1] : 0, cyc); vary_now = mask_now = 0;
            if (lazy_in >= 0) DR(lazy_in) = REAL(lazy_in);
            lazy_in = lazy_out = -1;
            if (!single) chips_after(i);
            break;
        case K_STEP: is_logic = fused = 0; step_interp(i->pc);
            clock_off(); break;
        case K_STEPEND:
            step_interp(i->pc); jmp(jit_leave_nopc); nop(); break;
        case K_COND: {
            u32 tgt = i->pc + 2 + ((op & 0xf000) == 0x6000 && op & 0xff ? (s8)op : (s16)code16(i->pc + 2));
            if (op >> 12 == 6) {
                u32 c = cond(op >> 8 & 15), slot = 0;
                // The last word of the instruction before goes behind the branch, if that doesn't need it and nobody comes in between.
                // (Not where the branch stays in here: that place is for its clocks then.)
                int q = k; while (q && !label[q] && !(marks[-(b->mark + q)] & 0xff)) q--;      // (instructions without a word of their own in front of the branch: nobody stops there either)
                if (!single && q && cp == at && (tgt <= i->pc || tgt >= p) && last_label != cp && last_mem != cp - 1 && !label[q] && moves_behind(cp[-1], cp[-2], c)) { slot = *--cp; for (; q <= k; q++) marks[-(b->mark + q)] |= 1u << 31; }
                fence(); exits[nexits++] = (exit_t){ cp, tgt, cyc - (op & 0xff ? -2 : 2), k }; w(c); w(slot);
            } else {                            // DBcc
                int cc = op >> 8 & 15, d = DR(op & 7); u32 *skip = 0;
                if (cc != 1) { u32 c = cond(cc); fence(); skip = cp; w(c); nop(); }
                // the low word counts down; the branch looks at the word before it
                andi(V0, d, 0xffff);
                if (tgt > i->pc) { addiu(V1, d, -1); to_dreg(op & 7, V1, 1); exits[nexits++] = (exit_t){ cp, tgt, cyc - 2, k }; w(BNE(V0, ZR)); nop(); }        // (its slot may be needed)
                else {              // a word that isn't 0 leaves the upper half alone; when it is, that is put right behind the branch
                    fence(); exits[nexits++] = (exit_t){ cp, tgt, cyc - 2, k }; w(BNE(V0, ZR)); addiu(d, d, -1);
                    lui(V1, 1); addu(d, d, V1);
                }
                addiu(CYC, CYC, -2);            // it has run out
                if (skip) patch(skip, cp);
            }
            fused = 0; last_mem = 0;
            break;
        }
        case K_END:
            if (op >> 12 == 6) {
                u32 tgt = i->pc + 2 + (op & 0xff ? (s8)op : (s16)code16(i->pc + 2));
                if (op & 0x100) push_const(i->pc + i->len);
                else if (!single && idles(t, n)) { exits[nexits++] = (exit_t){ cp, tgt, cyc }; w(BEQ(ZR, ZR)); nop(); break; }
                emit_exit(tgt, cyc);
            } else if (op == 0x4e75) {
                IT(LWL, AT, AR(7), 0); IT(LWR, AT, AR(7), 3); addiu(AR(7), AR(7), 4); exit_jump(cyc);
            } else if (op == 0x4e73) {
                if (cyc != 20) addiu(CYC, CYC, 20 - cyc); li(AT, i->pc); fence(); jmp(jit_rte); nop();
            } else {
                int jsr = !(op & 0x40); u32 tgt = 0; int known = 0;
                if (ea == 0x39) tgt = code32(xpc), known = 1; else if (ea == 0x38) tgt = (s16)code16(xpc), known = 1;
                else if (ea == 0x3a) tgt = xpc + (s16)code16(xpc), known = 1;
                if (known && !jsr && !single && idles(t, n)) { exits[nexits++] = (exit_t){ cp, tgt, cyc }; w(BEQ(ZR, ZR)); nop(); break; }
                if (known) { if (jsr) push_const(i->pc + i->len); emit_exit(tgt, cyc); }
                else {
                    raw_ea = 1; a = ea_addr(ea, 2, V0); raw_ea = 0; addiu(V0, a.base, a.off);
                    if (jsr) push_const(i->pc + i->len);
                    or_(AT, V0, ZR); exit_jump(cyc);
                }
            }
            break;
        }
    }
    look_at(pend, AT, t[n - 1].pc + t[n - 1].len);
    if (tail == K_NORMAL || tail == K_STEP || tail == K_COND) emit_exit(p, cyc);
    int idle = b->idle = tail != K_STEP && !single && idle_loop(t, n);      // (b->idle without an exit to the start too: md_looks() asks)
    int nbulk = tail == K_COND && !single ? bulk_find(t, n) : 0; if (nbulk) bulk[0] = (cyc - 2 + bulk_more) << 16 | (first + bulk_more);
    for (int k = 0; k < nexits; k++) {
        if (!exits[k].at) continue;
        FITS(0); patch(exits[k].at, cp);
        if (exits[k].pc == pc && idle && !single) {
            write_idle(pc, exits[k].cyc);
        } else if (exits[k].pc == (bulk_more ? bulk_to : pc) && nbulk && !single) {
            FITS(nbulk + 16); write_bulk(nbulk, exits[k].cyc);
        } else branch_exit(exits[k].pc, exits[k].cyc);
    }
    if (single) {
        // (not where the flags of the one before are still open, and not for the last few)
        if (!in_ram && !jit_wary) for (int k = 1; k < n - 3; k++) if (!(marks[-(b->mark + k)] >> 15 & 1)) insides[t[k].pc >> 1 & (INSIDES - 1)] = (struct inside){ t[k].pc | 1, stop[k] };
    }
    if (0) {
    again_next:         // too long for what is left of its piece: once more in the next one
        if (((u32)(start - !in_ram) & 0x3fff) == (lane ? 0 : hot)) most = n / 2;
        nblocks--; nmarks = b->mark; memset(start, 0, (u8 *)cp_end - (u8 *)start); lcp[lane] = cp_end; pc |= single; goto again;
    }
    if (in_ram) {       // changed: tell C, which drops the block and leaves
        FITS(4); for (int q = 0; q < nsrc_miss; q++) patch(src_miss[q], cp);
        b->miss = cp; li(AT, pc | single); jmp(jit_leave_stale_entry()); nop();
    }
    flush_icache(start, (u8 *)cp - (u8 *)start);
    if (in_ram) { FITS(b->len / 4); b->src = (u16 *)cp; for (u32 k = 0; k < b->len; k += 2) b->src[k / 2] = code16(pc + k); cp += (b->len + 3) / 4; }
    block_t **h = &hash[pc >> 1 & (HASH - 1)]; b->next = *h; *h = b;
    jit_blocks++; if ((pc & 0xffffff) < 0x400000) win_blocks[(pc & 0xffffff) >> 19] = 1;
    b->ways = nways; for (int k = 0; k < nways; k++) marks[-nmarks++] = ways[k];
    chip_regs = 0; added(b); return b;
}

#undef compile
// Making a block costs as much as interpreting its instructions a hundred times, and a scene's start is full of code
// that runs once. So the interpreter takes a stretch the first few times. Once 40 instructions have been made in a frame, only what runs
// far more often is made in the rest of it (jit_warm): a frame that is late costs more than a slower loop, and the next frame makes the others.

// A slice of time can end behind any instruction, and the next one goes on there. Three of four stretches made while
// games ran were for such places in the middle of one that is there already: those have to come up more often first.
int jit_warm_mid = 3, jit_warm_step = 3;      // (step: a visit that comes from recompiled code costs more than one within cold.S)
static u8 *warm_at(u32 pc) { return &warmth[(pc >> 1 ^ pc >> 15) & 0x3fff]; }
#define STOPS 256
static struct { struct stop { u32 pc, gen, regs; block_t *of; int nth, at, sum; } at[STOPS]; u8 apart[9984 - STOPS * 28]; } stop_table;      // (what lies behind them keeps its place in the data cache that it had with 64)
#define stops stop_table.at      // the last places asked for, to find them again
// (wary: a stretch counts on having looked at the address registers further up, so they must be the same as then)
static u32 address_regs(void) { u32 h = 0; for (int k = 8; k < 15; k++) h = (h << 5 | h >> 27) ^ cpu68k.r[k]; return h; }
static struct stop *in_middle(u32 pc) {
    if ((pc & 0xffffff) >= 0xe00000) return 0;
    struct stop *q = &stops[pc >> 1 & (STOPS - 1)]; if (q->pc == pc && q->gen == jit_flushes && !q->of->gone && !q->of->idle) return jit_wary && q->regs != address_regs() ? 0 : q; if (jit_wary) return 0;
    place_t p; if (!middle(pc, &p)) return 0;
    q->pc = pc; q->gen = jit_flushes; q->of = p.of; q->nth = p.nth; q->at = p.at; q->sum = p.cyc; q->regs = 1; return q;
}
static int warm(u32 pc) {           // one more visit; 1: it's worth making
    u8 *w = warm_at(pc); if (*w == 255) return 1;
    if (*w >= jit_warm && !in_middle(pc)) { *w = 255; return 1; }
    if (*w >= jit_warm + jit_warm_mid) { *w = 255; return 1; }
    return 0;
}
// Behind an interrupt the 68000 is where the clocks ran out, as a rule, and that is still known: nobody has to look for it. Such
// places are anywhere, and hardly one comes twice, so they don't count as visits. (Jumps into the middle of a stretch do: q->regs.)
static inline struct stop *resume(u32 pc) {
    struct stop *q = &stops[pc >> 1 & (STOPS - 1)]; return q->pc != pc || q->regs || q->gen != jit_flushes || q->of->gone || q->of->idle || jit_wary ? 0 : q;
}
static void *get(u32 pc) {
    block_t *b = find(pc);
    if (!b) {
        if (pc & 1) { struct inside *q = &insides[pc >> 1 & (INSIDES - 1)]; if (q->pc == pc) return q->to; }
        if (pc & 1 && odd_seen[pc >> 1 & 1023] < jit_odd) { odd_seen[pc >> 1 & 1023]++; cpu68k.pc = pc & ~1; jit_one_step = 1; return jit_leave_nopc; }
        if (!(pc & 1) && (!warm(pc) || churned(pc))) { cpu68k.pc = pc; return jit_leave_nopc; }
        b = compile(pc);
    }
    b->used = 1; return b->code;
}
static int cold(u32 pc) {
    if (churned(pc)) return 1;
    if (find(pc)) return 0;
    if (warm(pc)) return 0;
    u8 *w = warm_at(pc); if (!*w) later_come(pc); *w += jit_warm_step;
    return 1;
}
// The part whose lane 1 is being filled with what was found ahead. (Nothing runs meanwhile.) 0: enough of them are full
static int to_behind(int eighths) {
    int was = here; leave_part();
    for (; behind < nparts - (nparts > 1); behind++) {
        enter_part(behind); if (behind * part_size + (u8 *)lcp[1] - (u8 *)parts[behind].base >= nparts * part_size / 8 * eighths) break;
        if (side_left() >= 1024 && take_lane(1)) return 1;
    }
    enter_part(was); return 0;
}
static void back_to(int p) { if (here != p) leave_part(), enter_part(p); }
// A line interrupt cuts in anywhere, and then the kind of a stretch is needed that can stop behind each instruction. With
// everything else done, those are made ahead too, where they take nobody's place.
static int odd_step(void) {
    for (block_t *b; (b = walk(1)); ) {
        if (b->pc & 1 || (b->pc & 0xffffff) >= 0x400000 || find(b->pc | 1) || find(b->pc) != b) continue;
        int was = here; if (!to_behind(4)) return 0;
        ahead = jit_want_lane = 1; compile(b->pc | 1); jit_want_lane = ahead = 0; back_to(was); return 1;
    }
    return 0;
}
// (It leaves room for what the game asks for itself: once all is full, the oldest is thrown away, and what still runs of that
// has to be made again. Of a small game all there is fits.) What comes first is likely to run most and gets lane 0, up to
// five of the eight parts; the rest goes to lane 1, for which it goes through the parts again (`behind`).
// Where the 68000 was already (came), it will be again, so that gets lane 0 up to seven of the eight.
static int ahead_lane(int k, int came) {      // -1: nowhere
    u32 most = part_size / 8 * (came ? 7 : k ? 4 : 5);
    u32 main = (u8 *)lcp[0] - (u8 *)parts[here].base, spare = (u8 *)lcp[1] - (u8 *)parts[here].base;
    if (here != front) return -1;
    if (around) return spare <= part_size / 2 && side_left() >= side_size / nparts / 2 ? main > most : -1;
    if ((here * part_size + main) / nparts < most) { if (side_left() >= 1024 && take_lane(0)) return 0; if (nparts > 1) { jit_next(); return 0; } }
    return to_behind(!k || rom_end <= 0x100000 ? 7 : hunt ? 4 : 2) ? 1 : -1;
}
static int clear_ahead(void);
int jit_ahead(void) {                // one stretch; 0: nothing to do
    if (jit_want_flush) return 0;
    for (int k = 0; k < 2; k++) while (soon[k].in != soon[k].out) {
        u32 pc = soon[k].pc[soon[k].out % SOON]; int came = pc & 1; pc -= came; if (!win[pc >> 19] || find(pc) || (came && in_middle(pc))) { soon[k].out++; continue; }
        int was = here, l = ahead_lane(k, came); if (l < 0) return clear_ahead();
        soon[k].out++;
        ahead = 1; jit_want_lane = l; compile(pc); jit_want_lane = ahead = 0; if (l && !around) back_to(was);
        return 1;
    }
    if (around) return clear_ahead();
    if (hunt) { ahead = 1; int more = hunt_step(); ahead = 0; if (more) return 1; }
    return odd_step() || clear_ahead();
}
// before the game starts: what can be found of it
// Games that keep something in the upper byte of an address register: they are translated for that from the start (see
// jit_wary). Without this all code is made again when it is noticed, and if a new scene begins just then that costs up to 20
// pictures (F1 World Championship, HardBall 3). By the checksum in the header; another game with the same one only gets slightly slower.
static const u16 with_flags[] = {
    0x0585, 0x0762, 0x0e9b, 0x0f81, 0x2191, 0x2c04, 0x2ddc, 0x3183, 0x3a03, 0x3de6, 0x3e67, 0x49ba, 0x4e4d, 0x5dda,
    0x5e34, 0x7270, 0x727b, 0x7596, 0x7e65, 0x8093, 0x80f5, 0x8109, 0x84a4, 0x8705, 0x8900, 0x8da9, 0x9a5c, 0x9b77,
    0x9f57, 0xa557, 0xa8d2, 0xad22, 0xb1aa, 0xb2e9, 0xb4fa, 0xc0af, 0xc23b, 0xc2db, 0xd723, 0xd92d, 0xde77, 0xe9b1,
    0xed16, 0xf2b7, 0xf403, 0xf93a, 0xfdad
};
void jit_first(u32 bytes, u32 ticks) {
    for (int k = 0; k < sizeof with_flags / 2; k++) if (code16(0x18e) == with_flags[k]) jit_wary = 1;
    hunt = 1; rom_end = bytes < 0x400000 ? bytes : 0x400000; scan_at = 0x200; u32 t = TICKS_READ(); ahead = 1;
    later(code32(4)); for (int k = 2; k < 64; k++) if (code32(k * 4) < rom_end) later(code32(k * 4)); ahead = 0;
    while (TICKS_READ() - t < ticks && jit_ahead());
    debugf("jit: %d stretches, %lu KB ahead in %lu ms, scan at %lx\n", nblocks, jit_code_used() >> 10, (TICKS_READ() - t) / 46875, scan_at);
}
extern u32 cold_run(m68k_t *cpu, const u16 *at, u32 pc); static int hidden;
static __attribute__((noinline)) void run_cold(void) {        // until translated code is there
    // Long unrolled code: where a stretch would end is a place to begin too, or each turn would only add one. So is the first instruction of
    // each 128 bytes, for loops that come in somewhere else each time.
    // What is left to C (most often a chip's turn) takes long: where that has come by often enough, recompiled code is due from where this began.
    int row = jit_max_insns; u32 from = cpu68k.pc;
    for (u32 pc = from; cpu68k.cycles > 0; ) {
        if (cpu68k.irq && m68k_take_irq()) { cpu68k.cycles -= 56; return; }
        if (cpu68k.stopped) return;
        if (pc & 1) { cpu68k.cycles -= step68k(); return; }
        // most of it in cold.S, which stops at branches, after 128 bytes, and in front of what it doesn't know
        u32 p = pc & 0xffffff; const u8 *at = p >= 0xe00000 ? ram + (p & 0xffff) : p < 0x400000 && win[p >> 19] ? win[p >> 19] + (p & 0x7ffff) : 0;
        if (at && !spy && hidden < 0 && (p & 0xffff) < 0xff80) {
            u32 ends = cold_run(&cpu68k, (const u16 *)at, pc); pc = cpu68k.pc;
            if (ends) { if (JIT_ENT(pc).pc == pc || !cold(pc)) return; row = jit_max_insns; from = pc; continue; }
        }
        u32 op = code16(pc); int c = op == 0x4e73 || op == 0x46fc ? m68k_quick(op) : 0; ins_t i; i.op = op; i.pc = pc; int l = c || jit_wary || !(0x3214 >> (op >> 12) & 1) ? 0 : loads(&i); cpu68k.cycles -= c ? c : step68k(); look_c(l);
        if (!c) { u8 *n = warm_at(pc); if (*n < jit_warm) *n += jit_warm == WARM ? jit_warm_step : 20; else *warm_at(from) = 255; }
        u32 to = cpu68k.pc; if (jit_want_flush) return;
        if (!--row || to - pc > 10 || op >> 12 == 6 || (to ^ pc) >> 7) { if (JIT_ENT(to).pc == to || !cold(to)) return; from = to; if (!row) row = jit_max_insns; }
        pc = to;
    }
}
// from jit_link: the exit whose third word called us
static void *plan(block_t *o, int nth, int at, int sum, u32 pc);
// The clocks don't last for the whole stretch (jit_short: pc is odd). The first few times it stops in the middle; one that this happens
// to again and again gets a sister that can stop anywhere (get()).
// Whoever goes into the middle of a stretch goes past its look at the source (from work RAM): is it still the same?
static int same_source(const block_t *b) {
    u32 a = b->pc & 0xfffffe; if (a < 0xe00000 || !b->src) return 1;
    for (u32 k = 0; k < b->len; k += 2) if (b->src[k / 2] != code16(a + k)) return 0;
    return 1;
}
static void *stop_in(u32 pc) {
    if (jit_wary || find(pc)) return 0;
    struct inside *q = &insides[pc >> 1 & (INSIDES - 1)]; if (q->pc == pc) return 0;
    u8 *n = &odd_seen[pc >> 1 & 1023]; if (*n >= jit_odd) return 0;
    block_t *b = find(pc & ~1); void *c = b && b->len ? plan(b, 0, marks[-b->mark] & 0x7fff, 0, pc & ~1) : 0; if (c) ++*n;
    return c;
}
// On behind an interrupt, where the last stop was. 0: not known, or it is worth code of its own
static void *stop_again(struct stop *q) {
    if (!same_source(q->of)) { q->regs = 1; return 0; }
    if (cpu68k.cycles >= q->of->first - q->sum) { cpu68k.cycles += q->sum; return code_of(q->of, q->nth, q->at); }
    u8 *w = warm_at(q->pc); if (*w >= jit_warm + jit_warm_mid) { q->regs = 1; return 0; }
    void *c = plan(q->of, q->nth, q->at, q->sum, q->pc); if (c) ++*w; else q->regs = 1;
    return c;
}
static u32 way_of(u32 *site) {
    if (NEW_WAY(site).at == site) return NEW_WAY(site).to;
    block_t *b = block_at(site); int to = site - b->start; const u32 *m = &marks[-END_OF_MARKS(b)];
    for (u32 k = b->ways, top = 0; k; k--, m--) if (!(*m >> 24)) top = *m << 24; else { if (!(to -= *m >> 24)) return top | (*m & 0xffffff); top = 0; }
    assertf(0, "jit: no way out"); return 0;
}
// What nothing is made for yet, as most often in long rows of code: if it's in the middle of something that is there, in there at once.
// (Without this the same was found out in jit_go(), a way out and three more looks later. not_in: where there was nothing just now.)
static u32 not_in;
static void *into_middle(u32 pc) {
    u8 *w = warm_at(pc); if (cpu68k.cycles <= 0 || (*w & 3) >= jit_warm_step || *w == 255 || jit_wary || churned(pc)) return jit_leave_nopc;
    struct stop *q = in_middle(pc); if (!q) { not_in = pc; return jit_leave_nopc; }
    if (!*w) later_come(pc);
    *w += jit_warm_step;
    if (cpu68k.cycles >= q->of->first - q->sum) { cpu68k.cycles += q->sum; return code_of(q->of, q->nth, q->at); }
    void *c = plan(q->of, q->nth, q->at, q->sum, pc); return c ? c : jit_leave_nopc;
}
void *jit_do_link(u32 *site) {
    u32 pc = way_of(site), *age = &parts[PART_OF(site)].age, was = *age;
    void *code = get(pc); if (code == jit_leave_nopc && !(pc & 1)) return into_middle(pc);
    if (was == *age && code != jit_leave_nopc && note_link(site, code)) {
        *site = 3u << 26 | ((u32)code >> 2 & 0x3ffffff);        // (with ra, by which jit_moved knows who came)
        flush_icache(site, 4);
    }
    return code;
}
void jit_drop(u32 pc);
// The clocks don't last for what begins at head, the 68000's address `to` (bit 0 set)
void *jit_do_short(u32 to, u32 *head) {
    u32 *age = &parts[PART_OF(head)].age, was = *age; void *c;
    if (*head == OLD_HEAD) { block_t *b = block_at(head); cpu68k.pc = b->pc & ~1; jit_drop(b->pc); return jit_leave_nopc; }
    if ((c = stop_in(to))) return c;
    void *code = get(to); if (was == *age && code != jit_leave_nopc && head[-1] == to && note_link((u32 *)((u32)(head - 1) | 2), code)) head[-1] = (u32)code;
    return code;
}
void *jit_do_odd(u32 pc) { return get(pc); }
void *jit_lookup(u32 pc);
void *jit_do_moved(u32 *site, u32 nth) {
    const block_t *b = &blocks[nth]; if (site >= code_base && site < code_end && *site == (3u << 26 | ((u32)b->start >> 2 & 0x3ffffff))) return jit_do_link(site);
    return b->pc & 1 ? get(b->pc) : jit_lookup(b->pc);
}
void *jit_lookup(u32 pc) {
    struct stop *q = resume(pc); void *c;
    if (q && (c = stop_again(q))) return c;
    pc &= ~1; c = get(pc);
    if (c == jit_leave_nopc) return into_middle(pc);
    struct jit_ent *e = &JIT_ENT(pc); e->pc = pc; e->code = c; return c;
}
// The same for md_lines(), which tells the translated code of the lines to come (a loop that fills the video memory goes on over
// them: bulk.c)
void *jit_resume(u32 pc) { struct stop *q = resume(pc); return q ? stop_again(q) : 0; }
// a RAM block whose source changed
static u32 stale_code[8];
void *jit_leave_stale_entry(void) { return stale_code; }
// (Where that lies in an older part, as after jit_pack(), what stands here has to change when that is cleared.)
static void go(u32 *from, void *to) { note_link((u32 *)((u32)from | 2), to); from[0] = 2u << 26 | ((u32)to >> 2 & 0x3ffffff); from[1] = 0; flush_icache(from, 8); }
// What jit_pack() has moved, or what was made again, tells jit_moved which one it was, and whoever came by a linked exit goes to the new place
// at once from then on. (A jump from here to there stood in the way for good: Shinobi 3 spent a fifth of its time on them.)
static void has_moved(block_t *b) { u32 *at = b->start; at[0] = 2u << 26 | ((u32)jit_moved >> 2 & 0x3ffffff); at[1] = 0x34010000 | (b - blocks); flush_icache(at, 8); }      // (ori at, zero, its number)
// (three words: a stretch that is one jump has no more, and the word behind them names the next one's address)
static void ask_at(u32 *at, u32 pc) { u32 *save = cp; cp = at; lui(AT, pc >> 16); jmp(pc & 1 ? jit_ask_odd : jit_jump); ori(AT, AT, pc & 0xffff); cp = save; flush_icache(at, 12); }
// who jumps into the middle asks again from now on. (Not by way of jit_drop(): the entry may have been replaced already,
// and each jump to it had what took its place made again, thousands of times in Barbie Super Model.)
static void ask_again(block_t *q) {
    block_t **p = &hash[q->pc >> 1 & (HASH - 1)]; while (*p && *p != q) p = &(*p)->next; if (*p) *p = q->next;
    JIT_ENT(q->pc).pc = 1; q->more = 0;
    ask_at(q->start, q->pc);
}
// b: the part it lies in may be cleared while another block is made
#define AGE(b) parts[PART_OF((b)->start)].age
static void make_again(block_t **h) {       // h: where the hash has it
    block_t *b = *h; u32 *age = &AGE(b), was = *age, pc = b->pc; *h = b->next; b->gone = 1;
    for (block_t *q = b->more, *nx; q; q = nx) nx = q->more, ask_again(q);
    compile(pc); if (was == *age) { has_moved(b); JIT_ENT(pc).pc = 1; }
}
void jit_drop(u32 pc) {
    block_t **h = &hash[pc >> 1 & (HASH - 1)], *b, *last; int n = 1;
    while (*h && (*h)->pc != pc) h = &(*h)->next;
    if (!*h) return;
    b = *h; u32 *age = &AGE(b), was = *age;
    if ((b->pc & 0xffffff) < 0xe00000) {        // cartridge: made again, and so is who jumps into the middle of it
        make_again(h); return;
    }
    last = b; while (last->more) last = last->more, n++;
    if (n < 2 && !b->redo && last->miss) {      // some games switch between two versions: each tries the next one
        block_t *c = compile(pc); if (was != *age) return;
        for (last = b; last->more; ) last = last->more;
        hash[pc >> 1 & (HASH - 1)] = c->next; last->more = c; go(last->miss, c->code); return;
    }
    if (!b->redo) {
        // which operands differ from the earlier versions?
        u32 at[16]; int na = 0, same = 1;
        for (block_t *v = b; v && same; v = v->more) for (u32 o = 0; o < v->len; ) {
            ins_t i; look((pc & ~1) + o, &i);
            if (i.op != v->src[o / 2]) { same = 0; break; }
            for (u32 k = 2; k < i.len && o + k < v->len; k += 2) if (code16(i.pc + k) != v->src[(o + k) / 2]) {
                if (!varies(i.pc, i.op) && na < 16 && (!na || at[na - 1] != i.pc)) at[na++] = i.pc;
                break;
            }
            o += i.len;
        }
        if (same && na && nvary + na <= VARIES) for (int k = 0; k < na; k++) { u16 op = code16(at[k]); if (!varies(at[k], op)) { vary[nvary].pc = at[k]; vary[nvary++].op = op; vary_at[at[k] >> 6 & 31] |= 1u << (at[k] >> 1 & 31); } }
        else {
            int c = pc >> 1 & 255; if (churn_pc[c] != (pc & ~1)) churn_pc[c] = pc & ~1, churn[c] = 0;
            if (churn[c] < 3) churn[c]++;
            if (churn[c] == 3 && !(pc & 1)) { *h = b->next; go(b->code, last->miss); JIT_ENT(pc).pc = 1; return; }
        }
    }
    *h = b->next; compile(pc);     // the old code now always goes to the new block
    if (was != *age) return;
    has_moved(b); JIT_ENT(pc).pc = 1;
}
// ---- the busiest stretches, side by side ----
// Stretches lie in the order in which they were met. Two that take turns and share a place in the instruction cache read each
// other out of memory again and again (OutRunners' line interrupt: a sixth of a picture). So a timer looks now and then where
// the processor is, and the few KB of code where it is most move to one piece of the buffer, with a KB behind for their thunks.
u32 *jit_sample_at, jit_sample_step = ~0u; static u32 *samples, sample_gen; u32 jit_packs; int jit_share = 16;       // 8 KB, see jit_sampler in jit_entry.S
static void look_on(void) { C0_WRITE_COMPARE(TICKS_READ() + jit_sample_step); }     // (the RDK's handler gets one that comes right behind another interrupt)
void jit_look_around(int us) {              // every so many microseconds from now on; 0: no more
    disable_interrupts(); jit_sample_step = us ? TICKS_FROM_US(us) : ~0u;
    static u8 set; if (!set) set = 1, register_TI_handler(look_on);
    if (us) { sample_gen = jit_flushes; jit_sample_at = samples; }
    C0_WRITE_COMPARE(TICKS_READ() + jit_sample_step); C0_WRITE_STATUS(us ? C0_STATUS() | 0x8000 : C0_STATUS() & ~0x8000); enable_interrupts();
}
static u32 *home_of(u32 *a) { while (IS_THUNK(a)) a = (u32 *)*(u32 *)((u32)a | 0x3c); return a; }
static u32 extent(const block_t *b) {       // (a KB of thunks may lie behind it, before the next one)
    for (const block_t *q = b + 1, *e = end_of(PART_OF(b->start)); q < e; q++) if (LANE(q->start) == LANE(b->start)) {
        u32 a = ((u32)b->start | 1023) + 1; while (a < (u32)q->start && !IS_THUNK(a)) a += 1024;
        return (a < (u32)q->start ? a : (u32)q->start) - (u32)b->start;
    }
    return 0;
}
static u32 *pack_top;           // where the code there ends; what is behind it is free up to the thunks (old when pack_from and pack_end are 0)
static u32 size_of(const block_t *b) { u32 s = extent(b); return b->start >= pack_from && b->start < pack_end && s > (u32)((u8 *)pack_top - (u8 *)b->start) ? (u32)((u8 *)pack_top - (u8 *)b->start) : s; }
static struct { u32 from, len, to; } moves[80 + 64]; static int nmoves;
#define THUNKS_MOST 56
static u32 moved_to(u32 a) { for (int i = 0; i < nmoves; i++) if (a - moves[i].from < moves[i].len) return a - moves[i].from + moves[i].to; return a; }
static u32 target_of(u32 w) { return ((u32)code_base & 0xf0000000) | (w & 0x3ffffff) << 2; }
#define JUMPS(w) ((w) >> 27 == 1)
static int calls(u32 w, void (*f)(void)) { return w == (3u << 26 | ((u32)f >> 2 & 0x3ffffff)); }
// For the tests: a stretch that is to be made again, and one that is busy (made to be made again, it starts with a jump, and
// the timer can find the processor behind that too)
static void again_later(block_t *b); void jit_old(u32 pc) { block_t *b = find(pc); if (b) again_later(b); }
void jit_busy(u32 pc, int n) {
    block_t *b = find(pc); u32 a = b ? (u32)b->start : 0; if (b && *b->start >> 26 == 2) a = ((u32)code_base & 0xf0000000) | (*b->start & 0x3ffffff) << 2;
    while (b && n--) *jit_sample_at++ = a;
    if (b && !b->src && a == (u32)b->start) for (u32 *q = (u32 *)a; q < (u32 *)a + extent(b) / 4; q++) if (calls(*q, jit_link) || calls(*q, jit_bulk)) break; else if (*q >> 26 == 2 && IS_THUNK(target_of(*q)) && *q >> 6 & 1) *jit_sample_at++ = target_of(*q);        // (some of its thunks)
}
// between two pictures, when the 68000 isn't running; 0: nothing to gain, -1: look again
u32 *jit_unlate(void), jit_is_late;
struct late lates[64];
// How many of the looks found the processor in code that shares its place in the instruction cache with other code that is busy
// too, one of them translated: those push each other out all the time. Where code lies is chance, and such a pair can cost a fifth
// of a picture in any game, however light.
extern int z80_met __attribute__((weak)), z80_has(u32 a) __attribute__((weak));
static int in_the_way(int all) {
    static u32 most[512]; static s16 left[512]; int n = 0, z = 0; memset(left, 0, sizeof left);
    for (int i = 0; i < all; i++) { u32 a = samples[i] >> 5; int p = a & 511; if (!left[p]) most[p] = a, left[p] = 1; else left[p] += most[p] == a ? 1 : -1; }
    for (int i = 0; i < all; i++) { u32 a = samples[i], b = most[a >> 5 & 511] << 5; if (a >> 5 == b >> 5) continue; if (a - jit_code_lo < jit_code_hi - jit_code_lo || b - jit_code_lo < jit_code_hi - jit_code_lo) n++; else if (&z80_met && z80_has(a) && z80_has(b)) z++; }
    if (z * 100 > all) z80_met = 1;      // (the Z80's)
    return n;
}
// 16 KB for it that begin where the instruction cache does, in the newest part that has them (thunks go to lane 1 then)
static int pack_in; int jit_pack_skip;       // (the tests: so many of the newest parts count as full)
static u32 pack_room(void) {
    leave_part(); int p = here;
    for (int k = 0; k < nparts; k++) {
        struct part *a = &parts[p]; u32 at = ((u32)a->lcp[0] + 0x3fff) & ~0x3fff;
        if (k >= jit_pack_skip && at + 0x4000 <= (u32)a->thunk_lo && (u8 *)(marks - a->marks) - (u8 *)(blocks + a->n) >= 12 * 1024) { pack_in = p; return at; }
        if (!around && !p) break;
        p = p ? p - 1 : nparts - 1; if (p == (front + 1 == nparts ? 0 : front + 1)) break;
    }
    return 0;
}
int jit_pack(int full) {
    memset(lates, 0, sizeof lates); if (jit_is_late) { s32 c = cpu68k.cycles; jit_unlate(); cpu68k.cycles = c; }
    enum { MOST = 80 }; typedef struct { block_t *b; int n; u32 size; } busy_t; static busy_t h[MOST]; busy_t x;
    int nh = 0, all = jit_sample_at - samples, n = 0, out = 0, more = 0, way = in_the_way(all);
#ifndef QUIET
    debugf("jit: %d of %d looks in the way of others\n", way, all);
#endif
    if (!full && way * 40 < all) return 0;
    // what else is busy, by its place in the instruction cache (the Z80's code, ours), and how much of that the code moved together lies on
    static u16 taken[512], mine[96]; memset(taken, 0, sizeof taken); int meets = 0; u32 here_from = (u32)pack_from & ~31;
    for (int i = 0; i < all; i++) if (samples[i] >= jit_code_lo && samples[i] < jit_code_hi) samples[n++] = samples[i]; else taken[samples[i] >> 5 & 511]++;
    if (pack_from) {
        memset(mine, 0, sizeof mine); for (int i = 0; i < n; i++) if (samples[i] - here_from < sizeof mine / 2 * 32) mine[(samples[i] - here_from) >> 5]++;
        for (int k = 0; k < 96; k++) { int t = taken[(here_from >> 5) + k & 511]; meets += mine[k] < t ? mine[k] : t; }
    }
    int bad = meets * 24 > all;
    if (sample_gen != jit_flushes || jit_want_flush || hot < 2048 || n < all / jit_share || n < 64) return 0;
    u32 piece = pack_room();
    if (pack_from) for (block_t *b = &blocks[parts[PART_OF(pack_from)].first], *e = end_of(PART_OF(pack_from)); b < e && nh < MOST / 2; b++) if (b->start >= pack_from && b->start < pack_end) h[nh].b = b, h[nh].n = 1, h[nh++].size = size_of(b);
    for (int i = 0; i < n; i++) {
        u32 *a = home_of((u32 *)samples[i]); block_t *b = block_at(a); if (a < pack_from || a >= pack_end) out++;
        int k = 0; while (k < nh && h[k].b != b) k++;
        if (k == nh) { if (nh == MOST) continue; h[nh].b = b; h[nh].n = 0; h[nh++].size = size_of(b); }
        h[k].n++;
    }
    if (out < n / 4 && !bad) return 0;
    for (int i = 1; i < nh; i++) for (int k = i; k && h[k].n > h[k - 1].n; k--) x = h[k], h[k] = h[k - 1], h[k - 1] = x;
    // which of them, and who points at them
    static block_t **at[MOST]; u32 size = 0; int m = 0, calls_out = 0;
    for (int i = 0; i < nh; i++) {
        block_t *b = h[i].b, **p; if (!h[i].size || h[i].size > 1600 || b->start[0] >> 26 == 2) continue;      // (gone already, or to be made again)
        if (size + h[i].size + 4 > 0x4000 - hot - 1024) continue;
        for (p = &hash[b->pc >> 1 & (HASH - 1)]; *p && (*p)->pc != b->pc; p = &(*p)->next);
        if (b->len) while (*p && *p != b) p = &(*p)->more;
        if (*p != b) continue;
        int bulk = 0, k = 0; for (u32 *q = b->start, *e = b->src && b->len ? (u32 *)b->src : q + h[i].size / 4; q < e; q++) if (calls(*q, jit_bulk)) bulk = 1; else if (JUMPS(*q) && IS_THUNK(target_of(*q))) k++;
        if (bulk || calls_out + k > THUNKS_MOST) continue;      // (numbers between its instructions)
        calls_out += k;
        if (b->start < pack_from || b->start >= pack_end) more += h[i].n; at[m] = p; size += h[i].size + 4; h[m++] = h[i];
    }
    if (m < (bad ? 1 : 2) || (more < n / 4 && !bad)) return 0;             // (`more`: those that aren't together yet)
    // As far from the thunks as is best: there may be a place that the others leave free.
    u32 gap = 0; {
        memset(mine, 0, sizeof mine);
        for (int i = 0; i < n; i++) {
            u32 a = (u32)home_of((u32 *)samples[i]), to = 4; for (int k = 0; k < m; to += h[k++].size + 4) if (a - (u32)h[k].b->start < h[k].size) { mine[(to + a - (u32)h[k].b->start) >> 5]++; break; }
        }
        int best = 1 << 30; u32 lines = (size + 31) >> 5; for (u32 g = 0; (g + lines) * 32 <= 0x4000 - hot - 1024 || !g; g++) {
            int c = 0; for (u32 k = 0; k < lines; k++) { int t = taken[(0x3c00 >> 5) - g - lines + k]; c += mine[k] < t ? mine[k] : t; }
            if (c < best) best = c, gap = g;
        }
        if (more < n / 4 && best + all / 32 > meets) return 0;
        size = lines * 32; gap *= 32;
    }
    if (!piece) { if (nparts < 2 || !is_cleared()) return 0; jit_next(); return -1; }       // no room for the piece: into the next part, and another look
    int newest = here; back_to(pack_in);
    u32 *was_from = pack_from, *was_end = pack_end, *was_thunks = pack_thunks, *was_top = pack_top; pack_end = pack_thunks = (u32 *)(piece + 0x3c00); pack_from = pack_end - (size + gap) / 4;
    thunks_at((u32)pack_end); memset(pack_end, 0, 1024); lcp[0] = (u32 *)(piece + 0x4000);
    nmoves = 0; u32 *to = pack_from; for (int i = 0; i < m; i++) { *to++ = h[i].b->pc | 1; moves[nmoves].from = (u32)h[i].b->start; moves[nmoves].len = h[i].size; moves[nmoves++].to = (u32)to; memcpy(to, h[i].b->start, h[i].size); to += h[i].size / 4; }
    pack_top = to; memset(to, 0, (pack_end - to) * 4);
    // the thunks they go through
    static u32 *pack_more[64]; int more_thunks = 0;
    for (int i = 0; i < nmoves; i++) for (u32 *q = (u32 *)moves[i].to, *e = q + (i < m && h[i].b->src && h[i].b->len ? (u32)h[i].b->src - (u32)h[i].b->start : i < m ? moves[i].len : 60) / 4; q < e; q++) {
        if (calls(*q, jit_link)) continue;
        if (!JUMPS(*q)) continue;
        u32 t = target_of(*q) & ~63; if (!IS_THUNK(t) || moved_to(t) != t) continue;
        // (all of them: the old ones go when the part that they lie in is cleared)
        if (nmoves == sizeof moves / sizeof *moves) { pack_from = was_from; pack_end = was_end; pack_thunks = was_thunks; pack_top = was_top; back_to(newest); return 0; }
        u32 *n = pack_thunks == pack_end + 256 ? new_thunk(0) : pack_thunks; if (n == pack_thunks) pack_thunks += 16; else pack_more[more_thunks++] = n;
        moves[nmoves].from = t; moves[nmoves].len = 64; moves[nmoves++].to = (u32)n; memcpy(n, (u32 *)t, 64);
    }
    for (int i = 0; i < nmoves; i++) {
        u32 *q = (u32 *)moves[i].to, *e = q + (i < m && h[i].b->src && h[i].b->len ? (u32)h[i].b->src - (u32)h[i].b->start : i < m ? moves[i].len : 60) / 4;
        if (i >= m) q[15] = moved_to(q[15]);
        for (; q < e; q++) { if (calls(*q, jit_link)) continue; if (JUMPS(*q)) {
            u32 to = moved_to(target_of(*q)); *q = (*q & 0xfc000000) | (to >> 2 & 0x3ffffff);
            if (i < m && (*q >> 26 == 2 || !IS_THUNK(to)) && to - (u32)code_base < nparts * part_size && q != (u32 *)moved_to((u32)h[i].b->miss)) note_link(q, (void *)to);       // (the way to another version isn't an exit)
        } }
    }
    for (int k = 0; k < more_thunks; k++) flush_icache(pack_more[k], 64);
    flush_icache(pack_from, (u8 *)(pack_end + 256) - (u8 *)pack_from);
    static block_t *now[MOST]; lane = 0;
    for (int i = 0; i < m; i++) {
        block_t *b = h[i].b, *c = now[i] = &blocks[nblocks++]; *c = *b; int marks_of = b[1].mark - b->mark;
        c->start = (u32 *)moves[i].to; c->mark = nmarks; for (int k = 0; k < marks_of; k++) marks[-(nmarks + k)] = marks[-(b->mark + k)];
        nmarks += marks_of; if (b->miss) c->miss = (u32 *)moved_to((u32)b->miss); if (b->src) c->src = (u16 *)moved_to((u32)b->src); cp = c->start + h[i].size / 4; added(c);
    }
    lcp[0] = (u32 *)(piece + 0x4000);
    // the new ones take their places: in the lists, and behind the first word of the old ones
    for (int i = 0; i < m; i++) { block_t **p = at[i]; for (int k = 0; k < m; k++) { if (p == &h[k].b->next) p = &now[k]->next; if (p == &h[k].b->more) p = &now[k]->more; } *p = now[i]; }
    for (int i = 0; i < m; i++) {
        // (all of a stretch's small ones in one go, each through the new one before it: one by one the later ones got lost)
        if (!h[i].b->len) for (block_t **p = &block_at(home_of((u32 *)now[i]->src))->more; *p; p = &(*p)->more) for (int k = 0; k < m; k++) if (*p == h[k].b) { *p = now[k]; break; }
    }
    for (int i = 0; i < m; i++) {
        block_t *b = h[i].b, *v = b->src && b->len ? find(b->pc) : 0; has_moved(b);
        while (v && v->more != now[i]) v = v->more;
        if (v) go(v->miss, now[i]->code);       // (the version before it, of code in work RAM, leads to it)
        JIT_ENT(b->pc).pc = 1; b->next = b->more = 0;
        if (b->len && !b->src) for (block_t *q = now[i]->more; q; q = q->more) if (!q->len) { q->src = (u16 *)moved_to((u32)q->src); q->miss[0] = 2u << 26 | ((u32)q->src >> 2 & 0x3ffffff); flush_icache(q->miss, 4); }
    }
    for (int k = 0; k < STOPS; k++) stops[k].pc = 1;
    jit_packs++; back_to(newest);
#ifndef QUIET
    debugf("jit: packed %d stretches and %d thunks, %lu bytes at %08lx, met %d of the others, %d of %d looks at translated code, %d outside before\n", m, nmoves - m, size, (u32)pack_from, meets, n, all, out);
#endif
    return 1;
}

// ---- memory without a mapping ----
static void map_page(u32 va) {      // 64 KB pages: work RAM mirrors or ROM at an odd upper byte
    u32 p = va & 0xffffff, phys0, phys1;
    if (p >= 0xe00000) phys0 = phys1 = PhysicalAddr(ram);
    else { phys0 = PhysicalAddr(win[p >> 19]) + (p & 0x60000); phys1 = phys0 + 0x10000; }
    u32 ro = p >= 0xe00000 ? 4 : 0;
    C0_WRITE_PAGEMASK(0x1e000); C0_WRITE_ENTRYHI(va & 0xfffe0000);
    C0_WRITE_ENTRYLO0(phys0 >> 6 | 3 << 3 | ro | 2 | 1); C0_WRITE_ENTRYLO1(phys1 >> 6 | 3 << 3 | ro | 2 | 1);
    asm volatile("nop; nop; nop; tlbwr; nop; nop; nop"); C0_WRITE_PAGEMASK(0);
}
// A slice of time can start and end between any two instructions. It goes in where the last one ended, and where the clocks
// run out in the middle of a stretch, a jump out is put there for the time being. That stays there until the stretch comes by, or
// another one is needed: jit_stop_late takes it away again, and may go on if there are clocks left. (Not behind a branch: it gives
// back the clocks of what it left out, and then the next stop has to be planned from there.)
extern void jit_stop_late(void), jit_stop_early(void); static void (*stop_to)(void); u32 jit_stop_pc; static u32 *stop_at, stop_was[2]; static int stop_cyc; int jit_late_cyc; static u32 late_gen;
// The jump out takes two words. Where an instruction is only one, the second would lie on the next, and that can be gone into (insides).
#define ROOM(o, k) ((int)((o)->mark + (k) + 1) >= END_OF_MARKS(o) || (marks[-((o)->mark + (k) + 1)] & 255) >= 2)
// Where to go in for an instruction of a stretch, with the way out as far as the clocks go; 0: nowhere to stop
static void *plan(block_t *o, int nth, int at, int sum, u32 pc) {
    if (!same_source(o)) return 0;
    int left = cpu68k.cycles + sum, best_at = 0, best_sum = 0, from_at = at; u32 best_pc = 0;
    const u32 *first = &marks[-o->mark], *p = first - nth, *end = &marks[-END_OF_MARKS(o)], *best_p = 0, *over = first;       // (they go downwards)
    for (u32 m = *p; m >> 20 & 1; ) {
        u32 b = m >> 21 & 1023; if (b && p - b < over) over = p - b;       // (what a branch may leave out is no place for a stop)
        pc += STEP(m); if (--p <= end) break;
        m = *p; at += m & 255; sum += m >> 7 & 0xfe;
        if (!(m & 0x80008000u) && p <= over && (p - 1 <= end || (p[-1] & 255) >= 2)) best_p = p, best_at = at, best_pc = pc, best_sum = sum;       // (ROOM)
        if (sum >= left) break;
    }
    if (!best_p) return 0;
    int best = first - best_p;      // (early behind more than one: a branch that leaves nothing out may be among them, and the marks don't tell)
    if (stop_at) jit_unlate();
    struct stop *q = &stops[best_pc >> 1 & (STOPS - 1)]; q->pc = best_pc; q->gen = jit_flushes; q->of = o; q->nth = best; q->at = best_at; q->sum = best_sum; q->regs = 0;
    u32 *to = code_of(o, best, best_at), *save = cp, *from = code_of(o, nth, from_at); stop_at = to; late_gen = jit_flushes; stop_was[0] = to[0]; stop_was[1] = to[1]; jit_stop_pc = best_pc; stop_cyc = best_sum;
    cp = to; jmp(stop_to = nth || over != first || p < first - 1 || best_sum < left ? jit_stop_early : jit_stop_late); addiu(CYC, CYC, -best_sum); cp = save; flush_icache(to, 8);
    jit_is_late = 1; cpu68k.cycles = left; return from;
}
static int run_part(block_t *o, int nth, int at, int sum, u32 pc) {
    void *c = plan(o, nth, at, sum, pc); if (!c) return 0;
    u32 to = jit_stop_pc; int rest = cpu68k.cycles - stop_cyc; struct stop *q = &stops[to >> 1 & (STOPS - 1)]; jit_enter(c); if (!jit_wary) return 1;
    // On from there without a look at the address registers, if they are still the same: only when it did end at the stop. (A branch
    // out of the stretch can lead to the same instruction, past the looks that lie in between.)
    if (cpu68k.pc == to && jit_stop_pc == to && !jit_is_late && cpu68k.cycles == rest) q->regs = address_regs(); else if (q->pc == to) q->pc = 1;
    return 1;
}
// The same from within: a write to the video chip had to wait, and now the clocks run out before the stretch ends. The 68000
// takes the interrupt behind the instruction where they do. ra: where the write was called from (fast_late in jit_entry.S). The
// stop stays there until the stretch comes by, or another one is needed: jit_stop_late takes it away and may go on.
u32 *jit_unlate(void) {
    u32 *at = stop_at; jit_is_late = 0; if (late_gen == jit_flushes && at) at[0] = stop_was[0], at[1] = stop_was[1], flush_icache(at, 8);
    cpu68k.cycles += jit_late_cyc = stop_cyc; stop_at = 0; return at;
}
static __attribute__((noinline)) void late_find(struct late *l, u32 ra) {
    u32 *home = (u32 *)(ra - 8); while (IS_THUNK(home)) home = (u32 *)*(u32 *)((u32)home | 0x3c) - 1;
    block_t *o = block_at(home); int end = END_OF_MARKS(o), to = home - o->start, at = marks[-o->mark] & 0x7fff, sum = 0, k = 0; u32 pc = o->pc & ~1;
    for (; o->mark + k + 1 < end; k++) { u32 m = marks[-(o->mark + k + 1)]; if (at + (int)(m & 255) > to) break; pc += STEP(marks[-(o->mark + k)]); at += m & 255; sum += m >> 7 & 0xfe; }
    l->ra = ra; l->gen = jit_flushes; l->pc = pc; l->o = o; l->k = k; l->at = at; l->sum = sum; l->rest = -9999;
    // the last place of the stretch where it could stop: with more clocks left than up to there nothing needs to be done
    for (int to = sum; o->len && marks[-(o->mark + k)] >> 20 & 1 && o->mark + ++k < end; ) { u32 m = marks[-(o->mark + k)]; to += m >> 7 & 0xfe; if (!(m >> 15 & 1) && !(m >> 31)) l->rest = to - sum + 1; }
}
// Code that was translated for supervisor mode has come to a privileged instruction in user mode: the interpreter raises the exception
void jit_user_c(u32 ra) {
    struct late l; late_find(&l, ra); u32 op = code16(l.pc); if (marks[-(((block_t *)l.o)->mark + l.k)] >> 15 & 1) cpu68k.fc = cpu68k.fv = 0;     // (as in bad_top())
    if ((op & 0xfff8) == 0x46d8) cpu68k.r[8 + (op & 7)] -= 2;       // (MOVE (An)+,SR: that was done already)
    cpu68k.pc = l.pc; cpu68k.cycles -= l.sum; jit_interp_c();
}
void jit_late(u32 ra) {
    struct late *l = LATE_OF(ra, 0), *other = LATE_OF(ra, 1); if (!IS_LATE(l, ra)) { if (IS_LATE(other, ra)) l = other; else *other = *l, late_find(l, ra); }
    if (cpu68k.cycles >= l->rest) return;
    block_t *o = l->o; int end = END_OF_MARKS(o), at = l->at, sum = l->sum, k = l->k, best = -1, best_at = 0, best_sum = 0; u32 pc = l->pc, best_pc = 0;
    int left = cpu68k.cycles + sum, over = 0;
    for (;;) {
        u32 m = marks[-(o->mark + k)]; if (!(m >> 20 & 1)) break;
        if (k + (int)(m >> 21 & 1023) > over) over = k + (m >> 21 & 1023);
        pc += STEP(m); if (o->mark + ++k >= end) break;
        m = marks[-(o->mark + k)]; at += m & 255; sum += m >> 7 & 0xfe;
        if (!(m >> 15 & 1) && !(m >> 31) && k >= over && ROOM(o, k)) best = k, best_at = at, best_pc = pc, best_sum = sum;
        if (sum >= left && (best >= 0 || !over)) break;
    }
    if (best < 0 || (best_sum < left && !over)) return;       // over with the stretch, or nowhere to stop
    if (stop_at) { s32 c = cpu68k.cycles; jit_unlate(); cpu68k.cycles = c; }
    jit_stop_pc = best_pc; stop_cyc = best_sum; struct stop *q = &stops[best_pc >> 1 & (STOPS - 1)]; q->pc = jit_wary ? 1 : best_pc; q->gen = jit_flushes; q->of = o; q->nth = best; q->at = best_at; q->sum = best_sum; q->regs = 0;
    u32 *t = code_of(o, best, best_at), *save = cp; stop_at = t; stop_was[0] = t[0]; stop_was[1] = t[1];
    cp = t; jmp(stop_to = over ? jit_stop_early : jit_stop_late); addiu(CYC, CYC, -stop_cyc); cp = save; flush_icache(t, 8); jit_is_late = 1; late_gen = jit_flushes;
}
static void no_stop(void) {
    if (jit_is_late) { s32 c = cpu68k.cycles; jit_unlate(); cpu68k.cycles = c; }
    if (stop_at && late_gen == jit_flushes) stop_at[0] = stop_was[0], stop_at[1] = stop_was[1], flush_icache(stop_at, 8);
    stop_at = 0; ways_gone(); for (int k = 0; k < STOPS; k++) stops[k].pc = 1;
}
// Pieces of the cartridge (a bit for each) show something else: what was made of them isn't found any more.
void jit_forget(int which) {
    int n = 0; no_stop(); changed = 0; memset(insides, 0, INSIDES * sizeof *insides); memset(lived, 0xff, sizeof lived);     // (which flags the code there reads)
    for (int p = 0; p < nparts; p++) for (block_t *b = &blocks[parts[p].first], *e = end_of(p), *q, *nx; b < e; b++) {
        u32 pc = b->pc & 0xfffffe; if (pc >= 0x400000 || !((which >> (pc >> 19) | which >> ((pc + b->len) >> 19)) & 1)) continue;
        for (q = hash[b->pc >> 1 & (HASH - 1)]; q && q != b; q = q->next);
        if (!q) continue;
        for (q = b->more; q; q = nx) nx = q->more, ask_again(q);
        ask_again(b); n++;
    }
    for (int w = 0; w < 8; w++) if (which >> w & 1) win_blocks[w] = 0;
    debugf("jit: %d stretches of another piece of the cartridge\n", n);
}
// All that was made in the oldest part goes, and who jumps there asks again.
// Its stretches are taken out of the lists one by one, which costs up to a whole frame's time: most of that is done ahead, in the time that
// frames leave over, while the part before it fills (clear_ahead). Until the part is written again the code in it can go on running.
static int clear_some(int p, int most) {        // 0: none is left
    struct part *a = &parts[p]; if (clearing != p) clearing = p, clear_at = a->first; int was = ahead; ahead = 0;
    int to = clear_at + most; if (to > a->n) to = a->n;
    for (block_t *b = &blocks[clear_at], *e = &blocks[to]; b < e; b++) {
        struct jit_ent *t = &JIT_ENT(b->pc); if (IN_PART(t->code, p)) t->pc = 1;
        block_t **h = &hash[b->pc >> 1 & (HASH - 1)], *c = b->more, *v, *nx; while (*h && *h != b) h = &(*h)->next;
        if (*h && b->used && b->len) later(b->pc);          // (what has run is made again as soon as there is time)
        if (!*h && !b->len) continue;           // (replaced, and whose middle it jumped into may be gone too)
        if (*h && !b->len) *h = b->next;
        else if (*h) {
            for (; c && !c->len; c = nx) nx = c->more, ask_again(c);
            for (h = &hash[b->pc >> 1 & (HASH - 1)]; *h != b; h = &(*h)->next);
            if (c) c->next = b->next, *h = c; else *h = b->next;     // (the next version of code in work RAM)
        }
        // it may be in another one's list, if that was moved by jit_pack()
        v = b->len ? find(b->pc) : block_at(home_of((u32 *)b->src)); if (v == b) continue;
        while (v && v->more != b) v = v->more;
        if (!v) continue;
        v->more = b->more; if (!b->len) continue;
        if (v->more) go(v->miss, v->more->code); else { u32 *save = cp; cp = v->miss; li(AT, v->pc); jmp(jit_leave_stale_entry()); nop(); cp = save; flush_icache(v->miss, 16); }
    }
    ahead = was; clear_at = to; return to < a->n;
}
// What runs all the time lies in there too. Only a few stretches go in each frame, so that what the game asks for again is made again
// over many frames, and not in one. That begins when the part before is three quarters full, and keeps up with how fast it fills.
static u8 wanted_soon;      // (wanted_soon: jit_pack() needs the next part)
static u32 filled(void) {           // the part that is being filled, of 256
    u32 a = (u8 *)lcp[0] - (u8 *)parts[here].base, b = (u8 *)lcp[1] - (u8 *)parts[here].base, c = side_size / nparts, d = side_left(), most = part_size - 0x8000;      // (see take_lane)
    if (!around) {          // the first time the older ones have room left, which is used up before: see find_room
        u32 room = 0; leave_part();
        for (int p = 1; p < nparts; p++) { u32 m = (u8 *)parts[p].lcp[0] - (u8 *)parts[p].base; room += (m < most ? (most - m) / 64 * (0x4000 - hot) : 0) + (part_size - ((u8 *)parts[p].lcp[1] - (u8 *)parts[p].base)) / 64 * hot; }
        room = room / 256 * 64 / (part_size / 4 * 3); return room > 256 ? 0 : 256 - room;
    }
    a = a >= most ? 256 : a / 64 * 256 / (most / 64); b = b / 64 * 256 / (part_size / 64); d = d > c ? 0 : (c - d) / 64 * 256 / (c / 64);
    if (b > a) a = b; return d > a ? d : a;
}
static int clear_ahead(void) {
    int p = front + 1 == nparts ? 0 : front + 1; if (here != front || (!around && p) || nparts < 3) return 0;
    if (clearing == p && clear_at == parts[p].n) return 0;
    u32 f = filled(); if (f < 192 && !wanted_soon) return 0;
    static u32 last; int done = clearing == p ? clear_at - parts[p].first : 0;
    if (f > 192 && (f - 192) * (parts[p].n - parts[p].first) / 64 > done) { clear_some(p, 8); return 1; }
    if (C0_COUNT() - last < 700000) return 0;       // (a frame has 780,000)
    last = C0_COUNT(); clear_some(p, 8); return 1;
}
// Whether the next part can be had at once; if not, that is seen to
static int is_cleared(void) {
    int p = front + 1 == nparts ? 0 : front + 1; if ((!around && p) || nparts < 3 || (clearing == p && clear_at == parts[p].n)) return 1;
    wanted_soon = 1; return 0;
}
static void clear_part(int p) {
    int was = ahead; ahead = 0;
    for (int k = 0; k < INSIDES; k++) if (insides[k].pc && IN_PART(insides[k].to, p)) insides[k].pc = 0;
    struct part *a = &parts[p]; int n = 0;
    no_stop(); clear_some(p, 1 << 20); clearing = -1;
    for (struct links *l = a->links, *nx; l; l = nx) {
        for (int k = 0; k < l->n; k++) {
            u32 *at = (u32 *)(l->at[k] & ~3); if (l->at[k] & 2) {       // (in front of a head, or a head that something took the place of)
                if (!((l->at[k] ^ parts[PART_OF(at)].age) & 1) && *at >> 26 == 2 && IN_PART(target_of(*at), p)) ask_at(at, block_at(at)->pc), n++;
                else if (!((l->at[k] ^ parts[PART_OF(at)].age) & 1) && *at >> 31 && !(*at & 1) && IN_PART(*at, p)) *at = block_at(at + 1)->pc | 1;
                continue;
            }
            if ((l->at[k] ^ parts[PART_OF(at)].age) & 1 || !JUMPS(*at) || !IN_PART(target_of(*at), p)) continue;
            *at = 3u << 26 | ((u32)jit_link >> 2 & 0x3ffffff); flush_icache(at, 4); n++;
        }
        nx = l->next; l->next = link_free; link_free = l;
    }
    memset(lates, 0, sizeof lates); if (pack_from && IN_PART(pack_from, p)) pack_from = pack_end = pack_thunks = 0;
    u32 kb = KB_OF(a->base); memset(first_in + kb, 0, part_size / 1024 * 2); for (int l = 0; l < 2; l++) memset(thunks_in[l] + kb / 8, 0, part_size / 8192);
    debugf("jit: part %d cleared, %d stretches, %d ways there\n", p, a->n - a->first, n);
    empty_part(a); jit_flushes++; ahead = was;
}
void jit_next(void) {
    if (nparts < 2) { jit_flush(); return; }
    leave_part(); int p = front + 1; if (p == nparts) p = 0, around = 1;
    if (around) clear_part(p);
    wanted_soon = 0;
    front = p; enter_part(p);
}
// For the tests: who still jumps into what was cleared is caught
void jit_turn(void) { jit_next(); u32 *a = parts[here].base, *e = parts[here].end; for (u32 *p = a; p < e; p++) *p = 13; flush_icache(a, (u8 *)e - (u8 *)a);      // (BREAK)
    // (and each small one must be in the list of the stretch that it leads into: that is how it hears of a clearing)
    for (int q = 0; q < nparts; q++) if (q != here) for (block_t *b = &blocks[parts[q].first], *to = &blocks[parts[q].n], *o; b < to; b++)
        if (!b->len && b->miss && IS_HEAD(*b->start) && *b->miss >> 26 == 2) { for (o = block_at(home_of((u32 *)b->src))->more; o && o != b; o = o->more) { } assertf(o, "%lx isn't in the list of its stretch", b->pc); }
}
static int go_on_at(struct stop *q, u32 pc) {
    int need = q->of->first - q->sum; if (cpu68k.cycles < need) return run_part(q->of, q->nth, q->at, q->sum, pc);
    cpu68k.cycles += q->sum; jit_enter(code_of(q->of, q->nth, q->at)); return 1;
}
static int go_on(u32 pc) {
    struct stop *q = in_middle(pc); if (!q) return 0;
    return go_on_at(q, pc);
}
// The same for a cold place, right behind cold(): most of them are in the middle of nothing, and looking for that takes longer than the
// interpreter does, so only every fourth time it looks further than among those it has found before.
static int go_on_cold(u32 pc) {
    struct stop *q = &stops[pc >> 1 & (STOPS - 1)]; if (!(q->pc == pc && q->gen == jit_flushes) && (*warm_at(pc) - jit_warm_step & 3) >= jit_warm_step) return 0;
    if (not_in == pc) { not_in = 1; return 0; }
    if (!(q = in_middle(pc))) return 0;
    return go_on_at(q, pc);
}
// whoever comes next has the block made again (what runs now has to stay)
static void again_later(block_t *b) {
    if (b->src) { block_t *f = find(b->pc); if (f) f->redo = 1; }
    u32 *old = b->code; if (IS_HEAD(*old)) { *old = OLD_HEAD; flush_icache(old, 4); if (old[-1] >> 31 && !(old[-1] & 1)) old[-1] = b->pc | 1; return; }
    u32 *save = cp, *t = new_thunk(old); cp = t; li(AT, b->pc); jmp(jit_leave_stale_entry()); nop(); t[15] = (u32)(old + 1); cp = save; flush_icache(t, 64);
    old[0] = 2u << 26 | ((u32)t >> 2 & 0x3ffffff); old[1] = 0; flush_icache(old, 8);
}
// Some games let the video chip interrupt them at each line for nothing, or leave that on: what the interrupt leads to is
// only an RTE. A waiting loop that takes longer than a line goes on over them (see wait.c).
#define LINE_AT(l) TO_68K((l) * MCLK_LINE - (MCLK_LINE - X_COUNT))
int jit_no_lines(void) { u32 to = ((const u32 *)rom)[28]; return vdp.reg[0] & 0x10 && !vdp.hint && !(to & 1) && to < 0x400000 && code16(to) == 0x4e73; }
static u32 last_line, lines_end;
static s32 line_int_at(int n) { u32 l = vdp.hc_line + vdp.hc + n * (vdp.reg[10] + 1); return l > last_line ? -1 << 30 : (s32)(lines_end - LINE_AT(l)); }
static void over_lines(u32 h, u32 vb) { last_line = h; lines_end = vb; wait_int_at = line_int_at; wait_ints = 0; }
static void lines_done(void) { wait_int_at = 0; if (wait_ints) vdp.hc_line += vdp.hc + 1 + (wait_ints - 1) * (vdp.reg[10] + 1), vdp.hc = vdp.reg[10]; }
static int wait_c(u32 pc);
// Line interrupts that the 68000 doesn't take now only leave a mark, and the waiting goes on over them too, as in jit_bulk_c().
// (irq: a turn that lets them in is none that can be left out)
static int wait_masked(u32 pc, u32 vb) {
    u32 was = md.slice_end, irq = cpu68k.irq; s32 c = cpu68k.cycles += vb - was; md.slice_end = vb; if (vdp.reg[0] & 0x10) cpu68k.irq = 4;
    int gone = wait_c(pc); if (!gone) cpu68k.pc = pc;
    if (c == cpu68k.cycles) { cpu68k.cycles -= vb - was; md.slice_end = was; cpu68k.irq = irq; return gone; }
    if (md.held) return 1;
    u32 h = jit_x[11], now = vb - cpu68k.cycles, next = vdp.hc_line + vdp.hc;
    while (next <= h && now >= LINE_AT(next)) vdp.hint = 1, vdp.hc = vdp.reg[10], vdp.hc_line = next + 1, next += 1 + vdp.reg[10];
    cpu68k.irq = vdp.vint && vdp.reg[1] & 0x20 ? 6 : vdp.hint && vdp.reg[0] & 0x10 ? 4 : 0; u32 end = vdp.reg[0] & 0x10 && next <= h && LINE_AT(next) < vb ? LINE_AT(next) : vb; cpu68k.cycles -= vb - end; md.slice_end = end;
    return gone || cpu68k.cycles <= 0 || cpu68k.irq > cpu68k.imask;
}
// at such a place: 1 if the 68000 isn't there any more
int jit_wait_c(u32 pc) {
    u32 vb = jit_x[12]; if (!jit_x[11] || md.slice_end >= vb || md.held || md.irq_late) return wait_c(pc);
    if (cpu68k.imask >= 4) return wait_masked(pc, vb);
    if (cpu68k.irq || !jit_no_lines()) return wait_c(pc);
    u32 was = md.slice_end; s32 c = cpu68k.cycles += vb - was; md.slice_end = vb; over_lines(jit_x[11], vb);
    int gone = wait_c(pc); lines_done(); if (!gone) cpu68k.pc = pc;
    if (c == cpu68k.cycles) { cpu68k.cycles -= vb - was; md.slice_end = was; return gone; }
    u32 l = vdp.hc_line + vdp.hc, end = md.held || l > jit_x[11] || LINE_AT(l) >= vb ? vb : LINE_AT(l); cpu68k.cycles -= md.slice_end - end; md.slice_end = end;
    return gone || cpu68k.cycles <= 0;
}
static int wait_c(u32 pc) {
    static u32 r[16], was; int k = wait_no(pc); s32 c = cpu68k.cycles; if (k == nwaits) return 0;
    int slot = k % TURNS; wait_t *w = &turn[slot < 6 ? slot : slot + 2].w;      // (6 and 7 would push cpu68k and what lies beside it out of the cache)
    int known = w->pc == pc && w->len;
    if (known && c <= w->len) return 0;
    if (known && !w->once && !wait_input(w)) { w->len = 0; return 0; }          // what it waited for is there, likely
    if (!known || !wait_regs(w)) {
        if (was != pc || r[0] != cpu68k.r[0] || memcmp(r, cpu68k.r, sizeof r)) {
            was = pc; memcpy(r, cpu68k.r, sizeof r); if (streak[k] < 8) streak[k]++; else QUIET_AT(pc) = 15;      // (it works: look at each 16th turn)
            // asked for nothing, over and over: the game works here too, and asking costs more than what was ever left out
        no: if ((waits[k].worth -= 25) < -100000) { waits[k].pc = 1; block_t *b = find(pc); if (b) again_later(b); }
            return 0;
        }
        streak[k] = 0;
        if (waits[k].rest) { waits[k].rest--; if (waits[k].rest > 15) waits[k].rest -= 15, QUIET_AT(pc) = 15; if (waits[k].fails == 6) goto no; return 0; }
    }
    // (it would have to be noted anew, and that takes as long as 20 to 30 turns: are there so many left?)
    // (but where line interrupts keep it short each time, once is enough for all of them)
    if (c < waits[k].span * 960 && (!known || w->once || !wait_regs(w)) && (short_ones[k] < 60 ? ++short_ones[k] : 0)) return 0;
    short_ones[k] = streak[k] = 0;
    cpu68k.pc = pc; wait_steps = 0; if (!known) w->dead = ~live_at(pc, 2) & fALL; int v = wait_skip(w);
    // A turn on trial takes the interpreter as long as 20 in translated code. Where it keeps being for nothing (a loop that is
    // too long, or works after all), the next trial comes later and later. (Often only the first turn of a picture has something
    // to do.)
    if (v > 0) { if (c - cpu68k.cycles > wait_steps * 80) waits[k].fails = 0; }
    else if (!v) { waits[k].rest = wait_changed && wait_int_at && waits[k].fails < 3 ? 1 : 100 << waits[k].fails; if (waits[k].fails < 6) waits[k].fails++; }
    else if (waits[k].fails) waits[k].rest = 50 << waits[k].fails;
    if (v > 0 && w->len) waits[k].span = w->len / 32;
    waits[k].worth += c - cpu68k.cycles; if (waits[k].worth > 300000) waits[k].worth = 300000;
    return cpu68k.pc != pc || cpu68k.cycles <= 0;
}
static int look_rest, look_fails;
void jit_wait_soon(void) { if (look_rest > 12) look_rest = 12; }        // (pictures are full: time to know is short)
#define KNOWN(pc) wait_known[(pc) >> 1 & 1023]
void jit_wait_sample(void) {
    if (bad_left < 256000) bad_left += 8000;
    u32 pc = cpu68k.pc; md_look = 0;
    if (look_rest) look_rest--; else if (nwaits < WAITS && KNOWN(pc) != (u8)(pc >> 11 | 1)) md_look = 1;
}
void md_looks(int h, u32 vb) {
    static u32 tr[WAIT_STEPS][2]; static wait_t w; wait_trace = tr; w.len = 0; if (jit_no_lines()) over_lines(h, vb); else wait_ints = 0; int v = wait_skip(&w), n = wait_steps; wait_trace = 0; lines_done();
    if (v <= 0) { int quick = !v && spy_bad && n < 10; look_rest = quick ? 4 : 4 << look_fails; if (look_fails < 4 && !quick) look_fails++; return; }      // (one that cost nothing doesn't count: a wait for a line, say)
    look_fails = 0; u32 top = 0, best = 0; for (int k = 0; k < n; k++) { KNOWN(tr[k][0]) = tr[k][0] >> 11 | 1; if (tr[k][1] > top) top = tr[k][1]; }
    for (int k = 0; k < n; k++) {
        u32 pc = tr[k][0], from = tr[k ? k - 1 : n - 1][0]; if (tr[k][1] != top || (pc > from && pc <= from + 10) || (best && pc >= best)) continue;
        int m = 0; for (int q = 0; q < n; q++) m += tr[q][0] == pc; if (m == 1) best = pc;
    }
    if (!best || wait_no(best) < nwaits) return;
    block_t *b = find(best); if (b && b->idle) return;      // (it can do that by itself)
    waits[nwaits].pc = best; waits[nwaits].worth = waits[nwaits].span = 0; waits[nwaits].fails = 0; waits[nwaits++].rest = 0; if (b) again_later(b);
}
// one of the adds of look_at() trapped: out of here, before the address is used
static void bad_top(u32 *site) {
    if ((*site >> 21 & 31) == 15) { cpu68k.r[15] &= 0xffffff; return; }
    int end = *site >> 11 & 31; u32 *home = site; while (IS_THUNK(home)) home = (u32 *)*(u32 *)((u32)home | 0x3c);
    block_t *b = block_at(home); int last = END_OF_MARKS(b), to = home - b->start, at = marks[-b->mark] & 0x7fff, cb = 0, m = b->mark; u32 pc = b->pc & ~1; ins_t i;
    look(pc, &i); while (m + 1 < last && at + (marks[-(m + 1)] & 255) <= to) m++, at += marks[-m] & 255, cb += marks[-m] >> 7 & 0xfe, pc += i.len, look(pc, &i);
    if (!end && marks[-m] >> 15 & 1) cpu68k.fc = cpu68k.fv = 0;      // a logic instruction before leaves them out
    if (end) pc += i.len, cb += i.cyc;
    if (!jit_wary && cpu68k.r[*site >> 21 & 31] >> 30 == 2) jit_want_flush |= BAD;
    else if (!is_tagged(pc)) {
        if (ntagged > 700) memset(tagged, 0, sizeof tagged), ntagged = 0, jit_want_flush |= 1;
        u32 h = pc >> 1 & 1023; while (tagged[h]) h = (h + 1) & 1023; tagged[h] = pc; ntagged++;
    }
    if (!jit_want_flush) { block_t **h = &hash[b->pc >> 1 & (HASH - 1)]; while (*h && (*h)->pc != b->pc) h = &(*h)->next; if (*h) make_again(h); }
    cpu68k.cycles -= cb; jit_x[3] = pc; jit_x[7] = (u32)jit_leave;
}
void jit_do_fault(u32 *epc, u32 va) {
    if ((*epc & 0xffe007ff) == ((*epc & 0x1f0000) << 5 | 0x20) || (*epc & 0xfc1f07ff) == (AT << 16 | 0x20)) { bad_top(epc); return; }
    u32 p = va & 0xffffff; int how = *epc >> 26, odd = va & 1 && (how == LH || how == LHU || how == SH_);       // (a Genesis would stop the program there)
    disable_interrupts();
    C0_WRITE_ENTRYHI(va & 0xffffe000); asm volatile("nop; nop; nop; tlbp; nop; nop");
    int present = !(C0_INDEX() >> 31);
    if (!present && !odd && (p >= 0xe00000 || (p < 0x400000 && win[p >> 19]))) { map_page(va); enable_interrupts(); return; }
    enable_interrupts();
    // a chip's register, or a write to ROM: this place becomes a call from now on
    jit_faults++;
    u32 *site = epc, x = *site; int op = x >> 26, base = x >> 21 & 31, rt = x >> 16 & 31; s16 off = x;
    u32 *save = cp; u32 *t = new_thunk(epc); cp = t;
    void *fn; int st = 0, pair = 0;
    if (op == LWR || op == SWR) { site--; x = *site; op = x >> 26; off = x; }
    switch (op) {
    case LB: fn = jit_s_lb; break;  case LBU: fn = jit_s_lbu; break;
    case LH: fn = jit_s_lh; break;  case LHU: fn = jit_s_lhu; break;
    case LWL: fn = jit_s_lw; pair = 1; break;
    case SB: fn = jit_s_sb; st = 1; break;  case SH_: fn = jit_s_sh; st = 1; break;
    case SWL: fn = jit_s_sw; st = pair = 1; break;
    default: debugf("jit: fault at %p, word %08lx, address %08lx\n", epc, x, va); assertf(0, "jit fault");
    }
    // the place may itself be an instruction moved into such a call: its last word tells from where
    u32 *home = site; while (IS_THUNK(home)) home = (u32 *)*(u32 *)((u32)home | 0x3c);
    block_t *b = block_at(home); int end = END_OF_MARKS(b), to = home - b->start;
    static block_t *in; static u32 in_gen; static int nth, cb, at;      // (a row of writes comes here one after another)
    if (b != in || in_gen != jit_flushes || at > to) in = b, in_gen = jit_flushes, nth = cb = 0, at = marks[-b->mark] & 0x7fff;
    for (int m = b->mark + nth + 1; m < end && at + (marks[-m] & 255) <= to; m++) nth++, at += marks[-m] & 255, cb += marks[-m] >> 7 & 0xfe;
    IT(SW, RA, SP_, X_RA);
    if (st) IT(SW, rt, SP_, X_VAL);
    addiu(RA, base, off); IT(SW, RA, SP_, X_ADDR); jal(fn); addiu(CYC, CYC, -cb); addiu(CYC, CYC, cb);   // jal itself sets RA, so nothing with that in its slot
    IT(LW, RA, SP_, X_RA);
    if (!st) IT(LW, rt, SP_, X_VAL);
    u32 moved = site[1];
    if (!pair) {
        if (stop_at == site + 1) { moved = stop_was[0]; site[2] = stop_was[1]; flush_icache(site + 2, 4); stop_was[0] = moved; stop_was[1] = 0; stop_at = cp; jmp(stop_to); addiu(CYC, CYC, -stop_cyc); }
        else { w(moved); nop(); }
    }
    jmp(site + 2); nop(); t[15] = (u32)(home + 1);
    if (!st) { ins_t i; u32 q = b->pc & ~1; look(q, &i); for (int k = 0; k < nth; k++) { q += i.len; look(q, &i); } t[14] = code16(q + i.len); }     // for last_word() in md.c
    cp = save;
    flush_icache(t, 64);
    site[0] = 2u << 26 | ((u32)t >> 2 & 0x3ffffff); site[1] = 0; flush_icache(site, 8);
    if (b->start && !b->src) for (block_t *q = b->more; q; q = q->more) if (!q->len && q->src == (u16 *)(site + 1)) { q->src = (u16 *)(t + 8); q->miss[0] = 2u << 26 | ((u32)(t + 8) >> 2 & 0x3ffffff); flush_icache(q->miss, 4); }
    if (st && (p & 0xfffffc) == 0xc00004 && nenders < 700) {
        static block_t *was; static u32 q, gen; static int k; if (b != was || gen != jit_flushes || k > nth) was = b, gen = jit_flushes, k = 0, q = b->pc & ~1;     // (one after another as a rule)
        ins_t i; look(q, &i); for (; k < nth; k++) { q += i.len; look(q, &i); }
        if (!(b->pc & 1) && q + i.len != b->pc + b->len && !ends_here(&i)) {
            u32 h = q >> 1 & 1023; while (enders[h]) h = (h + 1) & 1023; enders[h] = q; may_end |= 1u << (q >> 1 & 31); nenders++;
            again_later(b);
        }
    }
    if (st && (p & 0xfffffc) == 0xc00000 && nbulkers < 200 && b->len && end - b->mark <= 17 && !(b->pc & 1) && !is_bulker(b->pc)) {
        static ins_t l[17]; int n = 0; u32 q = b->pc; while (n < 17 && q < b->pc + b->len) { look(q, &l[n]); q += l[n++].len; }
        u32 h = b->pc >> 1 & 255; while (bulkers[h]) h = (h + 1) & 255; bulkers[h] = b->pc;
        if (q == b->pc + b->len && bulk_find(l, n)) nbulkers++, again_later(b); else bulkers[h] = 0;
    }
    // resume at the call, also when the second half trapped
    jit_x[7] = (u32)site;
}

// ---- setup ----
static void tlb_set(int i, u32 mask, u32 hi, u32 lo0, u32 lo1) {
    C0_WRITE_INDEX(i); C0_WRITE_PAGEMASK(mask); C0_WRITE_ENTRYHI(hi); C0_WRITE_ENTRYLO0(lo0); C0_WRITE_ENTRYLO1(lo1);
    asm volatile("nop; nop; nop; tlbwi; nop; nop; nop");
}
#define LO(p, w) ((u32)(p) >> 6 | 3 << 3 | (w) << 2 | 2 | 1)
// a piece of the cartridge shows something else from now on; 0: accesses go to bus_r8 and the like
const void *jit_open;
// a cartridge's own memory (svp.c): 48 KB from 300000 on for the 68000 to read and write as its RAM. What lies behind is asked for by calls.
static __attribute__((noinline, section(".text.asks"))) void own_window(void) {
    u32 p = PhysicalAddr(jit_open); tlb_set(8, 0x6000, 0x300000, LO(p, 1), LO(p + 0x4000, 1)); tlb_set(10, 0x6000, 0x308000, LO(p + 0x8000, 1), 1);
}
void jit_window(int w, const void *at) {
    if (win_blocks[w] && at != win[w]) jit_want_flush |= 2, changed |= 1 << w;
    for (int k = 0; k < TURNS + 2; k++) turn[k].w.len = 0;
    win[w] = at; near_win = ~0; if (jit_paged()) { jit_page_window(w, at); return; }
    u32 p = at ? PhysicalAddr(at) : 0; disable_interrupts();
    tlb_set(2 + w, 0x7e000, w * 0x80000, at ? LO(p, 0) : 1, at ? LO(p + 0x40000, 0) : 1);
    for (int i = 10; i < 32; i++) tlb_set(i, 0, 0x80000000 + i * 0x2000, 1, 1);
    if (jit_open) own_window();
    C0_WRITE_PAGEMASK(0); enable_interrupts();
}
// accesses to the piece go to bus_r8 and the like for a while, but its code stays: battery memory lies in front of a part of it (sram_show)

int jit_hide(u32 from, u32 to, int on) {
    int w = from >> 19; hidden = on ? w : -1; if (jit_paged()) { jit_page_hide(from, to, on); return 1; }
    const void *at = win[w]; u32 p = at ? PhysicalAddr(at) : 0; if (on) p = 0;
    disable_interrupts(); tlb_set(2 + w, 0x7e000, w * 0x80000, p ? LO(p, 0) : 1, p ? LO(p + 0x40000, 0) : 1); C0_WRITE_PAGEMASK(0); enable_interrupts();
    return 1;
}
void jit_map(const void *r, u32 size, void *m) {
    rom = r; ram = m;
    u32 pm = PhysicalAddr(m);
    assertf((jit_paged() || !(PhysicalAddr(r) & 0x3ffff)) && !(pm & 0xffff), "jit_map alignment");
    disable_interrupts();
    for (int i = 0; i < 32; i++) tlb_set(i, 0, 0x80000000 + i * 0x2000, 1, 1);
    C0_WRITE_WIRED(jit_paged() ? 2 : 10);
    tlb_set(0, 0x1e000, 0xfffe0000, LO(pm, 1), LO(pm, 1));
    tlb_set(1, 0x1e000, 0x00fe0000, LO(pm, 1), LO(pm, 1));
    C0_WRITE_PAGEMASK(0);
    enable_interrupts();
    for (int w = 0; w < 8; w++) { win[w] = 0; jit_window(w, w * 0x80000 < size ? r + w * 0x80000 : jit_paged() ? 0 : r); }
}
void jit_init(u32 bytes) {
    looked[0].op = 1;           // (empty, not the instruction word 0)
    reach = malloc(16384); insides = malloc(INSIDES * sizeof *insides); assertf(reach && insides, "jit: no memory");
    for (int k = 0; k < 256; k++) jit_ones[k] = 2 * __builtin_popcount(k);
    // 0: all the memory there is, but for a little that is asked for later: a cartridge's own memory, the menu's buffers
    if (!bytes) { void *volatile p; bytes = 0x600000; while (!(p = malloc(bytes / 10 * 14 + 160 * 1024)) && bytes) bytes -= 16384; free(p); }
    debugf("jit: %ld KB\n", bytes >> 10);
    code_base = memalign(0x4000, bytes); code_end = code_base + bytes / 4; link_room = bytes / 72 / sizeof *link_pool; side_size = bytes / 10 * 4 - link_room * sizeof *link_pool;
    int most = (bytes - SPARE_THUNKS) / 0x20000; if (most > PARTS) most = PARTS;
    if (most < 1) most = 1;
    for (int n = most; n == most || n > 5; n--) { u32 size = (bytes - SPARE_THUNKS) / n & ~0x3fff; if (n * size > nparts * part_size) nparts = n, part_size = size; }     // (what is left over is little)
 u32 side = side_size / nparts / sizeof *blocks * sizeof *blocks; side_size = side * nparts;
    blocks = malloc(side_size); marks = (void *)((u8 *)blocks + side_size - sizeof *marks); link_pool = malloc(link_room * sizeof *link_pool);
    assertf(code_base && blocks && link_pool, "jit: no memory");
    for (int i = 0; i < nparts; i++) parts[i].base = code_base + part_size / 4 * i, parts[i].end = parts[i].base + part_size / 4, parts[i].first = side / sizeof *blocks * i, parts[i].marks0 = side / 4 * (nparts - 1 - i);
    samples = jit_sample_at = memalign(8192, 8192); jit_code_lo = (u32)code_base; jit_code_hi = (u32)code_end;
    extern void jit_hot_end(void); hot = (u32)jit_hot_end & 0x3fff;
    jit_flush(); jit_flushes = 0; for (int k = 0; k < STOPS; k++) stops[k].pc = 1;       // (empty, not address 0: a game may jump there)
    // jit_leave with a stale mark: at = pc
    extern void jit_stale(void);
    stale_code[0] = 2u << 26 | ((u32)jit_stale >> 2 & 0x3ffffff); stale_code[1] = 0; flush_icache(stale_code, 8);
    disable_interrupts();
    void *v[3] = { (void *)0x80000000, (void *)0x80000080, (void *)0x80000180 };
    for (int i = 0; i < 3; i++) {
        int pg = jit_paged(); u32 *s = (u32 *)(i < 2 ? pg ? jit_vec_page : jit_vec_tlb : pg ? jit_vec_gen_page : jit_vec_gen);
        u32 len = i < 2 ? pg ? jit_vec_page_end - jit_vec_page : jit_vec_tlb_end - jit_vec_tlb : pg ? jit_vec_gen_page_end - jit_vec_gen_page : jit_vec_gen_end - jit_vec_gen;
        assertf(len <= (i < 2 ? 128 : 256), "vector too long"); u32 *d = v[i];
        for (u32 k = 0; k < len / 4; k++) d[k] = s[k];
        flush_icache(d, 256);
    }
    enable_interrupts();
}

static __attribute__((noinline, section(".text.asks"))) void run_bad(void) {
    while (look_c(0), is_bad()) {
        if (cpu68k.cycles <= 0) return;
        if (bad_left < 0) { go_wary(); return; }
        if (cpu68k.irq && m68k_take_irq()) cpu68k.cycles -= 56;
        if (cpu68k.stopped) { cpu68k.cycles = 0; return; }
        int was = cpu68k.cycles; u32 pc = cpu68k.pc, p = pc & 0xffffff; const u8 *at = p >= 0xe00000 ? ram + (p & 0xffff) : p < 0x400000 && win[p >> 19] ? win[p >> 19] + (p & 0x7ffff) : 0;
        if (!at || pc & 1 || spy || hidden >= 0 || (p & 0xffff) >= 0xff80 || !cold_run(&cpu68k, (const u16 *)at, pc)) { if (cpu68k.cycles <= 0) return; cpu68k.cycles -= step68k(); }
        bad_left -= was - cpu68k.cycles; if (jit_want_flush & 3) return;
    }
    jit_want_flush &= ~BAD;
}
void jit_run(s32 cycles) { cpu68k.cycles = cycles; jit_go(); }
void jit_go(void) {
    while (cpu68k.cycles > 0) {
        if (jit_want_flush) {
            int want = jit_want_flush; if (want & 1) jit_flush(); else if (jit_want_flush &= BAD, want & 2) jit_forget(changed);
            if (want & BAD) { if (!jit_wary) { run_bad(); continue; } jit_want_flush &= ~BAD; }
        }
        if ((s32)(cpu68k.r[15] ^ cpu68k.r[15] << 1) < 0) cpu68k.r[15] &= 0xffffff;
        if (cpu68k.irq && m68k_take_irq()) cpu68k.cycles -= 56;
        if (cpu68k.stopped) { cpu68k.cycles = 0; return; }
        if (jit_one_step) {
            jit_one_step = 0; block_t *b = (cpu68k.pc & 0xffffff) < 0xe00000 ? find(cpu68k.pc) : 0;
            if (!(b && b->len ? run_part(b, 0, marks[-b->mark] & 0x7fff, 0, cpu68k.pc) : go_on(cpu68k.pc))) jit_interp_c();
            continue;
        }
        struct jit_ent *e = &JIT_ENT(cpu68k.pc);
        struct stop *q; void *c; if (e->pc != cpu68k.pc && (q = resume(cpu68k.pc)) && (c = stop_again(q))) { jit_enter(c); continue; }
        if (e->pc != cpu68k.pc && cold(cpu68k.pc)) { if (!go_on_cold(cpu68k.pc)) run_cold(); continue; }
        jit_enter(e->pc == cpu68k.pc ? e->code : jit_lookup(cpu68k.pc));
    }
}
__attribute__((noinline)) void jit_hot_end(void) { asm volatile(""); }       // see src/hot.txt

// The next place in the stack that a call came from. A jump to address 0 runs through the game's first words, which can change ra
__attribute__((cold)) u32 crash_caller(u32 sp) {
    extern u32 __text_start[], __text_end[];
    for (int k = 0; k < 256 && sp >> 23 == 0x100 && !(sp & 3); k++, sp += 4) { u32 *ra = *(u32 **)sp; if (ra > __text_start + 2 && ra < __text_end && !((u32)ra & 3) && (ra[-2] >> 26 == 3 || (ra[-2] & 0xfc00003f) == 9)) return (u32)ra; }
    return 0;
}
// For the screen after a crash (crash.c), which has a place of its own: the 68000's address of the instruction that a place
// in translated code belongs to, ~0: it isn't in there. Nothing is taken for granted.
__attribute__((section(".crash.text"))) u32 jit_crash_pc(u32 at) {
    u32 *a = (u32 *)(at & ~3); for (int k = 0; k < 8 && a >= code_base && a < code_end && IS_THUNK(a); k++) a = (u32 *)*(u32 *)((u32)a | 0x3c) - 1;
    if (!code_base || a < code_base || a >= code_end || (u32)a & 3) return ~0;
    const block_t *o = 0; if (PART_OF(a) >= nparts) return ~0;
    for (const block_t *b = &blocks[parts[PART_OF(a)].first], *e = end_of(PART_OF(a)); b < e; b++) if (b->start <= a && LANE(b->start) == LANE(a) && (!o || b->start > o->start)) o = b;
    if (!o) return ~0;
    int end = END_OF_MARKS(o), n = marks[-o->mark] & 0x7fff; u32 pc = o->pc & ~1;
    for (int k = o->mark + 1; k < end; k++) { if ((n += marks[-k] & 255) > a - o->start) break; pc += STEP(marks[1 - k]); }
    return pc & 0xffffff;
}
#ifdef DEBUG            // src/debug.c
u32 jit_code_left(void) { return (u8 *)code_end - (u8 *)code_base - jit_code_used(); }
#endif

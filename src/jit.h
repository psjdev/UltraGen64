#ifndef JIT_H
#define JIT_H
#include "m68k.h"
void jit_init(u32 code_bytes);     // 0: takes what memory is left
void jit_map(const void *rom, u32 rom_size, void *ram);   // physical homes of ROM and work RAM
int jit_hide(u32 from, u32 to, int on);                              // 1: done. See jit.c
extern const void *jit_open;                              // a cartridge's own memory at 300000
void jit_window(int w, const void *at);                    // one of its eight 512 KB pieces changes
void jit_flush(void);
int jit_ahead(void);
void jit_look_around(int us); int jit_pack(int full); void jit_busy(u32 pc, int n);
void jit_first(u32 bytes, u32 ticks);      // before the game starts, for so long at most
void jit_go(void);                 // runs until cpu68k.cycles is used up
void *jit_resume(u32 pc);          // where to go on behind an interrupt, 0: not known (the clocks are set for it)
void jit_enter(void *code);
extern struct jit_ent { u32 pc; void *code; } jit_table[0x4000];
// By the address' bits 1 to 14, but three places for four addresses: that way no entry lies where vdp, md and the frame of the
// translated code do in the data cache (1400 to 1BFF; tools/order.sh has the table begin at 1C00). jit_jump has the same.
#define JIT_ENT(pc) jit_table[((pc) >> 1 & 0x3fff) - ((pc) >> 3 & 0xff)]
extern u32 jit_x[16];         // words that jit_entry.S has at hand
// The word behind the instruction that reads a chip, for the bits that nothing drives. jit_x[8] is where the call came from. A
// place that was made for a chip has the word behind the call, in an instruction that does nothing (load() in jit.c); the
// others were made by jit_do_fault(), which keeps it at the end.
#define SEEN 0x34000000u
static inline u32 seen_word(void) { u32 *at = (u32 *)jit_x[8]; return at[-1] >> 16 == SEEN >> 16 ? at[-1] : ((u32 *)(jit_x[8] & ~63))[14]; }
#define jit_want_flush (((u8 *)jit_x)[52])      // before the next stretch: forget all translated code, do one instruction alone
#define jit_one_step (((u8 *)jit_x)[53])
extern u8 *jit_ram; extern const u8 *jit_rom;
void jit_run(s32 cycles);          // cpu68k.cycles counts down from here
extern int jit_max_insns;          // block length limit (tests set 1)
#define WARM 14                 // visits before a stretch is recompiled,
#define WARM_LATE 150           // and when much has been made in this frame already
extern int jit_warm, jit_made, z_made;  // (main.c sets them back for each frame)
extern u32 jit_blocks, jit_flushes, jit_faults, jit_steps;
extern int jit_step_ops[16];
u32 jit_code_used(void);
void jit_interp_c(void); void jit_wait_sample(void); void jit_wait_soon(void);
// a cartridge that is only partly in memory (pages.c)
#define ROM_VA 0x55800000        // as good as no game has something in the upper byte that looks like this
#define ROM_MOST 0x800000
const u8 *jit_pages(void *pool, u32 bytes, u32 cart_addr);
int jit_paged(void); void jit_page_window(int w, const void *at); void jit_page_hide(u32 from, u32 to, int on);
extern u32 jit_page_loads;
// where writes to the video chip that had to wait were called from lately, see jit_late()
struct late { u32 ra, gen, pc; void *o; int k, at, sum, rest; }; extern struct late lates[64]; extern u32 jit_flushes;
#define LATE_OF(ra, other) (&lates[(((ra) >> 2 ^ (ra) >> 8) & 63) ^ (other)])        // (two places for each: a loop can have two writes that would push each other out)
#define IS_LATE(l, r) ((l)->ra == (r) && (l)->gen == jit_flushes)
#endif

const u8 *jit_window_at(u32 a);            // the cartridge's byte there, up to the end of its 512 KB; 0: none
extern u8 *jit_ram;

// what debug.z64 adds (src/debug.c); here, so that the other ROMs stay the same to the last byte, line numbers and all
#ifdef DEBUG
extern u32 debug_ints; void debug_picture(u32 no, u32 used, int late, int store, const u32 *count, u8 *ram);
#define DEBUG_INT(l) if (l != 6) debug_ints++;
#define DEBUG_PICTURE(...) debug_picture(__VA_ARGS__);
#else
#define DEBUG_INT(l)
#define DEBUG_PICTURE(...)
#endif

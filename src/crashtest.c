// The emulator, but it crashes in picture 10 of the test game's first test: a number in front of the game says how (tests/crash.sh).
#include <libdragon.h>
#include "jit.h"
#include "z80.h"
#include "md.h"
extern const struct { u16 lo, hi; u32 *code, *other; } z_blk[]; extern int z_nblk;
void jit_c_sb(u32 a, u32 v), jit_c_sh(u32 a, u32 v), jit_c_sw(u32 a, u32 v); u32 jit_c_lh(u32 a); void jit_do_fault(u32 *epc, u32 va);
extern void *interrupt_exception_frame; extern u8 *vram;
static volatile float half = .5f; static u32 nowhere[1];
static void in_vblank(void *arg) { interrupt_exception_frame = 0; C0_WRITE_STATUS(C0_STATUS() & ~C0_STATUS_CU1); half = half * .5f; }      // as if libdragon didn't know that it is an interrupt
static __attribute__((noinline)) void inner(volatile u32 *p) { half = *p; }
static __attribute__((noinline)) void inner_write(volatile u32 *p) { *p = 1; }        // (reading there works: it's where the cartridge is)
static __attribute__((noinline)) void odd_stack(void) { asm volatile("addiu $29, $29, -12\n sd $31, 0($29)"); }      // a multiple of 4, not of 8
static void stop_at(u32 *code) { u32 *p = UncachedAddr(code); *p = 13; }      // BREAK
static void crash_now(void) {
    static int kind; if (kind || !jit_ram || *(u32 *)jit_ram != 0x42454e43 || *(u16 *)(jit_ram + 6) < 10) return;
    kind = io_read(0x101ffffc); debugf("crash test %d\n", kind);
    switch (kind) {
        case 1: inner((u32 *)0x30000010); break;
        case 2: vi_install_vblank_handler(in_vblank, 0); break;
        case 3: assertf(kind == 4, "crash test %d of %s", kind, "the screen after a crash"); break;
        case 4: for (int i = 0; i < 0x4000; i++) if (jit_table[i].code) jit_table[i].code = (void *)0x12345678; break;
        case 5: for (int i = 0; i < 0x4000; i++) if ((u32)jit_table[i].code >= 0x80100000) stop_at(jit_table[i].code); inst_cache_invalidate_all(); break;
        case 6: asm volatile("li $29, 0x12345670\n lw $31, 0($29)"); break;
        case 7: asm volatile("li $29, 0x12345670\n 1: b 1b"); break;
        case 8: md.rom = (u8 *)1; jit_ram = (u8 *)0x81fffff0; inner_write((u32 *)0x10); break;
        case 9: ((void (*)(void))nowhere[0])(); break;
        case 10: vram = (u8 *)0x40000000; break;
        case 11: for (int i = 0; i < z_nblk; i++) stop_at(z_blk[i].code); inst_cache_invalidate_all(); break;
        case 12: stop_at((u32 *)jit_c_sb); stop_at((u32 *)jit_c_sh); stop_at((u32 *)jit_c_sw); stop_at((u32 *)jit_c_lh); inst_cache_invalidate_all(); break;
        case 14: odd_stack(); break;
        case 15: inner((u32 *)((u32)nowhere + 2)); break;
        case 16: stop_at((u32 *)jit_do_fault); inst_cache_invalidate_all(); break;
        default: kind = -1;
    }
}
__attribute__((constructor)) static void crash_early(void) { if (io_read(0x101ffffc) == 13) debug_init_isviewer(), *(u32 *)0x10 = 1; }     // before there is a picture
static void poll_and_crash(void) { joypad_poll(); crash_now(); }
#define joypad_poll poll_and_crash
#include "main.c"

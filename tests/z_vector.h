// The traps of the Z80's translated code (z80jit.c), without the 68000's: as jit_vec_gen and jit_trap in src/jit_entry.S have them.
// 13: a trap. TLTI: too few clocks for a stretch, on at the code that the word in front of it names. Else to z_trap.
asm(".set noreorder\n.set noat\nzt_vec: mfc0 $26, $13\nandi $27, $26, 0x7c\nxori $27, $27, 13 << 2\nbnez $27, 1f\nmfc0 $27, $14\nlw $26, 0($27)\nsrl $26, $26, 16\nandi $26, $26, 31\nxori $26, $26, 10\n"
    "bnez $26, 2f\nlw $1, -4($27)\nmtc0 $1, $14\nnop\nnop\neret\n1: j inthandler\nnop\n2: move $31, $27\nlui $27, %hi(z_trap)\naddiu $27, $27, %lo(z_trap)\nmtc0 $27, $14\nnop\nnop\neret\nzt_vec_end:\n.set at\n.set reorder");
extern u32 zt_vec[], zt_vec_end[];
static void z_vector(void) { u32 *v = (u32 *)0x80000180; disable_interrupts(); for (int i = 0; zt_vec + i < zt_vec_end; i++) v[i] = zt_vec[i]; data_cache_hit_writeback(v, 128); inst_cache_hit_invalidate(v, 128); enable_interrupts(); }
// The sound chip's ports (src/ports.S) aren't there: back to the way through C, with the clocks out of the time (88: md.z80_t). snd_t_next 0: so for each look at the status too
asm(".set noreorder\n.set noat\n.macro CLOCKS to\nlui $1, %hi(md + 88)\nlw $1, %lo(md + 88)($1)\nsubu $6, $1, $6\nli $1, 15\ndiv $zero, $6, $1\nmflo $6\nj \\to\nsubu $6, $6, $30\n.endm\n.globl fm_put, fm_get\nfm_put: CLOCKS z_wr_c\nfm_get: CLOCKS z_rd_c\n.set at\n.set reorder");
u32 snd_t_next; u8 snd_t_flag; s32 snd_busy; u32 snd_told;

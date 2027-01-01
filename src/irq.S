# The interrupts of a frame, straight to the functions that take them. The RDK's way takes some 70 lines of the code cache each time.
# It still gets the cartridge's and the reset button's, those of the picture and the controllers when main.c wants it so (vi_own,
# pad_own), and all others that come together with one of these; so its own functions are registered as well.
#define zero $0
#define AT $1
#define v0 $2
#define v1 $3
#define a0 $4
#define a1 $5
#define a2 $6
#define a3 $7
#define t0 $8
#define t1 $9
#define t2 $10
#define t3 $11
#define t4 $12
#define t5 $13
#define t6 $14
#define t7 $15
#define t8 $24
#define t9 $25
#define k0 $26
#define k1 $27
#define gp $28
#define sp $29
#define ra $31
#define C0_SR    $12
#define C0_CAUSE $13
#define C0_EPC   $14
#define FRAME 208
#define REST  (FRAME - 176)     // 32 bytes below belong to the functions called
    .set noreorder
    .set noat
    .section .text.int_fast, "ax", @progbits
    .weak sp_done, dp_done, ai_irq, vblank
    .comm vi_own, 4, 4          # the picture and the controllers belong to main.c, not to the RDK
    .comm pad_own, 4, 4
    lui gp, 0                   # (never run: here ends the way back that the RDK's backtrace looks for)
    .globl int_fast
int_fast:                       # from jit_vec_gen
    mfc0 k0, C0_CAUSE
    lui k1, 0xa430
    andi k0, k0, 0x1800         # the reset button, the cartridge's own
    bnez k0, 9f
    lw k0, 8(k1)                # MI_INTR
    lw k1, 12(k1)               # MI_MASK
    and k0, k0, k1
    andi k1, k0, 0x12           # SI (masked while we read the controllers), PI
    bnez k1, 9f
    andi k1, k0, 8              # VI: ours?
    beqz k1, 1f
    lw k1, %gp_rel(vi_own)(gp)
    beqz k1, 9f
    nop                         # (never a branch behind a branch: undefined, and gopher64 went on below)
1:  beqz k0, 8f
    addiu k1, sp, -FRAME        # (sp itself changes in a way that the backtrace doesn't take for a function's start)
    sd ra, REST+0(k1); sd AT, REST+8(k1); sd v0, REST+16(k1); sd v1, REST+24(k1); sd a0, REST+32(k1); sd a1, REST+40(k1)
    sd a2, REST+48(k1); sd a3, REST+56(k1); sd t0, REST+64(k1); sd t1, REST+72(k1); sd t2, REST+80(k1); sd t3, REST+88(k1)
    sd t4, REST+96(k1); sd t5, REST+104(k1); sd t6, REST+112(k1); sd t7, REST+120(k1); sd t8, REST+128(k1); sd t9, REST+136(k1)
    mflo t0
    mfhi t1
    mfc0 t2, C0_EPC
    mfc0 t3, C0_SR
    sd t0, REST+144(k1); sd t1, REST+152(k1); sw t2, REST+160(k1); sw t3, REST+164(k1)
    lui t0, 0xdfff              # no FPU (its registers aren't kept), no interrupts, but a crash in there may be one of its own
    ori t0, t0, 0xffe4
    and t3, t3, t0
    move sp, k1
    mtc0 t3, C0_SR
    andi t0, k0, 1
    beqz t0, 1f
    sw k0, REST+168(sp)
    lui t0, 0xa404
    li t1, 8
    jal sp_done
    sw t1, 16(t0)
    lw k0, REST+168(sp)
1:  andi t0, k0, 4
    beqz t0, 2f
    lui t0, 0xa450
    jal ai_irq
    sw zero, 12(t0)
    lw k0, REST+168(sp)
2:  andi t0, k0, 0x20
    beqz t0, 3f
    lui t0, 0xa430
    li t1, 0x800
    jal dp_done
    sw t1, 0(t0)
    lw k0, REST+168(sp)
3:  andi t0, k0, 8
    beqz t0, 4f
    lui t0, 0xa440
    jal vblank
    sw zero, 16(t0)
4:  lw t3, REST+164(sp)
    lw t2, REST+160(sp)
    ld t0, REST+144(sp)
    ld t1, REST+152(sp)
    mtc0 t3, C0_SR
    mtlo t0
    mthi t1
    mtc0 t2, C0_EPC
    ld ra, REST+0(sp); ld AT, REST+8(sp); ld v0, REST+16(sp); ld v1, REST+24(sp); ld a0, REST+32(sp); ld a1, REST+40(sp)
    ld a2, REST+48(sp); ld a3, REST+56(sp); ld t0, REST+64(sp); ld t1, REST+72(sp); ld t2, REST+80(sp); ld t3, REST+88(sp)
    ld t4, REST+96(sp); ld t5, REST+104(sp); ld t6, REST+112(sp); ld t7, REST+120(sp); ld t8, REST+128(sp); ld t9, REST+136(sp)
    addiu sp, sp, FRAME
8:  move k1, zero               # wakes SLEEP()
    eret
9:  j inthandler
    move k1, zero
# void int_library(void): the picture and the controllers back to the RDK
    .section .text.unlikely.int_library, "ax", @progbits
    .globl int_library
int_library:
    lui v0, 0xa480
1:  lw v1, 24(v0)               # SI_STATUS
    andi v1, v1, 3
    bnez v1, 1b
    li v1, 8
    sw zero, 24(v0)
    lui v0, 0xa430
    sw v1, 12(v0)               # its interrupt is on again
    sw zero, %gp_rel(vi_own)(gp)
    jr ra
    sw zero, %gp_rel(pad_own)(gp)

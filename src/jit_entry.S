# Entry, exit and slow-path glue between C and translated 68000 code.
# Register use in translated code:
#   s0-s7 = D0-D7   t0-t7 = A0-A7   t8 = N   t9 = Z   a1 = C   a2 = V   a3 = X
#   fp = cycles left   sp = the frame that holds cpu68k   at v0 v1 a0 ra = scratch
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
#define s0 $16
#define s1 $17
#define s2 $18
#define s3 $19
#define s4 $20
#define s5 $21
#define s6 $22
#define s7 $23
#define t8 $24
#define t9 $25
#define k0 $26
#define k1 $27
#define gp $28
#define sp $29
#define fp $30
#define ra $31
#define AT $1
#define C0_BADVADDR $8
#define C0_STATUS $12
#define C0_CAUSE $13
#define C0_EPC $14
#define C0_ENTRYLO0 $2
#define C0_ENTRYLO1 $3
    .set noreorder
    .set noat
#define CTX   32
#define R(n)  (CTX + 4*(n))
#define FN    (CTX + 0x40)
#define FZ    (CTX + 0x44)
#define FC    (CTX + 0x48)
#define FV    (CTX + 0x4C)
#define FX    (CTX + 0x50)
#define PC    (CTX + 0x54)
#define CYC   (CTX + 0x58)
#define SUPER (CTX + 0x60)
#define TRACE (CTX + 0x61)
#define IMASK (CTX + 0x62)
#define IRQ   (CTX + 0x64)
#define X     (CTX + 0x80)      /* the slow path's own words */
#define zero $0
#define X_ADDR (X + 0)
#define X_VAL  (X + 4)
#define X_RA   (X + 8)
#define X_AT   (X + 12)
#define X_V0   (X + 16)
#define X_V1   (X + 20)
#define X_A0   (X + 24)
#define X_EPC  (X + 28)
#define X_RET  (X + 32)
#define X_CSP  (X + 36)
#define X_LATE (X + 40)
#define X_LINES (X + 44)        /* the last line that counts for line interrupts, 0: jit_line is not to be used */
#define X_BLANK (X + 48)        /* the 68000 clock at which the lines are over */
#define X_WANT  (X + 52)        /* jit_want_flush, jit_one_step */
#define X_HPC   (X + 56)        /* where the program takes line interrupts */
#define X_LINE  (X + 60)
#define VDP_REG0  0
#define VDP_REG1  1
#define VDP_REG10 10
#define VDP_ADDR  240
#define VDP_FILL  260
#define VDP_VINT  245
#define VDP_ODD   244
#define VDP_DMA_END 256
#define VDP_MARKED 596
#define VDP_MARKS 600
#define FRAME_HEIGHT 3940
#define MD_LINES  68
#define MD_PAL    168
#define VDP_HINT  246
#define VDP_HC    248
#define VDP_LINE  252
#define MD_END    72
#define MD_HELD   76
#define MD_CLK    80
#define MD_CLKS   84
#define MD_LATE   120

    .section .bss.jitframe, "aw", @nobits
    .balign 16
    .space 16384
    .globl jit_frame
jit_frame:
    .space 32
    .globl cpu68k
cpu68k:
    .space 0x80
    .globl jit_x
jit_x:
    .space 64

    .section .text.jit_regs, "ax", @progbits
# The 68000's registers into the frame and back: one copy for everything that goes to C. save_all and save_t return to ra, load_all and
# load_t too, with which they also go on elsewhere. Only ra and what is loaded change. (D0 to D7 are in registers that C keeps: _t is
# all but those.)
save_all:
    sw s0, R(0)(sp);  sw s1, R(1)(sp);  sw s2, R(2)(sp);  sw s3, R(3)(sp)
    sw s4, R(4)(sp);  sw s5, R(5)(sp);  sw s6, R(6)(sp);  sw s7, R(7)(sp)
save_t:
    sw t0, R(8)(sp);  sw t1, R(9)(sp);  sw t2, R(10)(sp); sw t3, R(11)(sp)
    sw t4, R(12)(sp); sw t5, R(13)(sp); sw t6, R(14)(sp); sw t7, R(15)(sp)
    sw t8, FN(sp); sw t9, FZ(sp); sw a1, FC(sp); sw a2, FV(sp); sw a3, FX(sp)
    jr ra
    sw fp, CYC(sp)
load_all:
    lw s0, R(0)(sp);  lw s1, R(1)(sp);  lw s2, R(2)(sp);  lw s3, R(3)(sp)
    lw s4, R(4)(sp);  lw s5, R(5)(sp);  lw s6, R(6)(sp);  lw s7, R(7)(sp)
load_t:
    lw t0, R(8)(sp);  lw t1, R(9)(sp);  lw t2, R(10)(sp); lw t3, R(11)(sp)
    lw t4, R(12)(sp); lw t5, R(13)(sp); lw t6, R(14)(sp); lw t7, R(15)(sp)
    lw t8, FN(sp); lw t9, FZ(sp); lw a1, FC(sp); lw a2, FV(sp); lw a3, FX(sp)
    jr ra
    lw fp, CYC(sp)
    .section .text.jit_entry, "ax", @progbits

# void jit_enter(void *code), void jit_lines(void *code, int last, u32 blank): with jit_line for line interrupts
    .globl jit_enter, jit_lines
jit_enter:
    li a1, 0
jit_lines:
    addiu sp, sp, -96
    sd s0, 0(sp);  sd s1, 8(sp);  sd s2, 16(sp); sd s3, 24(sp)
    sd s4, 32(sp); sd s5, 40(sp); sd s6, 48(sp); sd s7, 56(sp)
    sd fp, 64(sp); sd ra, 72(sp); sd gp, 80(sp)
    la v1, jit_frame
    sw sp, X_CSP(v1)
    sw a1, X_LINES(v1)
    sw a2, X_BLANK(v1)
    move ra, a0
    b load_all
    move sp, v1

# leave with the 68000 pc in at
    .globl jit_leave
jit_leave:
    lw v0, X_LINES(sp)
    bnez v0, 8f
    sw AT, PC(sp)
    .globl jit_leave_nopc
jit_leave_nopc:
    jal save_all
    nop
left:                           # all of it is in the frame
    lw sp, X_CSP(sp)
    ld s0, 0(sp);  ld s1, 8(sp);  ld s2, 16(sp); ld s3, 24(sp)
    ld s4, 32(sp); ld s5, 40(sp); ld s6, 48(sp); ld s7, 56(sp)
    ld fp, 64(sp); ld ra, 72(sp); ld gp, 80(sp)
    jr ra
    addiu sp, sp, 96
8:  j jit_line                      # (too far for a branch, in some orders of src/hot.txt)
    nop

# too few clocks for a whole stretch: its first instruction alone, or if there are none left at all, out
    .globl jit_short
jit_short:                          # from jit_trap: too few clocks for what begins at ra. at: the word in front of it
    srl v0, AT, 26
    addiu v0, v0, -10
    sltiu v1, v0, 5             # an instruction that holds the 68000's address?
    beqz v1, 2f
    srl v1, AT, 21
    andi v1, v1, 31
    sll v1, v1, 17
    andi AT, AT, 0xffff
    sll AT, AT, 1
    or AT, AT, v1
    xori v1, v0, 4
    beqz v1, 3f
    sll v0, v0, 22
    or AT, AT, v0
    b 2f
    ori AT, AT, 1
3:  lui v0, 0xffc0              # (work RAM as FFxxxx, with FF on top)
    or AT, AT, v0
    ori AT, AT, 1
2:  bgtz fp, 1f
    nop
    b jit_leave
    xori AT, AT, 1
1:  move v0, ra
    jal save_t
    move a0, AT
    jal jit_do_short
    move a1, v0
    b load_t
    move ra, v0

# what is left at the place of a stretch that can stop anywhere, after the one that replaced it has gone (ask_at() in jit.c). at: its
# address with bit 0 set. Not by jit_jump: the normal stretch has too few clocks and would lead back here, for ever.
    .globl jit_ask_odd
jit_ask_odd:
    bgtz fp, 1f
    nop
    b jit_leave
    xori AT, AT, 1
1:  jal save_t
    move a0, AT
    jal jit_do_odd
    nop
    b load_t
    move ra, v0

# an exit that isn't linked yet; ra tells which
    .globl jit_link
jit_link:
    addiu a0, ra, -8
    jal save_t
    nop
    jal jit_do_link
    nop
2:  bnez v0, load_t
    move ra, v0
    la ra, jit_leave_nopc
    b load_t
    nop

# the old place of a stretch that jit_pack() has moved (has_moved() in jit.c); ra: 8 behind the exit that led there, at: its number
    .globl jit_moved
jit_moved:
    addiu a0, ra, -8
    jal save_t
    nop
    jal jit_do_moved
    move a1, AT
    b 2b
    nop

# jump to the 68000 address in at
    .globl jit_jump
jit_jump:
    blez fp, jit_leave          # nothing is translated before it's needed
    srl v0, AT, 1               # JIT_ENT in jit.h
    srl v1, AT, 3
    andi v0, v0, 0x3fff
    andi v1, v1, 0xff
    subu v0, v0, v1
    sll v0, v0, 3
    lui v1, %hi(jit_table)
    addu v1, v1, v0
    lw v0, %lo(jit_table)(v1)
    bne v0, AT, 1f
    lw v0, %lo(jit_table+4)(v1)
    jr v0
    nop
1:  jal save_t
    sw AT, PC(sp)
    jal jit_lookup
    move a0, AT
    b load_t
    move ra, v0

# one instruction by the interpreter; pc is already stored. Goes on in the block.
    .globl jit_interp
jit_interp:
    la v1, jit_interp_c
with_all:                       # the C function v1, with at for it. Out: at = what it returns
    sw ra, X_RET(sp)
    jal save_all
    move a0, AT
    jalr v1
    nop
    lw ra, X_RET(sp)
    b load_all
    move AT, v0

# in front of a place that a waiting loop comes back to (wait.c), at = the place
    .globl jit_wait
jit_wait:                           # at: the 68000's pc
    srl v1, AT, 1
    andi v1, v1, 31
    lui v0, %hi(jit_quiet)
    addu v1, v1, v0
    lbu v0, %lo(jit_quiet)(v1)
    beqz v0, 1f
    addiu v0, v0, -1
    jr ra
    sb v0, %lo(jit_quiet)(v1)
1:  sw ra, X_RET(sp)
    jal save_all
    move a0, AT
    jal jit_wait_c
    nop
    beqz v0, load_all
    lw ra, X_RET(sp)
    b left
    nop

# As the clocks run out, or an interrupt may come in again: the next line interrupt, without leaving, as md_lines() in
# lines.c would do it. Whatever is not just that goes there. at = the 68000's pc, also stored; v0 = X_LINES
    .section .text.jit_line, "ax", @progbits
    .weak vdp                # (the tests of the translator alone have none)
    .weak z_trap
    .globl jit_line
jit_line:
    lui v1, %hi(md)
    lw a0, %lo(md + MD_HELD)(v1)
    lhu ra, X_WANT(sp)
    or a0, a0, ra
    lw v1, %lo(md + MD_END)(v1)
    andi AT, AT, 1
    or a0, a0, AT
    lw ra, SUPER(sp)                # and TRACE, IMASK, STOPPED: 1, 0, 0 to 7, 0
    lui AT, 0x0100
    xor ra, ra, AT
    sltiu ra, ra, 0x800
    xori ra, ra, 1
    or a0, a0, ra
    addiu ra, t7, -6
    lui AT, 0xe000
    sll ra, ra, 8
    sltu ra, ra, AT                 # the stack: in the memory, at an even place, all of it
    or a0, a0, ra
    andi AT, t7, 1
    or a0, a0, AT
    andi AT, t7, 0xffff
    sltiu AT, AT, 6
    or a0, a0, AT
    bnez a0, 9f
    lui a0, %hi(vdp)
    addiu a0, a0, %lo(vdp)
    lbu AT, VDP_VINT(a0)
    beqz AT, 1f
    lbu ra, VDP_REG1(a0)
    andi ra, ra, 0x20
    bnez ra, 9f
1:  lw ra, IRQ(sp)
    beqz ra, 2f
    lui AT, %hi(md + MD_LATE)
    lw AT, %lo(md + MD_LATE)(AT)
    bnez AT, 9f
    nop
2:  blez fp, 3f
    lbu AT, IMASK(sp)
    sltu AT, AT, ra
    beqz AT, 9f
    lbu ra, VDP_HINT(a0)
    beqz ra, 9f
    lbu ra, VDP_REG0(a0)
    andi ra, ra, 0x10
    bnez ra, 5f
    nop
9:  j jit_leave_nopc
    nop
3:  subu v1, v1, fp                 # now
    lw AT, X_BLANK(sp)
    sltu AT, v1, AT
    beqz AT, 9b
    lbu AT, IMASK(sp)
    sltiu AT, AT, 4
    bnez AT, 1f
    lbu ra, VDP_HINT(a0)
    bnez ra, 9b                     # not taken for a while: lines.c goes on over them
    nop
1:
    lbu ra, VDP_REG0(a0)
    andi ra, ra, 0x10
    beqz ra, 9b
    lw AT, VDP_HC(a0)               # the counter begins anew after this line; the one that it comes to an end on next
    lw ra, VDP_LINE(a0)
    addu ra, ra, AT
    slt AT, v0, ra
    bnez AT, 9b
    lbu AT, VDP_REG10(a0)
    addiu ra, ra, 1
    sw ra, X_LINE(sp)
    addu AT, AT, ra
    slt ra, v0, AT
    bnez ra, 4f
    lw v0, X_BLANK(sp)
    li ra, 3420 << 10               # its time, by TO_68K
    multu AT, ra
    mflo AT
    li ra, (3420 - 2690) << 10
    subu AT, AT, ra
    lui ra, %hi(md + MD_CLK)
    lw ra, %lo(md + MD_CLK)(ra)
    multu AT, ra
    mfhi AT
    srl AT, AT, 12
    sltu ra, v1, AT
    beqz ra, 9b                     # that late already
    sltu ra, AT, v0
    beqz ra, 4f
    nop
    move v0, AT
4:  lui ra, %hi(md)
    sw v0, %lo(md + MD_END)(ra)
    subu fp, v0, v1
    lw AT, X_LINE(sp)
    lbu ra, VDP_REG10(a0)
    sw AT, VDP_LINE(a0)
    sw ra, VDP_HC(a0)
    lbu v0, IMASK(sp)
    sltiu v0, v0, 4
    li ra, 1
    bnez v0, 5f
    li v0, 4
    sb ra, VDP_HINT(a0)             # it has to wait
    sw v0, IRQ(sp)
    j jit_jump
    lw AT, PC(sp)
5:  sb zero, VDP_HINT(a0);          .ifdef DEBUG; lui v0, %hi(debug_ints); lw v1, %lo(debug_ints)(v0); addiu v1, v1, 1; sw v1, %lo(debug_ints)(v0); .endif
    sw zero, IRQ(sp)
    lbu v1, IMASK(sp)               # the status register, as jit_getsr
    sll v0, a3, 4
    sll v1, v1, 8
    or v1, v1, v0
    ori v1, v1, 0x2000
    srl v0, t8, 31
    sll v0, v0, 3
    or v1, v1, v0
    sltiu v0, t9, 1
    sll v0, v0, 2
    or v1, v1, v0
    srl v0, a2, 31
    sll v0, v0, 1
    or v1, v1, v0
    or v1, v1, a1
    lui v0, %hi(jit_ram)
    lw v0, %lo(jit_ram)(v0)
    addiu t7, t7, -6
    andi AT, t7, 0xffff
    addu v0, v0, AT
    lw AT, PC(sp)
    sh v1, 0(v0)
    srl v1, AT, 16
    sh v1, 2(v0)
    sh AT, 4(v0)
    li v1, 4
    sb v1, IMASK(sp)
    lw AT, X_HPC(sp)
    addiu fp, fp, -56
    j jit_jump
    sw AT, PC(sp)
    .section .text.jit_sr, "ax", @progbits
# the status register: from at (v1: an interrupt may come in now, or anything else that C has to look at), and to at
    .globl jit_setsr, jit_getsr, jit_rte
jit_setsr:
    lbu v0, SUPER(sp)
    andi v1, AT, 0xa000
    xori v1, v1, 0x2000
    beqz v0, 2f
    srl v0, AT, 8
    bnez v1, 2f
    andi v0, v0, 7
    sb v0, IMASK(sp)
    sb zero, TRACE(sp)
    lw v1, IRQ(sp)
    andi a1, AT, 1
    andi a2, AT, 2
    sll a2, a2, 30
    andi t8, AT, 8
    sll t8, t8, 28
    andi t9, AT, 4
    xori t9, t9, 4
    andi a3, AT, 16
    srl a3, a3, 4
    jr ra
    sltu v1, v0, v1
2:  j jit_setsr_c
    nop
jit_getsr:
    lbu v0, TRACE(sp)
    lbu v1, SUPER(sp)
    sll v0, v0, 15
    sll v1, v1, 13
    or AT, v0, v1
    lbu v0, IMASK(sp)
    sll v1, a3, 4
    sll v0, v0, 8
    or AT, AT, v0
    or AT, AT, v1
    srl v0, t8, 31
    sll v0, v0, 3
    sltiu v1, t9, 1
    sll v1, v1, 2
    or AT, AT, v0
    or AT, AT, v1
    srl v0, a2, 31
    sll v0, v0, 1
    or AT, AT, v0
    jr ra
    or AT, AT, a1
# rarely needed: not in the part of the instruction cache that is kept free (see src/hot.txt)
    .section .text.jit_cold, "ax", @progbits
jit_setsr_c:
    lbu v0, SUPER(sp)
    beqz v0, jit_user
    sw ra, X_RET(sp)
    jal save_all
    move a0, AT
    jal m68k_set_sr
    nop
    lw ra, X_RET(sp)
    j load_all
    li v1, 1
# not allowed in user mode: ra = where it was called from
    .globl jit_user
jit_user:
    move v0, ra
    jal save_all
    nop
    jal jit_user_c
    move a0, v0
    j left
    nop
    .globl jit_setccr
jit_setccr:
    andi a1, AT, 1
    andi a2, AT, 2
    sll a2, a2, 30
    andi t8, AT, 8
    sll t8, t8, 28
    andi t9, AT, 4
    xori t9, t9, 4
    andi a3, AT, 16
    jr ra
    srl a3, a3, 4

    .section .text.jit_div, "ax", @progbits
# DIVU and DIVS: v1 / v0 to v1 (as it was if the result is too big), the flags and the time; v0: 1 if by zero
    .globl jit_divu, jit_divs, jit_div0
    .macro ONES q                   # the time is shorter by two for each one in the upper 15 bits of the result
    srl v0, \q, 1
    andi v0, v0, 0x7fff
    lui a0, %hi(jit_ones)
    addiu a0, a0, %lo(jit_ones)
    andi ra, v0, 0xff
    addu ra, ra, a0
    srl v0, v0, 8
    addu v0, v0, a0
    lbu ra, 0(ra)
    lbu v0, 0(v0)
    addu fp, fp, ra
    addu fp, fp, v0
    .endm
jit_divu:
    andi v0, v0, 0xffff
    beqz v0, 9f
    srl a1, v1, 16
    sltu a1, a1, v0
    beqz a1, 8f
    ori a1, zero, 0x8000
    divu zero, v1, v0
    sltu a1, a1, v0
    sw ra, X_RET(sp)
    bnez a1, 5f
    nop
    mflo AT
    mfhi v1
    addiu fp, fp, -136
    ONES AT
4:  sll v1, v1, 16
    or v1, v1, AT
    sll t8, AT, 16
    move t9, t8
    li a1, 0
    li a2, 0
    lw ra, X_RET(sp)
    jr ra
    li v0, 0
5:  sll v0, v0, 16                  # a big divisor: step by step
    li a2, 15
    addiu fp, fp, -76
6:  bltz v1, 7f
    sll v1, v1, 1
    addiu fp, fp, -4
    sltu AT, v1, v0
    bnez AT, 1f
    addiu a2, a2, -1
    addiu fp, fp, 2
    b 1f
    subu v1, v1, v0
7:  subu v1, v1, v0
    addiu a2, a2, -1
1:  bnez a2, 6b
    nop
    mflo AT
    b 4b
    mfhi v1
8:  addiu fp, fp, -10
    li a1, 0
    lui a2, 0x8000
    jr ra
    li v0, 0
9:  jr ra
    li v0, 1

jit_divs:
    beqz v0, 9b
    sra a1, v1, 31
    xor a0, v1, a1
    subu a0, a0, a1
    sra a2, v0, 31
    xor AT, v0, a2
    subu AT, AT, a2
    srl v0, a0, 16
    sltu v0, v0, AT
    beqz v0, 8f
    sw v1, X_VAL(sp)
    divu zero, a0, AT
    sw ra, X_RET(sp)
    addu fp, fp, a1
    addu fp, fp, a1
    bnez a2, 1f
    addiu fp, fp, -152
    sll v0, a1, 2
    addu fp, fp, v0
    addiu fp, fp, 2
1:  mflo AT
    mfhi v1
    ONES AT
    lw ra, X_RET(sp)
    xor a2, a2, a1
    xor AT, AT, a2
    subu AT, AT, a2
    xor v1, v1, a1
    subu v1, v1, a1
    sll v0, AT, 16
    sra v0, v0, 16
    bne v0, AT, 7f
    sll v1, v1, 16
    andi v0, AT, 0xffff
    or v1, v1, v0
    move t8, AT
    move t9, AT
    li a1, 0
    li a2, 0
    jr ra
    li v0, 0
8:  addiu fp, fp, -16
    sll v0, a1, 1
    addu fp, fp, v0
7:  lw v1, X_VAL(sp)
    li a1, 0
    lui a2, 0x8000
    jr ra
    li v0, 0
jit_div0:                           # at = the next instruction
    jal save_all
    sw AT, PC(sp)
    jal jit_div0_c
    nop
    j left
    nop
    .section .text.jit_sr, "ax", @progbits
# RTE, at = its address
jit_rte:
    sw AT, PC(sp)
    andi v0, t7, 0xffff
    sltiu v1, v0, 0xfffb
    beqz v1, 3f
    andi v1, t7, 1
    bnez v1, 3f
    srl v1, t7, 21
    andi v1, v1, 7
    li ra, 7
    bne v1, ra, 3f
    lbu v1, SUPER(sp)
    beqz v1, 3f
    lui v1, %hi(jit_ram)
    lw v1, %lo(jit_ram)(v1)
    addu v0, v0, v1
    lhu AT, 0(v0)
    lhu v1, 2(v0)
    lhu v0, 4(v0)
    andi AT, AT, 0xa71f
    andi ra, AT, 0xa000
    xori ra, ra, 0x2000
    bnez ra, 3f
    sll v1, v1, 16
    or v0, v0, v1
    sw v0, PC(sp)
    addiu t7, t7, 6
    jal jit_setsr
    addiu fp, fp, -20
    bnez v1, 4f
    lw AT, PC(sp)
    j jit_jump
    nop
3:  jal jit_interp
    nop
4:  j jit_leave_nopc
    nop

# after a turn of a loop that writes to the video chip: at = what it does (bulk.c)
    .globl jit_bulk
    .weak jit_bulk_c
jit_bulk:
    lui v1, %hi(jit_bulk_c)
    j with_all
    addiu v1, v1, %lo(jit_bulk_c)

# a row of moves to the video chip: at = which (jit.c, row_of). Out: at = 1 if they are done
    .globl jit_row
    .weak jit_row_c
jit_row:
    lui v1, %hi(jit_row_c)
    j with_all
    addiu v1, v1, %lo(jit_row_c)

# the end of a turn of a loop that waits for a chip: at = the chip's address, v0 = clocks a turn, v1 = bits it looks at
    .section .text.jit_idle, "ax", @progbits
    .globl jit_idle
jit_idle:
    sw ra, X_RET(sp)
    jal save_t
    move a0, v0
    move a1, AT
    jal jit_idle_c
    move a2, v1
    j load_t
    lw ra, X_RET(sp)

    .section .text.jit_slow, "ax", @progbits
# Slow reads and writes: address in X_ADDR, value in X_VAL. All registers live on.
# A place that once met a chip may later work on the 68000's memory (an unpacker used for both): that is looked at first, but for words and
# long words written, where it's the video chip most of the time.
    .macro IN                       # what the ways through C need free: a0 and ra too
    sw ra, X_RET(sp)
    sw a0, X_A0(sp)
    .endm
# The usual case, a byte (ram_b) or a word (ram_h) in the 68000's memory, needs no more than AT, v0, v1 and ra. Out: v0 = the place, or 0
# with at = the address and v1 = bits 16 to 23 of it.
    .macro RAM fn                   # goes on at 1 if it is something else, ready for the ways through C
    sw ra, X_RET(sp)
    jal \fn
    sw AT, X_AT(sp)
    beqz v0, 1f
    sw a0, X_A0(sp)
    .endm
ram_h:
    sw v1, X_V1(sp)
    lw AT, X_ADDR(sp)
    andi v1, AT, 1
    beqz v1, 1f
    sw v0, X_V0(sp)
    jr ra
    move v0, zero
ram_b:
    sw v1, X_V1(sp)
    lw AT, X_ADDR(sp)
    sw v0, X_V0(sp)
1:  srl v1, AT, 16
    andi v1, v1, 0xff
    sltiu v0, v1, 0xe0
    bnez v0, 2f
    lui v0, %hi(jit_ram)
    lw v0, %lo(jit_ram)(v0)
    andi AT, AT, 0xffff
    jr ra
    addu v0, v0, AT
2:  jr ra
    move v0, zero
ram_in:                             # a0: how many bytes less one. Out: v0 = the place in memory, or 0; at = the address
    sw AT, X_AT(sp); sw v0, X_V0(sp); sw v1, X_V1(sp)
    lw AT, X_ADDR(sp)
ram_at:
    srl v0, AT, 21
    andi v0, v0, 7
    xori v0, v0, 7
    andi v1, a0, 1                  # even for all but bytes, ...
    and v1, v1, AT
    or v0, v0, v1
    andi AT, AT, 0xffff
    addu v1, AT, a0                 # ... and not over the end
    srl v1, v1, 16
    or v0, v0, v1
    bnez v0, 1f
    lui v0, %hi(jit_ram)
    lw v0, %lo(jit_ram)(v0)
    jr ra
    addu v0, v0, AT
1:  lw AT, X_ADDR(sp)
    jr ra
    move v0, zero
slow_in:
    jal save_t
    lw a0, X_ADDR(sp)
    jalr AT
    lw a1, X_VAL(sp)
    sw v0, X_VAL(sp)
back_t:                             # to where it came from
    lw ra, X_RET(sp)
    lw AT, X_AT(sp); lw v0, X_V0(sp); lw v1, X_V1(sp)
    j load_t
    lw a0, X_A0(sp)
fast_out:                           # done by fast.c
    b fast_done
    lw fp, CYC(sp)
fast_val:
    sw v1, X_VAL(sp)
fast_done:
    lw ra, X_RET(sp)
fast_ra:
    lw AT, X_AT(sp); lw v0, X_V0(sp); lw v1, X_V1(sp)
    jr ra
    lw a0, X_A0(sp)
    .macro SLOW name, fn, ld, ext
    .globl \name
\name:
    RAM ram_h
    b fast_val
    \ld
1:  jal vdp_stat
    nop
    bltz v0, 2f
    \ext
    b fast_done
    sw v0, X_VAL(sp)
2:
    lui AT, %hi(\fn)
    b slow_in
    addiu AT, AT, %lo(\fn)
    .endm
    SLOW jit_s_lh,  jit_c_lh, "lh $3, 0($2)", "sll $2, $2, 16; sra $2, $2, 16"
    SLOW jit_s_lhu, bus_r16,  "lhu $3, 0($2)", "nop"
    .globl jit_s_lw
jit_s_lw:
    IN
    jal ram_in
    li a0, 3
    bnez v0, 1f
    lui AT, %hi(jit_c_lw)
    b slow_in
    addiu AT, AT, %lo(jit_c_lw)
1:  ulw v1, 0(v0)
    b fast_done
    sw v1, X_VAL(sp)

# The video chip's status, if at is its address (C00004 to C00007), as status() in vdp.c has it: v0, or -1. Changes at, v0, v1, a0, ra. Games
# that write to the chip word by word ask whether its queue is full before each of them.
    .section .text.vdp_stat, "ax", @progbits
    .weak frame, vdp_stat       # (tests/t_jit.c has other things at that address)
vdp_stat:
    lui v0, 0xff
    ori v0, v0, 0x1c
    and v0, v0, AT
    lui v1, 0xc0
    ori v1, v1, 4
    bne v0, v1, 9f
    lui v1, %hi(md)
    addiu v1, v1, %lo(md)
    sw a1, FC(sp); sw a2, FV(sp); sw a3, FX(sp); sw t8, FN(sp)
    lw v0, MD_END(v1)
    lw a0, MD_HELD(v1)
    lw t8, MD_CLKS(v1)
    subu v0, v0, a0
    subu v0, v0, fp
    multu v0, t8
    lui a0, %hi(vdp)
    addiu a0, a0, %lo(vdp)
    li a3, 3420
    mflo v0
    srl v0, v0, 10                  # now, in master clocks
    sll a1, t8, 1                   # (the time of 12 clocks: 12 * clk >> 10)
    divu zero, v0, a3
    addu a1, a1, t8
    srl a1, a1, 8
    lw a2, %gp_rel(queue_end)(gp)   # the interrupt of the first line below the picture has come, or does before this instruction ends
    subu a2, a2, v0
    addiu a2, a2, -1
    sltu a2, a2, a1
    lbu a1, VDP_VINT(a0)
    lbu t8, MD_PAL(v1)
    sltu a1, zero, a1
    or a2, a2, a1
    sll a2, a2, 7
    or a2, a2, t8
    ori a2, a2, 0x3600
    lw t8, VDP_DMA_END(a0)
    lbu a1, VDP_ODD(a0)
    sltu t8, v0, t8
    sll t8, t8, 1
    or a2, a2, t8
    sltu a1, zero, a1
    sll a1, a1, 4
    or a2, a2, a1
    mfhi a1
    mflo t8
    slti a3, a1, 2690
    xori a3, a3, 1
    addu t8, t8, a3                 # the line
    addiu a1, a1, -100              # the horizontal blank
    sltiu a1, a1, 2905 - 100
    xori a1, a1, 1
    sll a1, a1, 2
    or a2, a2, a1
    lbu a1, VDP_REG1(a0)
    andi a1, a1, 0x40
    beqz a1, 1f                     # off, or below the picture
    lw a3, %gp_rel(frame)(gp)
    lw a3, FRAME_HEIGHT(a3)
    slt a3, t8, a3
    bnez a3, 2f
    lw a1, MD_LINES(v1)
    addiu a1, a1, -1
    slt a1, t8, a1
    beqz a1, 2f
    nop
1:  ori a2, a2, 8
2:  sb zero, VDP_MARKS(a0)
    lbu a1, %gp_rel(in_display)(gp)
    beqz a1, 4f
    sb zero, VDP_ADDR+3(a0)
    sw t8, VDP_MARKED(a0)
    lui a1, %hi(queue)              # does a word wait, are there four?
    addiu a1, a1, %lo(queue)
    lw t8, %gp_rel(queue_at)(gp)
    addiu a3, t8, 3
    andi a3, a3, 3
    sll a3, a3, 2
    addu a3, a3, a1
    lw a3, 0(a3)
    sltu a3, v0, a3
    beqz a3, 4f
    sll t8, t8, 2
    addu a1, a1, t8
    lw a1, 0(a1)
    sltu a1, v0, a1
    sll a1, a1, 8
    ori a1, a1, 0x200
    xor a2, a2, a1
4:  move v0, a2
    lw a1, FC(sp); lw a2, FV(sp); lw a3, FX(sp)
    jr ra
    lw t8, FN(sp)
# The place of the beam, if it is asked for that (C00008 to C0000F), as hv_at() in vdp_queue.h has it, unless the counters stand still.
9:  li v1, -5
    and v0, v0, v1
    lui v1, 0xc0
    ori v1, v1, 8
    bne v0, v1, 9f
    lui a0, %hi(vdp)
    lbu v0, %lo(vdp)(a0)
    addiu a0, a0, %lo(vdp)
    andi v0, v0, 2
    bnez v0, 9f
    lui v1, %hi(md)
    addiu v1, v1, %lo(md)
    sw a1, FC(sp); sw a2, FV(sp); sw a3, FX(sp)
    lw v0, MD_END(v1)
    lw a1, MD_HELD(v1)
    lw a2, MD_CLKS(v1)
    subu v0, v0, a1
    subu v0, v0, fp
    multu v0, a2
    li a3, 3420
    lbu a2, 12(a0)
    lbu a0, VDP_REG1(a0)
    lw v1, MD_LINES(v1)
    mflo v0
    srl v0, v0, 10                  # now, in master clocks
    andi a2, a2, 1                  # a wide picture?
    divu zero, v0, a3
    beqz a2, 1f
    ori a3, zero, 52429             # x * 171 / 3420 = x * 52429 >> 20 for every x in a line
    ori a3, zero, 64693             # x * 211 / 3420
1:  mfhi a1
    mflo v0
    sltiu AT, a1, 2690
    xori AT, AT, 1
    multu a1, a3
    addu v0, v0, AT                 # the line
    slt AT, v0, v1
    beqzl AT, 2f
    subu v0, v0, v1
2:  mflo a1
    bnez a2, 3f
    srl a1, a1, 20
    sltiu AT, a1, 0x94
    beqzl AT, 4f
    addiu a1, a1, 0xe9 - 0x94
    b 4f
    nop
3:  sltiu AT, a1, 0xb7
    beqzl AT, 4f
    addiu a1, a1, 0xe4 - 0xb7
4:  xori AT, v1, 262
    beqz AT, 5f
    sltiu AT, v0, 235
    andi a0, a0, 8
    addiu a0, a0, 259
    sltu AT, v0, a0
    beqzl AT, 6f
    addiu v0, v0, -57
    b 6f
    nop
5:  beqzl AT, 6f
    addiu v0, v0, -6
6:  sll v0, v0, 8
    andi v0, v0, 0xff00
    andi a1, a1, 0xff
    or v0, v0, a1
    lw a1, FC(sp); lw a2, FV(sp)
    jr ra
    lw a3, FX(sp)
9:  jr ra
    li v0, -1

    .section .text.jit_slow, "ax", @progbits
# writes to the video chip's data port, and the long ones to its command port, first try fast.c, which leaves the
# 68000's registers alone
    .macro VDP_IN no
    IN
    sw AT, X_AT(sp); sw v0, X_V0(sp); sw v1, X_V1(sp)
    lw AT, X_ADDR(sp)
    lui v1, 0x30
    sll v0, AT, 8
    srl v0, v0, 10
    bne v0, v1, \no
    sw fp, CYC(sp)
    .endm
    .macro FOR_VRAM no              # (colours and the like don't push anything out of the cache for vram_put)
    lui AT, %hi(vdp+VDP_ADDR)
    lw v1, %lo(vdp+VDP_ADDR)(AT)
    andi v1, v1, 0x0f00
    xori v1, v1, 0x0100
    bnez v1, \no
    .endm
    .globl jit_s_sh, jit_s_sw
jit_s_sh:
    VDP_IN 9f
    FOR_VRAM 1f
    lhu a0, X_VAL+2(sp)
    jal vram_put
    nop
    bnez v0, fast_ra
    lw ra, X_RET(sp)
last_half:
    lhu a0, X_VAL+2(sp)
    jal fast_w
    sw fp, CYC(sp)
7:  bnez v0, fast_out
    lui AT, %hi(jit_c_sh)
    b slow_in
    addiu AT, AT, %lo(jit_c_sh)
1:  xori v1, v1, 0x0400             # the vertical scrolling?
    bnez v1, last_half
    sll a0, a0, 16
    jal vsram_put
    move v1, zero
    bnez v0, fast_ra
    lw ra, X_RET(sp)
    b last_half
    nop
9:  addiu v0, v0, -1                # the command port
    bne v0, v1, 1f
    nop
    jal fast_ctl
    lhu a0, X_VAL+2(sp)
    b 7b
    nop
1:  jal ram_at
    li a0, 1
    bnez v0, 2f
    lw v1, X_VAL(sp)
    j jit_sh_cart                   # (a branch only gets 128 KB far)
    nop
2:  b fast_done
    sh v1, 0(v0)
jit_s_sw:
    VDP_IN 8f
    lw a0, X_VAL(sp)
    FOR_VRAM 6f
    nop
    jal vram_put
    srl a0, a0, 16
    beqz v0, 7f
    nop
    jal vram_put                    # (the other half is as a write of its own)
    lhu a0, X_VAL+2(sp)
    bnez v0, fast_ra
    lw ra, X_RET(sp)
    b last_half
    nop
6:  xori v1, v1, 0x0400
    bnez v1, 7f
    nop
    jal vsram_put
    li v1, 1
    bnez v0, fast_ra
    lw ra, X_RET(sp)
7:  lw a0, X_VAL(sp)
    jal fast_l
    sw fp, CYC(sp)
5:  bnez v0, fast_out
    nop
9:  lui AT, %hi(jit_c_sw)
    b slow_in
    addiu AT, AT, %lo(jit_c_sw)
8:  addiu v0, v0, -1
    bne v0, v1, 1f
    nop
    jal fast_cmd
    lw a0, X_VAL(sp)
    b 5b
    nop
1:  jal ram_at
    li a0, 3
    beqz v0, 9b
    lw v1, X_VAL(sp)
    usw v1, 0(v0)
    b fast_done
    nop

    .section .text.vsram_put, "ax", @progbits
# into the vertical scrolling, as scroll() in fast.c does it: games that bend the picture come here on every line. a0: the word in the
# upper half, and with v1 = 1 a second one below. Only where the 68000 needn't wait. v0 = 0: nothing is done. Changes AT v0 v1 a0 ra.
    .weak note_vs, cols_new
    .globl vsram_put
vsram_put:
    lui AT, %hi(vdp)
    addiu AT, AT, %lo(vdp)
    lw v0, VDP_ADDR(AT)
    sw v1, 20(sp)
    sw ra, 24(sp)
    lbu v1, VDP_FILL(AT)
    srl ra, v0, 8
    andi ra, ra, 15
    xori ra, ra, 5
    or ra, ra, v1
    bnez ra, 9f
    srl v0, v0, 16
    sw a1, FC(sp); sw a2, FV(sp); sw a3, FX(sp); sw t8, FN(sp); sw t9, FZ(sp)
    lbu v1, %gp_rel(in_display)(gp)
    beqz v1, 20f
    move t9, zero
    lui a1, %hi(md)
    addiu a1, a1, %lo(md)
    lw a2, MD_END(a1)
    lw a3, MD_HELD(a1)
    lw t8, MD_CLKS(a1)
    subu a2, a2, a3
    subu a2, a2, fp
    multu a2, t8
    lw t8, %gp_rel(queue_at)(gp)
    lbu ra, VDP_REG1(AT)
    lw v1, 20(sp)
    andi ra, ra, 0x40
    mflo a2
    srl a2, a2, 10                  # now, in master clocks
    beqz ra, 1f                     # (switched off: at once)
    move a1, a2
    lui t9, %hi(queue)
    addiu t9, t9, %lo(queue)
    addu ra, t8, v1                 # the place of the last word: free?
    andi ra, ra, 3
    sll ra, ra, 2
    addu ra, t9, ra
    lw ra, 0(ra)
    addiu a1, a2, 30                # when the chip has it at the latest
    sltu ra, a2, ra
    bnez ra, 8f
1:  lw ra, %gp_rel(queue_end)(gp)
    sltu ra, a1, ra
    beqz ra, 8f
    srl a3, a0, 16
2:  andi ra, v0, 0x7e               # does it change anything?
    sltiu ra, ra, 80
    beqz ra, 3f
    andi ra, v0, 0x7e
    addu ra, AT, ra
    lhu ra, 160(ra)
    xor ra, ra, a3
    andi ra, ra, 0x7ff
    bnez ra, 5f
3:  lbu ra, 15(AT)
    beqz v1, 6f
    addu v0, v0, ra
    move v1, zero
    b 2b
    andi a3, a0, 0xffff
5:  lw ra, 264(AT)                  # yes: for a line that is noted up to the one before?
    li v1, 3420
    multu ra, v1
    addiu v1, a1, 894
    mflo ra
    slt v1, v1, ra
    bnez v1, 6f
    nop
    sw a0, 28(sp)
    jal note_vs
    move a0, a2
    beqz v0, 8f
    lui AT, %hi(vdp)
    addiu AT, AT, %lo(vdp)
    lw a0, 28(sp)
6:  beqz t9, 20f
    lhu v0, VDP_ADDR(AT)
    addiu ra, t8, 3                 # queue_put() in vdp_queue.h
    andi ra, ra, 3
    sll ra, ra, 2
    addu ra, t9, ra
    lw a3, 0(ra)                    # behind the last one that waits, or now
    lbu ra, 12(AT)
    sltu v1, a3, a2
    bnezl v1, 1f
    move a3, a2
1:  lw v1, %gp_rel(queue_wide)(gp)
    andi ra, ra, 1
    bne ra, v1, 7f
    lw a1, %gp_rel(queue_slot)(gp)
10: addiu a1, a1, 1                 # each word
    lw v1, %gp_rel(queue_line)(gp)
    subu a2, a3, v1
    sltiu v1, a2, 3420
    beqz v1, 13f
    sll ra, ra, 6
11: lui v1, %hi(queue_slots)
    addiu v1, v1, %lo(queue_slots)
    addu ra, ra, v1
    sll v1, a1, 1
    addu ra, ra, v1
    lhu v1, 0(ra)
    sltu a3, a2, v1
    bnez a3, 12f
    sll a3, t8, 2
    sll v1, a2, 2                   # SLOT_NEAR: x * 75 >> 14, if that is further on
    addu v1, v1, a2
    sll a3, v1, 4
    subu v1, a3, v1
    srl v1, v1, 14
    subu v1, v1, a1
    addiu v1, v1, -1
    blez v1, 1f
    sll a3, v1, 1
    addu a1, a1, v1
    addu ra, ra, a3
1:  lhu v1, 2(ra)
    addiu a1, a1, 1
    sltu a3, a2, v1
    beqz a3, 1b
    addiu ra, ra, 2
    sll a3, t8, 2
12: lw a2, %gp_rel(queue_line)(gp)
    addu ra, t9, a3
    addu a3, v1, a2
    sw a3, 0(ra)
    addiu t8, t8, 1
    andi t8, t8, 3
15: andi v1, v0, 0x7e               # and into the chip
    sltiu ra, v1, 80
    beqz ra, 4f
    addu v1, AT, v1
    srl ra, a0, 16
    andi ra, ra, 0x7ff
    lhu a2, 160(v1)
    beq a2, ra, 4f
    li a2, 1
    sh ra, 160(v1)
    sb a2, %gp_rel(cols_new)(gp)
4:  lbu v1, 15(AT)
    lw a2, 20(sp)
    addu v0, v0, v1
    beqz a2, 16f
    sll a0, a0, 16
    sw zero, 20(sp)
    beqz t9, 15b
    lbu ra, 12(AT)
    b 10b
    andi ra, ra, 1
16: beqz t9, 17f
    sh v0, VDP_ADDR(AT)
    sw a1, %gp_rel(queue_slot)(gp)
    sw t8, %gp_rel(queue_at)(gp)
17: sb zero, VDP_ADDR+3(AT)
    b 14f
    li v0, 1
20: b 15b
    lhu v0, VDP_ADDR(AT)
8:  move v0, zero
14: lw ra, 24(sp)
    lw a1, FC(sp); lw a2, FV(sp); lw a3, FX(sp); lw t8, FN(sp)
    jr ra
    lw t9, FZ(sp)
9:  lw ra, 24(sp)
    jr ra
    move v0, zero
7:  sw ra, %gp_rel(queue_wide)(gp)
    b 10b
    li a1, -1
13: srl v1, ra, 5                   # some lines later
    addiu v1, v1, 16
    lw a3, %gp_rel(queue_line)(gp)
    addiu a2, a2, -2 * 3420
1:  addiu a3, a3, 3420
    subu a1, a1, v1
    bgez a2, 1b
    addiu a2, a2, -3420
    sw a3, %gp_rel(queue_line)(gp)
    addiu a2, a2, 2 * 3420
    bltzl a1, 11b
    move a1, zero
    b 11b
    nop

    .section .text.vram_put, "ax", @progbits        # (a place of its own: at the one of word(), which it does the work of)
# the word a0 into the video memory, as word() and queue_put() do it (fast.c, vdp_queue.h), if nothing special is with it: the
# address even and set for that, no fill or copy going on, and no table there that something is kept of. v0 = 0: nothing is done.
# Changes AT v0 v1 a0 ra, and fp if the 68000 has to wait.
    .weak copying, sat_base, in_display, hs_base, queue, queue_at, queue_end, queue_wide, queue_slot, queue_slots, queue_line, vram, vram_dirty
    .globl vram_put
vram_put:
    lui AT, %hi(vdp)
    addiu AT, AT, %lo(vdp)
    lw v0, VDP_ADDR(AT)             # address << 16 | code << 8 | pending
    sw ra, 24(sp)
    lui ra, 1
    ori ra, ra, 0x0f00
    and ra, ra, v0
    xori ra, ra, 0x0100
    lbu v1, VDP_FILL(AT)
    or ra, ra, v1
    lbu v1, %gp_rel(copying)(gp)
    or ra, ra, v1
    bnez ra, 9f
    srl v0, v0, 16
    ld ra, %gp_rel(vram_dirty)(gp)
    srl v1, v0, 10
    dsllv ra, ra, v1
    bgez ra, 9f                     # (the first change of this KB in the picture: mid.c)
    lw v1, %gp_rel(sat_base)(gp)
    subu v1, v0, v1
    sltiu v1, v1, 640
    bnez v1, 9f
    lbu v1, %gp_rel(in_display)(gp)
    beqz v1, 5f
    lw v1, %gp_rel(hs_base)(gp)
    subu v1, v0, v1
    sltiu v1, v1, 1024
    bnez v1, 9f
    lbu v1, VDP_REG1(AT)
    andi v1, v1, 0x40
    beqz v1, 5f
    lw v1, %gp_rel(queue_end)(gp)
    sw a1, FC(sp); sw a2, FV(sp); sw a3, FX(sp); sw t8, FN(sp); sw t9, FZ(sp)
    lui a1, %hi(md)
    addiu a1, a1, %lo(md)
    lw a2, MD_END(a1)
    lw a3, MD_HELD(a1)
    lw t8, MD_CLKS(a1)
    subu a2, a2, a3
    subu a2, a2, fp
    multu a2, t8
    lui a3, %hi(queue)
    addiu a3, a3, %lo(queue)
    lw t8, %gp_rel(queue_at)(gp)
    mflo a2
    srl a2, a2, 10                  # now, in master clocks
    sltu v1, a2, v1
    beqz v1, 4f                     # (a stretch of translated code went on beyond the last line)
    sll v1, t8, 2
    addu t9, a3, v1
    lw v1, 0(t9)
    sltu ra, a2, v1
    bnez ra, 7f
    addiu ra, t8, 3
vram_go_on:
3:  andi ra, ra, 3
    sll ra, ra, 2
    addu ra, a3, ra
    lw a3, 0(ra)                    # behind the last one that waits, or now
    sltu v1, a3, a2
    bnezl v1, 1f
    move a3, a2
1:  lbu ra, 12(AT)
    lw v1, %gp_rel(queue_wide)(gp)
    andi ra, ra, 1
    bne ra, v1, 6f
    lw a1, %gp_rel(queue_slot)(gp)
    addiu a1, a1, 1
2:  lw v1, %gp_rel(queue_line)(gp)
    subu a3, a3, v1
    sltiu a2, a3, 3420
    beqz a2, 8f
    sll ra, ra, 6
10: lui a2, %hi(queue_slots)
    addiu a2, a2, %lo(queue_slots)
    addu a2, a2, ra
    sll v1, a1, 1
    addu a2, a2, v1
    lhu v1, 0(a2)
    sltu v1, a3, v1
    bnez v1, 12f
    addiu a1, a1, 1
11: addiu a2, a2, 2
    lhu v1, 0(a2)
    sltu v1, a3, v1
    beqz v1, 11b
    addiu a1, a1, 1
12: lhu v1, 2(a2)                   # (a word takes two places)
    lw a3, %gp_rel(queue_line)(gp)
    addiu t8, t8, 1
    andi t8, t8, 3
    addu v1, v1, a3
    sw v1, 0(t9)
    sw a1, %gp_rel(queue_slot)(gp)
    sw t8, %gp_rel(queue_at)(gp)
4:  lw a1, FC(sp); lw a2, FV(sp); lw a3, FX(sp); lw t8, FN(sp); lw t9, FZ(sp)
5:  lw v1, %gp_rel(vram)(gp)
    addu v1, v1, v0
    sh a0, 0(v1)
    lbu v1, 15(AT)
    addu v0, v0, v1
    sh v0, VDP_ADDR(AT)
    lw ra, 24(sp)
    sb zero, VDP_ADDR+3(AT)
    jr ra
    li v0, 1
9:  lw ra, 24(sp)
    jr ra
    move v0, zero
6:  sw ra, %gp_rel(queue_wide)(gp)
    b 2b
    move a1, zero
8:  srl a2, ra, 5                   # some lines later
    addiu a2, a2, 16
1:  addiu v1, v1, 3420
    addiu a3, a3, -3420
    subu a1, a1, a2
    sltiu t9, a3, 3420
    beqz t9, 1b
    nop
    sw v1, %gp_rel(queue_line)(gp)
    lui t9, %hi(queue)
    addiu t9, t9, %lo(queue)
    sll v1, t8, 2
    addu t9, t9, v1
    bgez a1, 10b
    nop
    b 10b
    move a1, zero
7:  subu v1, v1, a2                 # four wait already: until the first has gone (queue_wait below)
    lw ra, MD_CLK(a1)
    sll v1, v1, 10
    multu v1, ra
    lw ra, MD_CLKS(a1)
    mfhi v1
    srl v1, v1, 12
    addiu v1, v1, 1
    subu fp, fp, v1
    multu v1, ra
    slti ra, fp, 256
    mflo v1
    srl v1, v1, 10
    addu a2, a2, v1
    beqz ra, 3b
    addiu ra, t8, 3
    j vram_late
    nop

    .section .text.jit_bytes, "ax", @progbits
# bytes of the Z80's memory, which games fill and unpack in by the thousand, the controllers, and the video chip's place of the beam
    .macro FAST_LB name, z, pad, slow, ld, ext
    .globl \name
\name:
    RAM ram_b
    b fast_val
    \ld
1:  addiu a0, sp, X_ADDR
    xori v0, v1, 0xa0
    beqz v0, 2f
    sw fp, CYC(sp)
    xori v0, v1, 0xa1               # at A10002 to A10005
    beqz v0, 3f
    xori v0, v1, 0xc0
    bnez v0, 9f
    nop
    jal vdp_stat
    nop
    bltz v0, 9f                     # (the status or the beam, a byte of it?)
    lw AT, X_ADDR(sp)
    andi AT, AT, 1
    beqzl AT, 1f
    srl v0, v0, 8
1:  \ext
    b fast_done
    sw v0, X_VAL(sp)
2:  jal \z
    nop
    b 4f
    nop
3:  jal \pad
    nop
4:  bnez v0, fast_out
    nop
9:  lui AT, %hi(\slow)
    b slow_in
    addiu AT, AT, %lo(\slow)
    .endm
    FAST_LB jit_s_lb,  fast_zlb,  fast_plb,  jit_c_lb, "lb $3, 0($2)", "sll $2, $2, 24; sra $2, $2, 24"
    FAST_LB jit_s_lbu, fast_zlbu, fast_plbu, bus_r8,   "lbu $3, 0($2)", "andi $2, $2, 255"
    .globl jit_s_sb
jit_s_sb:
    RAM ram_b
    lw v1, X_VAL(sp)
    b fast_done
    sb v1, 0(v0)
1:  addiu a0, sp, X_ADDR
    xori v0, v1, 0xa0
    beqz v0, 2f
    sw fp, CYC(sp)
    xori v0, v1, 0xa1
    bnez v0, 9f
    nop
    jal fast_psb
    nop
    b 4f
    nop
2:  jal fast_zsb
    nop
4:  bnez v0, fast_out
    nop
9:  j jit_sb_cart
    nop

    .macro QUIET                    # a write to the cartridge's ROM: nothing happens (cart_quiet in cart.c)
    lw v0, X_ADDR(sp)
    lui AT, %hi(cart_quiet)
    lw AT, %lo(cart_quiet)(AT)
    sll v1, v0, 8
    srl v1, v1, 8
    sltu AT, v1, AT
    bnez AT, 2f
    lui AT, %hi(cart_loud)
    lw AT, %lo(cart_loud)(AT)
    sltu AT, v1, AT
    bnez AT, 1f
    lui AT, 0xa0
    sltu AT, v1, AT
    beqz AT, 1f
    nop
2:  j fast_out
    nop
1:  srl v1, v1, 20
    .endm
    .section .text.jit_cold, "ax", @progbits
vram_late:                          # few clocks are left: waited() in fast.c, which keeps the rest
    sw a0, 28(sp)
    jal waited
    sw fp, CYC(sp)
    lui AT, %hi(vdp)
    addiu AT, AT, %lo(vdp)
    lhu v0, VDP_ADDR(AT)
    lw a0, 28(sp)
    j vram_go_on
    addiu ra, t8, 3
# a write to the video chip had to wait and few clocks are left: queue_put() has the call come back here instead
    .globl fast_late
fast_late:
    sw AT, X_AT(sp); sw v0, X_V0(sp); sw v1, X_V1(sp); sw a0, X_A0(sp)
    jal save_t
    lw a0, X_LATE(sp)
    jal jit_late
    sw a0, X_RET(sp)
    j back_t
    nop
# the stop that jit_late() or plan() put there; it was for another turn if there are clocks left
    .globl jit_stop_late
jit_stop_late:
    jal save_t
    nop
    jal jit_unlate
    nop
    jal load_t
    nop
    lui AT, %hi(jit_stop_pc)
    lw AT, %lo(jit_stop_pc)(AT)
    lui v1, %hi(jit_late_cyc)
    lw v1, %lo(jit_late_cyc)(v1)
    subu v1, fp, v1
    bgtz v1, 1f
    nop
    j jit_leave
    move fp, v1
1:  jr v0
    nop
    .section .text.jit_cart, "ax", @progbits
jit_sb_cart:
    QUIET
    addiu v1, v1, -2                # an EEPROM?
    sltiu v1, v1, 2
    beqz v1, 1f
    nop
    jal fast_csb
    addiu a0, sp, X_ADDR
    beqz v0, 1f
    nop
    j fast_out
    nop
1:  lui AT, %hi(jit_c_sb)
    j slow_in
    addiu AT, AT, %lo(jit_c_sb)
jit_sh_cart:
    QUIET
    addiu v1, v1, -10               # A10000 to AFFFFF: the Z80's bus?
    bnez v1, 1f
    addiu a0, sp, X_ADDR
    sw a1, FC(sp)
    jal fast_bus
    li a1, 8
    lw a1, FC(sp)
    beqz v0, 1f
    nop
    j fast_out
    nop
1:
    lui AT, %hi(jit_c_sh)
    j slow_in
    addiu AT, AT, %lo(jit_c_sh)
    .section .text.jit_cold, "ax", @progbits
# TLB trap: copied to 0x80000000. Memory without a mapping is the Genesis' I/O.
    .globl jit_vec_tlb, jit_vec_tlb_end
jit_vec_tlb:
    mfc0 k0, C0_EPC
    lui k1, %hi(jit_code_lo)
    lw k1, %lo(jit_code_lo)(k1)
    sltu k1, k0, k1
    bnez k1, 1f
    lui k1, %hi(jit_code_hi)
    lw k1, %lo(jit_code_hi)(k1)
    sltu k1, k0, k1
    beqz k1, 1f
    lui k1, %hi(jit_x)
    sw k0, %lo(jit_x+28)(k1)
    mfc0 k0, C0_BADVADDR
    sw k0, %lo(jit_x)(k1)
    lui k0, %hi(jit_fault)
    addiu k0, k0, %lo(jit_fault)
    mtc0 k0, C0_EPC
    nop
    nop
    eret
1:  la k0, crash_entry      # (crash_entry.S)
    jr k0
    nop
jit_vec_tlb_end:

# copied to 0x80000180: a write to a page that is read-only (ROM), a page marked as empty (nothing at that place of the
# cartridge), a word at an odd address, an interrupt for the RDK's handler, or a crash
    .globl jit_vec_gen, jit_vec_gen_end
jit_vec_gen:                # (12: the adds of look_at() in jit.c)
    mfc0 k0, C0_CAUSE
    andi k1, k0, 0x807c
    xori k1, k1, 0x8000
    beqz k1, 3f
    andi k0, k0, 0x7c
    xori k1, k0, 13 << 2        # a stretch hasn't enough clocks left (its first instruction, see HEAD in jit.c): on at the code
    bnez k1, 5f                 # that the word in front of it names. That happens hundreds of times a picture in some games
    mfc0 k1, C0_EPC
    lw k0, 0(k1)                # TLTI? (z80jit.c has others)
    srl k0, k0, 16
    andi k0, k0, 31
    xori k0, k0, 10
    bnez k0, 4f
    lw AT, -4(k1)
    lui k0, %hi(__bss_end)
    sltu k0, k1, k0             # a division by zero in C?
    bnez k0, 4f
    andi k0, AT, 1
    bnez k0, 4f
    mtc0 AT, C0_EPC
    bgez AT, 4f
    nop
    nop
    eret
5:  beqz k0, 2f             # an interrupt
    xori k1, k0, 12 << 2
    sltiu k1, k1, 1
    addiu k0, k0, -4
    sltiu k0, k0, 20
    or k0, k0, k1
    beqz k0, 1f
    lui k0, 0x8000
    jr k0
    nop
1:  j crash_entry           # (crash_entry.S)
    nop
2:  j int_fast
    move k1, zero           # wakes SLEEP()
3:  j jit_sampler
    nop
4:  j jit_trap
    move k0, k1
jit_vec_gen_end:
# k0: where a stretch hasn't enough clocks left, and nothing is linked yet, or a division by zero in C
    .globl jit_trap
jit_trap:
    lui k1, %hi(__bss_end)
    sltu k1, k0, k1
    bnez k1, 3f
    move ra, k0
    lui k1, %hi(z_base)         # the Z80's code
    lw k1, %lo(z_base)(k1)
    sltu k1, k0, k1
    bnez k1, 1f
    lui k1, %hi(z_end)
    lw k1, %lo(z_end)(k1)
    sltu k1, k0, k1
    beqz k1, 1f
    lui k1, %hi(z_trap)
    b 2f
    addiu k1, k1, %lo(z_trap)
1:  mfc0 k1, C0_CAUSE           # in a delay slot? None of these is: ares says so now and then of the first instruction behind a jump,
    bltz k1, 2f                 # and names the word in front of it. Then once more from the right place
    addiu k1, k0, 4
    lui k1, %hi(jit_short)
    addiu k1, k1, %lo(jit_short)
2:  mtc0 k1, C0_EPC
    nop
    nop
    nop
    eret
3:  j crash_entry
    nop
# The timer has run out: where the processor is goes into the list (jit_pack() in jit.c). Without the RDK's handler, which
# would take 30 times as long.
    .globl jit_sampler
jit_sampler:
    lui k1, %hi(jit_sample_at)
    lw k0, %lo(jit_sample_at)(k1)
    mfc0 k1, C0_EPC
    nop
    sw k1, 0(k0)
    addiu k0, k0, 4
    andi k1, k0, 0x1fff
    beqz k1, 1f             # full
    lui k1, %hi(jit_sample_at)
    sw k0, %lo(jit_sample_at)(k1)
1:  lui k1, %hi(jit_sample_step)
    lw k1, %lo(jit_sample_step)(k1)
    mfc0 k0, $9              # COUNT
    nop
    addu k0, k0, k1
    mtc0 k0, $11             # COMPARE
    nop
    move k1, zero           # wakes SLEEP()
    eret

# The same two for a cartridge that is only partly in memory (pages.c). The first: a piece that is there goes into the
# TLB; with its neighbour, whether that is there or not.
    .globl jit_vec_page, jit_vec_page_end, jit_vec_gen_page, jit_vec_gen_page_end
jit_vec_page:
    mfc0 k0, C0_BADVADDR
    nop
    sll k0, k0, 8
    srl k1, k0, 30
    bnez k1, 1f             # above the cartridge
    srl k0, k0, 21
    sll k0, k0, 3
    lui k1, %hi(rom_pte)
    addu k1, k1, k0
    lw k0, %lo(rom_pte)(k1)
    lw k1, %lo(rom_pte+4)(k1)
    mtc0 k0, C0_ENTRYLO0
    mtc0 k1, C0_ENTRYLO1
    nop
    nop
    tlbwr
    nop
    nop
    nop
    eret
1:  la k0, page_c
    jr k0
    nop
jit_vec_page_end:
page_c:                     # C code, at ROM_VA?
    mfc0 k0, C0_BADVADDR
    nop
    srl k1, k0, 23
    xori k1, k1, 0x55800000 >> 23
    bnez k1, 1f
    sll k0, k0, 9
    srl k0, k0, 22
    sll k0, k0, 3
    lui k1, %hi(rom_pte+4096)
    addu k1, k1, k0
    lw k0, %lo(rom_pte+4096)(k1)
    lw k1, %lo(rom_pte+4100)(k1)
    mtc0 k0, C0_ENTRYLO0
    mtc0 k1, C0_ENTRYLO1
    nop
    nop
    tlbwr
    nop
    nop
    nop
    eret
1:  la k0, jit_vec_tlb
    jr k0
    nop
# A piece without an entry: fetch it, wherever we are. (Exceptions stay off, and sp is a stack in translated code too.)
jit_vec_gen_page:
    mfc0 k0, C0_CAUSE
    andi k1, k0, 0x807c
    xori k1, k1, 0x8000
    beqz k1, 4f
    andi k0, k0, 0x7c
    xori k1, k0, 13 << 2        # (as in jit_vec_gen)
    bnez k1, 7f                
    mfc0 k1, C0_EPC
    lw k0, 0(k1)                # TLTI? (z80jit.c has others)
    srl k0, k0, 16
    andi k0, k0, 31
    xori k0, k0, 10
    bnez k0, 5f
    lw AT, -4(k1)
    lui k0, %hi(__bss_end)
    sltu k0, k1, k0
    bnez k0, 5f
    andi k0, AT, 1
    bnez k0, 5f
    mtc0 AT, C0_EPC
    bgez AT, 5f
    nop
    nop
    eret
7:  beqz k0, 2f             # an interrupt
    addiu k0, k0, -48
    beqz k0, 3f
    addiu k0, k0, 44
    sltiu k0, k0, 20
    beqz k0, 1f
    nop
    j jit_page_fault
    nop
1:  j crash_entry
    nop
2:  j int_fast
    move k1, zero           # wakes SLEEP()
3:  j jit_vec_tlb
    nop
4:  j jit_sampler
    nop
5:  j jit_trap
    move k0, k1
jit_vec_gen_page_end:
jit_page_fault:
    mfc0 k0, C0_BADVADDR
    nop
    srl k1, k0, 23
    xori k1, k1, 0x55800000 >> 23
    beqz k1, 2f
    sll k0, k0, 8
    srl k0, k0, 30
    bnez k0, 1f
2:  mfc0 k0, C0_CAUSE       # only for reading
    andi k0, k0, 0x7c
    addiu k0, k0, -8
    bnez k0, 1f
    addiu k1, sp, -184
    srl k1, k1, 3
    sll k1, k1, 3
    sd $1, 16(k1)
    sd $2, 24(k1)
    sd $3, 32(k1)
    sd $4, 40(k1)
    sd $5, 48(k1)
    sd $6, 56(k1)
    sd $7, 64(k1)
    sd $8, 72(k1)
    sd $9, 80(k1)
    sd $10, 88(k1)
    sd $11, 96(k1)
    sd $12, 104(k1)
    sd $13, 112(k1)
    sd $14, 120(k1)
    sd $15, 128(k1)
    sd $24, 136(k1)
    sd $25, 144(k1)
    sd $31, 152(k1)
    mflo $2
    mfhi $3
    sd $2, 160(k1)
    sd $3, 168(k1)
    sw sp, 12(k1)
    move sp, k1
    .set at
    mfc0 $4, C0_BADVADDR
    jal jit_page_in
    nop
    .set noat
    move k0, $2
    ld $2, 160(sp)
    ld $3, 168(sp)
    mtlo $2
    mthi $3
    ld $1, 16(sp)
    ld $2, 24(sp)
    ld $3, 32(sp)
    ld $4, 40(sp)
    ld $5, 48(sp)
    ld $6, 56(sp)
    ld $7, 64(sp)
    ld $8, 72(sp)
    ld $9, 80(sp)
    ld $10, 88(sp)
    ld $11, 96(sp)
    ld $12, 104(sp)
    ld $13, 112(sp)
    ld $14, 120(sp)
    ld $15, 128(sp)
    ld $24, 136(sp)
    ld $25, 144(sp)
    ld $31, 152(sp)
    lw sp, 12(sp)
    beqz k0, 1f
    nop
    eret
    nop
1:  la k0, jit_vec_tlb
    jr k0
    nop
    lui gp, 0                       # never runs: the RDK's backtrace goes up from here to the first of these, and stops
jit_fault:
    sw AT, X_AT(sp); sw v0, X_V0(sp); sw v1, X_V1(sp); sw a0, X_A0(sp); sw ra, X_RA(sp)
    jal save_t
    lw a0, X_EPC(sp)
    jal jit_do_fault
    lw a1, X_ADDR(sp)
    lw AT, X_AT(sp); lw v0, X_V0(sp); lw v1, X_V1(sp)
    jal load_t
    lw a0, X_A0(sp)
    # back to the (now patched) place without a free register: through EPC. (Not with k0: an interrupt between these
    # three lines leaves something else in it, and with that as the status none ever comes again.)
    mfc0 ra, C0_STATUS
    ori ra, ra, 2
    mtc0 ra, C0_STATUS      # EXL: no interrupts from here
    nop
    nop
    nop
    lw ra, X_EPC(sp)
    mtc0 ra, C0_EPC
    lw ra, X_RA(sp)
    nop
    nop
    eret
    nop

# a block from work RAM whose source changed: at = its 68000 address
    .globl jit_stale
jit_stale:                          # (odd: the one-instruction kind)
    srl a0, AT, 1
    sll a0, a0, 1
    jal save_all
    sw a0, PC(sp)
    jal jit_drop
    move a0, AT
    j left
    nop

# u32 queue_wait(u32 q, u32 t): the 68000 waits until the master clock q, and t goes on with it. Keeps what fast.c has to keep.
    .section .text.queue_wait, "ax", @progbits
    .globl queue_wait
queue_wait:
    lui v1, %hi(md)
    lw AT, %lo(md+80)(v1)       # md.per_clk
    subu a0, a0, a1
    sll a0, a0, 10
    multu a0, AT                # TO_68K(q - t) + 1
    lui AT, %hi(cpu68k+88)
    lw v0, %lo(cpu68k+88)(AT)
    lw v1, %lo(md+84)(v1)       # md.clk
    mfhi a0
    srl a0, a0, 12
    addiu a0, a0, 1
    subu v0, v0, a0
    sw v0, %lo(cpu68k+88)(AT)
    multu a0, v1
    slti AT, v0, 256
    beqz AT, 1f             # (a jump: the cold section may be too far away for a branch)
    mflo v0
    j queue_wait_late
    nop
1:  srl v0, v0, 10
    jr ra
    addu v0, v0, a1
    .section .text.jit_cold, "ax", @progbits
queue_wait_late:
    addiu sp, sp, -32
    srl v0, v0, 10
    addu v0, v0, a1
    sw ra, 20(sp)
    jal waited
    sw v0, 16(sp)
    lw ra, 20(sp)
    lw v0, 16(sp)
    jr ra
    addiu sp, sp, 32
    .section .text.jit_cold, "ax", @progbits
# the same where a branch may have left something out: with clocks left too it goes on from there
    .globl jit_stop_early
jit_stop_early:
    jal save_t
    nop
    jal jit_unlate
    nop
    jal load_t
    nop
    lui AT, %hi(jit_stop_pc)
    lw AT, %lo(jit_stop_pc)(AT)
    lui v1, %hi(jit_late_cyc)
    lw v1, %lo(jit_late_cyc)(v1)
    j jit_leave
    subu fp, fp, v1

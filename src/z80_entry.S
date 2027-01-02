# Entry, exit and slow paths of translated Z80 code (z80jit.c).
#   s0 = A  s1 = F  s2 = BC  s3 = DE  s4 = HL  s5 = IX  s6 = IY  s7 = SP
#   fp = cycles left  t8 = R  t9 = z80_ram   the rest is scratch
    .section .text.z80_entry, "ax", @progbits
    .set noreorder
    .set noat
#define Z_AF 0
#define Z_BC 2
#define Z_DE 4
#define Z_HL 6
#define Z_IX 8
#define Z_IY 10
#define Z_SP 12
#define Z_PC 14
#define Z_R  25
#define Z_CYC 36
    .weak z_sync_c               # (some tests are without md.c)
# What a round of a waiting loop must not do: read or write anything outside the RAM (but the FM chip's status), or end with a turn.
# The registers that z_back keeps are scratch for C, so this is also for every call of a C function.
    .macro AWAY
    sw $0, %gp_rel(z_look)($28)
    .endm
    .macro OUT                  # v1 = &z80 after
    la $3, z80
    sb $16, Z_AF($3); sb $17, Z_AF+1($3); sh $18, Z_BC($3); sh $19, Z_DE($3); sh $20, Z_HL($3)
    sh $21, Z_IX($3); sh $22, Z_IY($3); sh $23, Z_SP($3); sb $24, Z_R($3); sw $30, Z_CYC($3)
    .endm
    .macro IN
    la $3, z80
    lbu $16, Z_AF($3); lbu $17, Z_AF+1($3); lhu $18, Z_BC($3); lhu $19, Z_DE($3); lhu $20, Z_HL($3)
    lhu $21, Z_IX($3); lhu $22, Z_IY($3); lhu $23, Z_SP($3); lbu $24, Z_R($3); lw $30, Z_CYC($3)
    la $25, z80_ram
    AWAY
    .endm
#define MD_ZT 88             // md.z80_t, checked in md.c
#define MD_UNTIL 92          // md.dma_until
#define MD_STOP 96           // the word with md.z80_bus and md.z80_reset in the middle
#define Z_IFF1 27
#define Z_HALTIRQ 30
#define Z_EIWAIT 32
#define BUSY (32 * 6 * 7)       /* MCLK_BUSY */
#define LINGERS 14
# void z80_sync(u32 t): the Z80 up to t in master clocks, C version in md.c
    .globl z80_sync, z80_run
z80_sync:
    lui $5, %hi(md + MD_ZT)
    lw $3, %lo(md + MD_ZT)($5)
    lw $2, %lo(md + MD_STOP)($5)
    sltu $1, $3, $4
    beqz $1, 9f
    sll $2, $2, 8
    srl $2, $2, 16
    bnez $2, 8f                 # it is stopped
    subu $6, $4, $3
    lui $1, 0x8888              # / 15
    ori $1, $1, 0x8889
    multu $6, $1
    lw $2, %lo(md + MD_UNTIL)($5)
    sltu $2, $3, $2
    mfhi $1
    bnez $2, 6f
    srl $1, $1, 3
    beqz $1, 9f
    sll $2, $1, 4
    subu $2, $2, $1
    addu $3, $3, $2
    sw $3, %lo(md + MD_ZT)($5)  # the clock starts at the target, so that hooks can tell the time from what is left
    addiu $29, $29, -40
    sd $31, 32($29)
    jal z80_run
    move $4, $1
    lui $3, %hi(z80 + Z_CYC)
    lw $3, %lo(z80 + Z_CYC)($3) # 0 or below
    lui $5, %hi(md + MD_ZT)
    lw $2, %lo(md + MD_ZT)($5)
    ld $31, 32($29)
    addiu $29, $29, 40
    sll $1, $3, 4
    subu $1, $1, $3
    subu $4, $2, $1
8:  sw $4, %lo(md + MD_ZT)($5)
9:  jr $31
    nop
# void z80_run(s32 n): into translated code if there is some, or on where a twin stopped; all else in z_run_on
z80_run:
    la $3, z80
    lhu $5, Z_HALTIRQ($3)
    lhu $2, Z_PC($3)
    sw $4, Z_CYC($3)
    bnez $5, 4f
    sltiu $1, $2, 0x4000
    beqz $1, 4f
    lw $6, %gp_rel(z_resume)($28)
    sll $1, $2, 2
    beqz $6, 1f
    lw $7, %gp_rel(z_resume_pc)($28)
    beq $7, $2, 2f
1:  slti $7, $4, 12
    bnez $7, 4f
    lui $6, %hi(z_table)
    addu $6, $6, $1
    lw $6, %lo(z_table)($6)
    lui $1, %hi(z_new)
    addiu $1, $1, %lo(z_new)
    bnel $6, $1, 3f
    addiu $29, $29, -40
4:  j z_run_on
    nop
3:  sd $31, 32($29)
    sb $0, Z_EIWAIT($3)
    jal z_enter
    move $4, $6
    ld $31, 32($29)
    bnez $2, 5f                 # too few clocks for the next stretch
    addiu $29, $29, 40
    lui $3, %hi(z80 + Z_CYC)
    lw $3, %lo(z80 + Z_CYC)($3)
    bgtz $3, 4b
    move $4, $0
    jr $31
    nop
2:  sw $0, %gp_rel(z_resume)($28)
    b 3b
    addiu $29, $29, -40
5:  j z_run_few
    nop
6:  j z_sync_c
    nop
# int z_enter(void *code): 0 = go on at z80.pc, 1 = too few cycles left for the next block
    .globl z_enter
z_enter:
    addiu $29, $29, -112
    sd $16, 32($29); sd $17, 40($29); sd $18, 48($29); sd $19, 56($29); sd $20, 64($29); sd $21, 72($29)
    sd $22, 80($29); sd $23, 88($29); sd $30, 96($29); sd $31, 104($29)
    IN
    jr $4
    nop
    .globl z_short, z_leave
z_short:                        # pc in v0
    b 1f
    li $4, 1
z_leave:
    li $4, 0
1:  OUT
    sh $2, Z_PC($3)
z_out:
    move $2, $4
    ld $16, 32($29); ld $17, 40($29); ld $18, 48($29); ld $19, 56($29); ld $20, 64($29); ld $21, 72($29)
    ld $22, 80($29); ld $23, 88($29); ld $30, 96($29); ld $31, 104($29)
    jr $31
    addiu $29, $29, 112
    .globl z_stop
z_stop:                         # the clocks ran out in a twin: at v0; ra is where it goes on
    lui $1, %hi(z_resume)
    sw $31, %lo(z_resume)($1)
    lui $1, %hi(z_resume_pc)
    b z_leave
    sw $2, %lo(z_resume_pc)($1)
    .comm z_resume, 4, 4
    .comm z_resume_pc, 4, 4
    .section .text.jit_cold, "ax", @progbits
# out to z_run_on, which goes on at z80.pc
    .globl z_to_c
z_to_c:
    lui $2, %hi(z80 + Z_PC)
    j z_leave
    lhu $2, %lo(z80 + Z_PC)($2)
# an exit that isn't linked yet (z_do_link)
    .globl z_link
z_link:
    OUT
    addiu $4, $31, -8
    jal z_do_link
    nop
    move $4, $2
    IN
    jr $4
    nop
    .section .text.z80_entry, "ax", @progbits
# jump to v0
    .globl z_jump
z_jump:
    blez $30, z_leave
    sltiu $1, $2, 0x4000
    beqz $1, z_leave
    sll $3, $2, 2
    lui $1, %hi(z_table)
    addu $1, $1, $3
    lw $3, %lo(z_table)($1)
    jr $3
    nop
# A jump back, to v0 - 1 (all counts are up to date, ra goes on there). Is everything as it was when it came by here the last time, and did
# the round in between change nothing, then the next ones won't either: as many as fit into the turn are over at once.
#   t6: 0 as long as nothing was stored in the RAM since the last look
#   t7: the FM chip's last status; bit 16: it wasn't asked since then
# Most rounds do change something, and cost little here: the first one that doesn't is only noted, the second one writes all down (bit 15 of
# the pc then), the third one compares. (What is pushed isn't in t6, so the stack is compared as well.)
#   z_look: 0 pc + 1, 2 rounds left, 4 clocks, 8 registers, 24 the second set, 32 iff1, 36 R, 40 the stack, 72 rounds until the next look
#define ROUNDS 16
#define AGAIN 8
    .globl z_back
z_back:
    lhu $1, %gp_rel(z_look)($28)
    bnez $14, 1f
    lh $4, %gp_rel(z_look+2)($28)
    beq $1, $2, 2f
    xori $1, $1, 0x8000
    beq $1, $2, 3f
    addiu $4, $4, -1
    blez $4, 7f
    nop
    jr $31
    sh $4, %gp_rel(z_look+2)($28)
1:  sw $0, %gp_rel(z_look+72)($28)
7:  sll $1, $2, 16
    ori $1, $1, ROUNDS
    move $14, $0
    jr $31
    sw $1, %gp_rel(z_look)($28)
    .macro PACK                 # all registers: a2, a3; the stack's place: a1
    dsll $6, $16, 8
    dsll $7, $23, 16
    or $6, $6, $17
    or $7, $7, $20
    dsll $6, $6, 16
    dsll $7, $7, 16
    or $6, $6, $18
    or $7, $7, $21
    dsll $6, $6, 16
    dsll $7, $7, 16
    or $6, $6, $19
    or $7, $7, $22
    andi $5, $23, 0x1ff8
    addu $5, $5, $25
    .endm
2:  PACK
    addiu $3, $28, %gp_rel(z_look)
    ori $2, $2, 0x8000
    sh $2, 0($3)
    lui $1, %hi(z80)
    sw $30, 4($3)
    sd $6, 8($3)
    sd $7, 16($3)
    ld $6, %lo(z80 + 16)($1)
    lw $2, %lo(z80 + 24)($1)    # iff1, and three that stay (iff2 goes along with it)
    sw $24, 36($3)
    sd $6, 24($3)
    sw $2, 32($3)
    ld $1, 0($5); ld $2, 8($5); ld $6, 16($5); ld $7, 24($5)
    lui $4, 1
    or $15, $15, $4
    sd $1, 40($3); sd $2, 48($3); sd $6, 56($3)
    jr $31
    sd $7, 64($3)
3:  addiu $3, $28, %gp_rel(z_look)
    lw $7, 4($3)
    addiu $4, $30, -1
    subu $7, $7, $30            # the clocks of a round (or of more than one)
    slt $1, $4, $7
    bnez $1, 9f                 # no time left for another
    srl $1, $15, 16
    bnez $1, 4f
    lui $5, %hi(md + MD_ZT)
    lw $5, %lo(md + MD_ZT)($5)
    sll $1, $30, 4
    subu $1, $1, $30
    lw $6, %gp_rel(snd_t_next)($28)
    subu $5, $5, $1
    sltu $1, $5, $6
    beqz $1, 1b                 # a timer has run out: the next round sees that
    nop
4:  PACK
    ld $1, 8($3)
    ld $4, 16($3)
    bne $1, $6, 8f
    lui $1, %hi(z80)
    bne $4, $7, 8f
    ld $4, %lo(z80 + 16)($1)
    ld $6, 24($3)
    lw $1, %lo(z80 + 24)($1)
    bne $4, $6, 8f
    lw $7, 32($3)
    ld $4, 0($5)
    bne $1, $7, 8f
    ld $6, 40($3)
    ld $1, 8($5)
    bne $4, $6, 8f
    ld $7, 48($3)
    ld $4, 16($5)
    bne $1, $7, 8f
    ld $6, 56($3)
    ld $1, 24($5)
    bne $4, $6, 8f
    ld $7, 64($3)
    lw $5, 4($3)
    bne $1, $7, 8f
    addiu $4, $30, -1
    srl $1, $15, 16
    bnez $1, 6f
    subu $5, $5, $30
    sw $31, 16($29)
    sw $15, 20($29); sw $24, 24($29); sw $5, 28($29)
    lui $4, %hi(md + MD_ZT)
    lw $4, %lo(md + MD_ZT)($4)
    sll $1, $30, 4
    subu $1, $1, $30
    subu $4, $4, $1
    jal fm_stays
    andi $5, $15, 0xff
    lw $15, 20($29); lw $24, 24($29); lw $5, 28($29)
    lw $31, 16($29)
    la $25, z80_ram
    move $14, $0
    addiu $4, $30, -1
    sltu $1, $2, $4
    bnezl $1, 5f
    move $4, $2
5:  addiu $3, $28, %gp_rel(z_look)
    slt $1, $4, $5
    lhu $2, 0($3)
    bnez $1, 1b                 # the status changes too soon
    andi $2, $2, 0x7fff
6:  divu $0, $4, $5
    lw $6, 36($3)
    lui $1, 1
    or $15, $15, $1
    subu $6, $24, $6
    mflo $7
    nop
    nop
    multu $7, $5
    mflo $5
    nop
    nop
    multu $7, $6
    mflo $6
    subu $30, $30, $5
    addu $24, $24, $6
    sw $30, 4($3)
    sw $24, 36($3)
9:  jr $31
    nop
8:  lw $1, 72($3)               # a loop that counts, for one: the next look at it comes later and later,
    sll $1, $1, 1
    ori $1, $1, AGAIN
    slti $2, $1, 256
    sw $1, 72($3)
    bnez $2, 9b
    sw $1, 0($3)
    sw $0, -8($31)              # and at last this jump doesn't come by here any more
    cache 0x19, -8($31)
    cache 0x10, -8($31)
    jr $31
    sw $0, 72($3)
    .section .sbss.z_look, "aw", @nobits
    .balign 16
    .globl z_look
z_look: .space 76
    .section .text.jit_cold, "ax", @progbits
# from the exception vector (jit_trap): a trap was sprung in translated code, at ra
    .globl z_trap
z_trap:
    lui $1, %hi(z_trap_regs)
    addiu $1, $1, %lo(z_trap_regs)
    sw $2, 8($1); sw $3, 12($1); sw $4, 16($1); sw $5, 20($1); sw $6, 24($1); sw $8, 32($1); sw $9, 36($1); sw $10, 40($1); sw $11, 44($1); sw $12, 48($1); sw $13, 52($1)
    sw $16, 64($1); sw $17, 68($1); sw $18, 72($1); sw $19, 76($1); sw $20, 80($1); sw $21, 84($1); sw $22, 88($1); sw $23, 92($1); sw $24, 96($1); sw $31, 124($1)
    move $4, $31
    jal zc_trap
    nop
    lui $1, %hi(z_trap_regs)
    addiu $1, $1, %lo(z_trap_regs)
    move $7, $2
    lw $2, 8($1); lw $3, 12($1); lw $4, 16($1); lw $5, 20($1); lw $6, 24($1); lw $8, 32($1); lw $9, 36($1); lw $10, 40($1); lw $11, 44($1); lw $12, 48($1); lw $13, 52($1)
    lw $24, 96($1); lw $31, 124($1)
    la $25, z80_ram
    AWAY
    bnez $7, 1f
    nop
    jr $31
    nop
1:  lh $1, 4($7)
    lbu $2, 10($7)
    addu $30, $30, $1
    addu $24, $24, $2
    j z_smc
    lhu $2, 6($7)
# not translated: entered with the address in v0
    .globl z_new
z_new:
    OUT
    jal z_translate
    move $4, $2
    move $4, $2
    IN
    jr $4
    nop
# a byte of code was written (a0): leave at v0
    .globl z_smc
z_smc:
    OUT
    jal z_code_written
    sh $2, Z_PC($3)
    j z_out
    li $4, 0
    .section .text.z80_entry, "ax", @progbits
# memory that isn't the Z80's own: a0 = address (kept), a1 = value (kept), a2 = cycles to add for the time; result v0
    .macro NOW                  # a2: the time in master clocks (z80_now() in md.c)
    addu $2, $30, $6
    lui $3, %hi(md + MD_ZT)
    lw $3, %lo(md + MD_ZT)($3)
    sll $6, $2, 4
    subu $2, $2, $6
    addu $6, $3, $2
    .endm
    .globl z_rd, z_rd_c, z_wr_c
z_rd:
    srl $1, $4, 15
    beqz $1, 1f
    lui $3, %hi(z_bankp)
    lw $3, %lo(z_bankp)($3)
    beqz $3, 1f
    addu $3, $3, $4
    lui $2, %hi(z80_lim)
    lw $2, %lo(z80_lim)($2)
    addu $1, $30, $6
    subu $1, $1, $2             # the bus is taken: wait
    bgtzl $1, 5f
    subu $30, $30, $1
5:  lui $1, %hi(z80_rom_reads)
    lw $2, %lo(z80_rom_reads)($1)
    addiu $30, $30, -3
    addiu $2, $2, 1
    AWAY
    sw $2, %lo(z80_rom_reads)($1)
    jr $31
    lbu $2, 0($3)
1:  srl $1, $4, 13
    li $2, 2
    bne $1, $2, z_rd_c
    andi $7, $4, 3
    NOW
    bnez $7, 1f
    lw $2, %gp_rel(snd_t_next)($28)
    sltu $1, $6, $2
    beqz $1, 1f
    lui $3, %hi(snd_busy)
    lw $3, %lo(snd_busy)($3)
    lbu $2, %gp_rel(snd_t_flag)($28)
    subu $3, $6, $3             # the status, as in fm_get
    slti $3, $3, BUSY
    sll $3, $3, 7
    or $2, $2, $3
    xor $1, $15, $2
    andi $1, $1, 0xff
    or $14, $14, $1
    move $15, $2
    ori $3, $2, LINGERS << 8
    lui $1, %hi(snd_told)
    jr $31
    sw $3, %lo(snd_told)($1)
1:  j fm_get
    AWAY
z_rd_c:
    la $3, zc_rd
9:  AWAY
    sw $31, 16($29); sw $4, 20($29); sw $5, 24($29); sw $24, 28($29)
    la $1, z80
    addu $2, $30, $6
    sw $2, Z_CYC($1)
    lui $1, %hi(z80_pen)
    jalr $3
    sw $0, %lo(z80_pen)($1)
    lui $3, %hi(z80_pen)
    lw $3, %lo(z80_pen)($3)
    subu $30, $30, $3
    la $25, z80_ram
    lw $31, 16($29); lw $4, 20($29); lw $5, 24($29)
    jr $31
    lw $24, 28($29)
#define MD_BANK 100          // md.z80_bank, checked in md.c
    .globl z_rd16, z_wr, z_wr16
z_rd16:
    la $3, zc_rd16
    b 9b
    nop
z_wr:
    srl $1, $4, 14
    beqz $1, 4f                 # the RAM's mirror: as if at home
    srl $1, $4, 13
    li $3, 2
    bne $1, $3, 1f
    srl $1, $4, 8
    NOW
    j fm_put
    AWAY
1:    li $3, 0x60
    bne $1, $3, 1f
    # the bank for reading the cartridge, a bit at a time: some games set it before every sample. Where it points is
    # looked up at the next read (z80_read_ext).
    lui $1, %hi(md + MD_BANK)
    lw $3, %lo(md + MD_BANK)($1)
    andi $2, $5, 1
    sll $2, $2, 8
    srl $3, $3, 16
    or $3, $3, $2
    sll $3, $3, 15
    sw $3, %lo(md + MD_BANK)($1)
    lui $1, %hi(z_bankp)
    AWAY
    jr $31
    sw $0, %lo(z_bankp)($1)
1:
z_wr_c:
    la $3, zc_wr
    b 9b
    nop
z_wr16:
    srl $1, $4, 14
    beqz $1, 3f                 # the RAM's mirror: as if at home
    nop
    la $3, zc_wr16
    b 9b
    nop
3:  la $3, zc_wr16
    andi $2, $4, 0x1fff
    xori $1, $2, 0x1fff
    beqz $1, 9b                 # both ends at once: the long way
4:  andi $2, $4, 0x1fff
    move $4, $2
    addiu $31, $31, 8
    jr $31                      # returns two instructions further on
    nop
    .section .text.jit_cold, "ax", @progbits
# one instruction by the interpreter: address in v0, a2 as above (its own cycles are part of the block's)
    .globl z_step
z_step:
    sw $31, 16($29); sw $30, 24($29); sw $24, 28($29)
    OUT
    sh $2, Z_PC($3)
    lui $1, %hi(z80_pen)
    sw $0, %lo(z80_pen)($1)
    jal zc_step
    move $4, $6
    IN
    lw $31, 16($29); lw $30, 24($29); lw $24, 28($29)
    lui $2, %hi(z80_pen)
    lw $2, %lo(z80_pen)($2)
    jr $31
    subu $30, $30, $2
    .section .text.z80_entry, "ax", @progbits
# the same at a block's end, all counts up to date
    .globl z_stepend
z_stepend:
    OUT
    jal zc_stepend
    sh $2, Z_PC($3)
    beqz $2, z_out
    li $4, 0
    move $4, $2
    IN
    jr $4
    nop
    .section .text.jit_cold, "ax", @progbits
# a loop that only waits: v0 = its address, a0 = cycles a turn, a1 = R a turn, a2 = 1: waits for the FM chip
    .globl z_idle
z_idle:
    OUT
    sh $2, Z_PC($3)
    jal zc_idle
    nop
    j z_out
    li $4, 0

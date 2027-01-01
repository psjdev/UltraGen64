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
    .endm
#define MD_ZT 88             // md.z80_t, checked in md.c
#define MD_UNTIL 92          // md.dma_until
#define MD_STOP 96           // the word with md.z80_bus and md.z80_reset in the middle
#define Z_IFF1 27
#define Z_HALTIRQ 30
#define Z_EIWAIT 32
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
    sw $2, %lo(z80_rom_reads)($1)
    jr $31
    lbu $2, 0($3)
1:  srl $1, $4, 13
    li $2, 2
    bne $1, $2, z_rd_c
    nop
    NOW
    j fm_get
    nop
z_rd_c:
    la $3, zc_rd
9:  sw $31, 16($29); sw $4, 20($29); sw $5, 24($29); sw $24, 28($29)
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
    nop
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

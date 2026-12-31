# The sound chip's ports, for programs that write to it by the thousand: sound.c has the same in C for the PC build (wr(), fm_status()).
# From translated Z80 code (z_wr, z_rd in z80_entry.S) and from C. Only what gives the FM synthesis an order goes on to C.
#   a0 = the port, any address of it   a1 = the byte   a2 = the time in master clocks
# a0, a1, s0 to s7, t8, t9 and fp stay as they are: the Z80's state is in them.
    .set noreorder
    .set noat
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
#define t8 $24
#define t9 $25
#define gp $28
#define sp $29
#define ra $31
#define LIST_WORD 4             /* snd_lists_t */
#define LIST_NWORD 12
#define BUSY (32 * 6 * 7)       /* MCLK_BUSY */
#define LINGERS 14

    .section .text.fm_write, "ax", @progbits
    .globl fm_write, fm_put
fm_write:                       # (t, port, v)
    move v0, a0
    move a0, a1
    move a1, a2
    move a2, v0
fm_put:
    andi AT, a0, 1
    bnez AT, 1f
    lhu v0, %gp_rel(snd_latch)(gp)
    andi v1, a0, 2
    sll v1, v1, 7
    or v1, v1, a1
9:  jr ra
    sh v1, %gp_rel(snd_latch)(gp)
1:  lui v1, %hi(snd_busy)
    li AT, 0x2a
    bne v0, AT, 4f
    sw a2, %lo(snd_busy)(v1)
    # a sample for channel 6: the common write, no order needed. Where its time lies in the sound (sample_at()), ...
    lw v0, %gp_rel(snd_slope)(gp)
    lw v1, %gp_rel(snd_frac)(gp)
    mult a2, v0
    addu v1, v1, a2
    lui AT, 0x8208              # 2^37 / 63, rounded up: / 1008
    ori AT, AT, 0x2083
    mflo v0
    sra v0, v0, 16
    addu v0, v0, v1
    srl v0, v0, 4
    multu v0, AT
    lw v1, %gp_rel(snd_most)(gp)
    lw a3, %gp_rel(snd_dac_at)(gp)
    lh t0, %gp_rel(snd_dac_v)(gp)
    mfhi v0
    srl v0, v0, 5
    slt AT, v0, v1
    beqzl AT, 1f
    move v0, v1
1:  slt AT, v0, a3
    bnezl AT, 1f
    move v0, a3
1:  xori a3, a1, 0x80           # ... and its value, if that is new
    sll a3, a3, 24
    sra a3, a3, 16
    beq a3, t0, 3f
    sw v0, %gp_rel(snd_dac_at)(gp)
    slt AT, v0, v1
    beqz AT, 3f
    sh a3, %gp_rel(snd_dac_v)(gp)
    la v1, snd_lists
    lw t0, LIST_NWORD(v1)
    lw AT, LIST_WORD(v1)
    sll t1, t0, 2
    beqz t0, 1f
    addu t1, t1, AT
    lhu AT, -4(t1)
    beql AT, v0, 2f             # the last one was for the same sample
    addiu t1, t1, -4
1:  addiu t0, t0, 1
    andi AT, t1, 15
    bnez AT, 2f
    sw t0, LIST_NWORD(v1)
    cache 0x0d, 0(t1)
2:  sh v0, 0(t1)
    sh a3, 2(t1)
3:  jr ra
    nop
4:  li AT, 0x28
    beq v0, AT, 5f
    lui v1, %hi(snd_reg)
    addu v1, v1, v0
    lbu v1, %lo(snd_reg)(v1)
    # what changes nothing, from drivers that write everything over and over (Burning Force lets a key go 463 times a picture)
    bne v1, a1, fm_more
    andi v1, v0, 0xf0
    xori AT, v1, 0xa0
    beqz AT, fm_more            # (tones are taken over by the second byte, the same or not)
    sltiu AT, v1, 0x30
    beqz AT, 3b
    li AT, 0x27
    bne v0, AT, fm_more         # the timers: only their flags
    andi v1, a1, 3
    lbu AT, %gp_rel(snd_t_run)(gp)
    bne AT, v1, fm_more
    lw v1, %gp_rel(snd_t_next)(gp)
    sltu AT, a2, v1
    beqz AT, fm_more
    lbu a3, %gp_rel(snd_t_flag)(gp)
    srl v1, a1, 4
    or a3, a3, v1
    xor a3, a3, v1
    jr ra
    sb a3, %gp_rel(snd_t_flag)(gp)
5:  andi v1, a1, 3              # a key: key_ch(), key_bits()
    xori AT, v1, 3
    beqz AT, 3b
    andi AT, a1, 4
    bnezl AT, 1f
    addiu v1, v1, 3
1:  addu v1, v1, gp
    lbu v1, %gp_rel(snd_keyon)(v1)
    srl a3, a1, 4
    srl AT, a3, 1
    xor AT, AT, a3
    andi AT, AT, 2
    xor a3, a3, AT
    sll AT, AT, 1
    xor a3, a3, AT
    beq v1, a3, 3b
    nop
fm_more:                        # v0 = the register
    addiu sp, sp, -40
    sw ra, 32(sp); sw a0, 16(sp); sw a1, 20(sp); sw t8, 24(sp)
    move a0, a2
    move a2, a1
    jal wr_more
    move a1, v0
fm_back:
    lw ra, 32(sp); lw a0, 16(sp); lw a1, 20(sp); lw t8, 24(sp)
    la t9, z80_ram
    jr ra
    addiu sp, sp, 40

# the status: busy, and the timers' flags. The other three addresses give the last answer, as long as it stays on the pins.
    .section .text.fm_status, "ax", @progbits
    .globl fm_status, fm_get
fm_status:                      # (t)
    move a2, a0
    move a0, zero
fm_get:
    lui a3, %hi(snd_told)
    andi AT, a0, 3
    bnez AT, 1f
    lw v0, %gp_rel(snd_t_next)(gp)
    sltu AT, a2, v0
    beqz AT, 2f
    lui v1, %hi(snd_busy)
    lw v1, %lo(snd_busy)(v1)
    lbu v0, %gp_rel(snd_t_flag)(gp)
    subu v1, a2, v1
    slti v1, v1, BUSY
    sll v1, v1, 7
    or v0, v0, v1
    ori v1, v0, LINGERS << 8
    jr ra
    sw v1, %lo(snd_told)(a3)
1:  lw v1, %lo(snd_told)(a3)
    srl v0, v1, 8
    bnezl v0, 1f
    andi v0, v1, 255
1:  jr ra
    nop
2:  addiu sp, sp, -40           # a timer has run out
    sw ra, 32(sp); sw a0, 16(sp); sw a1, 20(sp); sw t8, 24(sp)
    jal fm_status_late
    move a0, a2
    j fm_back
    nop

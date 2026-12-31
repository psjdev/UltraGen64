# The 68000's code when it runs for the first times: an interpreter for the instructions that make up nearly all of it, small enough to stay in the
# instruction cache beside what else runs then. It works on cpu68k (m68k.h), the cartridge and work RAM only: whatever else an instruction touches,
# or one that isn't here, is left as it was for m68k_step(). Times and flags are the ones of m68k.c, which tests/t_jit4.c compares it with.
#
# u32 cold_run(m68k_t *cpu, const u16 *at, u32 pc): at: where the cartridge or work RAM has pc. Goes on until the clocks run out or to a place that
# may have recompiled code or be due for it (1), or to an instruction that isn't for here (0). Branches that are taken and the ends of 128 bytes
# count as visits, as in jit.c's cold(). (Interrupts: nothing in here lets one in that wasn't let in before.)
#define zero $0
#define AT $1
#define v0 $2
#define v1 $3
#define C  $4       /* cpu68k */
#define IP $5       /* the next word */
#define CY $6       /* clocks left */
#define PB $7       /* 68000's address = place + PB */
#define OP $8
#define T1 $9       /* where the instruction starts */
#define UP $10      /* undo: the register that was stepped, and what was in it */
#define UV $11
#define x  $12
#define RAM $13
#define A  $14      /* the value of the operand (A), sign-extended */
#define SH $15      /* 24, 16, 0: a byte, word, long word to the top */
#define B  $16      /* the other operand, saved */
#define L2 $17      /* return address, saved */
#define W  $18      /* what for: 0 read, 1 write, 2 only the address */
#define CL $24      /* the instruction's clocks */
#define P  $25      /* the operand's place; registers too */
#define sp $29
#define ra $31
    .macro STEP                     # AT = by how much (An)+ and -(An) step: 1, 2, 4, and 2 for a byte on the stack. v0: C + the register's place
    srl AT, SH, 3
    li x, 4
    subu AT, x, AT
    subu x, v0, C
    addiu x, x, -28
    sltiu x, x, 1
    sltiu P, AT, 2
    and x, x, P
    addu AT, AT, x
    .endm
#define FN 0x40
#define FZ 0x44
#define FC 0x48
#define FV 0x4C
#define FX 0x50
#define PC 0x54
#define CYC 0x58
    .set noreorder
    .set noat
    .section .text.cold_run, "ax", @progbits
    .align 5
    .globl cold_run
cold_run:
    addiu sp, sp, -40
    sd B, 8(sp)
    sd L2, 16(sp)
    sd W, 24(sp)
    sd ra, 32(sp)
    subu PB, CY, IP
    lw CY, CYC(C)
    lui RAM, %hi(jit_ram)
    lw RAM, %lo(jit_ram)(RAM)
    lhu OP, 0(IP)
loop:
    lui v1, %hi(groups)
    srl AT, OP, 10
    andi AT, AT, 0x3c
    addu v1, v1, AT
    lw v1, %lo(groups)(v1)
    move T1, IP
    move UP, sp
    addiu IP, IP, 2
    li W, 0
    jr v1
    andi v0, OP, 0x3f

back:                               # not for here
    sw UV, 0(UP)
    move IP, T1
    b leave
    li v0, 0

# ---- the operand ----  v0: mode and register, SH, W. Out: P; v1: the 68000's address; CL has its clocks added. Uses AT, x, v0
ea:
    lui v1, %hi(modes)
    andi AT, v0, 0x38
    srl AT, AT, 1
    addu v1, v1, AT
    lw v1, %lo(modes)(v1)
    andi v0, v0, 7
    sll v0, v0, 2
    jr v1
    addu v0, v0, C
e_an:
    addiu v0, v0, 32
e_dn:
    srl AT, SH, 3
    jr ra
    addu P, v0, AT
e_post:
    lw v1, 32(v0)
    move L2, ra
    jal place
    addiu CL, CL, 4
    addiu UP, v0, 32
    move UV, v1
    move A, P
    STEP
    move P, A
    addu AT, v1, AT
    jr L2
    sw AT, 32(v0)
e_pre:
    STEP
    lw v1, 32(v0)
    move L2, ra
    subu v1, v1, AT
    jal place
    addiu CL, CL, 6
    lw UV, 32(v0)
    addiu UP, v0, 32
    jr L2
    sw v1, 32(v0)
e_ind:
    lw v1, 32(v0)
    b place
    addiu CL, CL, 4
e_more:                             # xxx.W, xxx.L, d(PC), d(PC,Xn), #n
    subu v0, v0, C
    beqz v0, 1f
    li v1, 0
    addiu v0, v0, -8
    bltz v0, 3f
    nop
    beqz v0, 1f
    addu v1, IP, PB
    addiu v0, v0, -4
    beqz v0, e_x
    addiu v0, v0, -4
    bnez v0, back
    addiu CL, CL, 4
    move P, IP
    beqz SH, 2f
    addiu IP, IP, 2
    andi AT, SH, 8                  # a byte is the second one
    srl AT, AT, 3
    jr ra
    addu P, P, AT
2:  addiu CL, CL, 4
    jr ra
    addiu IP, IP, 2
3:  lhu v1, 0(IP)
    lhu AT, 2(IP)
    addiu IP, IP, 4
    sll v1, v1, 16
    addiu CL, CL, 12
    b place
    or v1, v1, AT
e_disp:
    lw v1, 32(v0)
1:  lh AT, 0(IP)
    addiu IP, IP, 2
    addiu CL, CL, 8
    b place
    addu v1, v1, AT
e_index:
    lw v1, 32(v0)
e_x:
    lhu x, 0(IP)
    addiu IP, IP, 2
    addiu CL, CL, 10
    srl AT, x, 10
    andi AT, AT, 0x3c
    addu AT, AT, C
    lw AT, 0(AT)
    andi P, x, 0x800
    bnez P, 1f
    sll x, x, 24
    sll AT, AT, 16
    sra AT, AT, 16
1:  addu v1, v1, AT
    sra x, x, 24
    addu v1, v1, x
place:                              # where v1 is. (Odd addresses, and what crosses the end of a piece of memory, aren't for here.)
    sltiu AT, W, 2
    beqz AT, 9f
    sll AT, v1, 8
    srl AT, AT, 27
    sltiu x, AT, 28
    beqz x, 2f
    sltiu P, AT, 8
    beqz P, back
    sll AT, AT, 2
    bnez W, back
    lui x, %hi(jit_win)
    addu x, x, AT
    lw x, %lo(jit_win)(x)
    sll P, v1, 13
    beqz x, back
    srl P, P, 13
    bnez SH, 3f
    addu x, x, P
    addiu AT, P, 2
    srl AT, AT, 19
    b 4f
    addiu CL, CL, 4
2:  andi P, v1, 0xffff
    bnez SH, 3f
    addu x, RAM, P
    addiu AT, P, 2
    srl AT, AT, 16
    addiu CL, CL, 4
4:  bnez AT, back
    andi AT, v1, 1
    bnez AT, back
    move P, x
9:  jr ra
    nop
3:  sltiu AT, SH, 24
    and AT, AT, v1
    bnez AT, back
    move P, x
    jr ra
    nop

get:                                # A = what is at P
    beqz SH, 1f
    sltiu AT, SH, 24
    bnez AT, 2f
    nop
    jr ra
    lb A, 0(P)
1:  lwl A, 0(P)
    jr ra
    lwr A, 3(P)
2:  jr ra
    lh A, 0(P)

size:                               # SH from bits 6 and 7; 3: not for here
    srl AT, OP, 3
    andi AT, AT, 0x18
    li SH, 0x1018
    srlv SH, SH, AT
    andi SH, SH, 0xff
    xori AT, AT, 0x18
    beqz AT, back
    nop
    jr ra
    nop
dx:                                 # AT = the place of Dx, from bits 9 to 11
    srl AT, OP, 7
    andi AT, AT, 0x1c
    jr ra
    addu AT, AT, C

# ---- operations ----  v0 = A, B
do_or:
    b put_logic
    or v0, A, B
do_and:
    b put_logic
    and v0, A, B
do_eor:
    b put_logic
    xor v0, A, B
do_add:
    sllv AT, A, SH
    sllv x, B, SH
    addu v0, AT, x
    sltu v1, v0, AT
    xor AT, AT, v0
    xor x, x, v0
    b put_sum
    and AT, AT, x
do_sub:
    sllv AT, A, SH
    sllv x, B, SH
    subu v0, AT, x
    sltu v1, AT, x
    xor x, AT, x
    xor AT, AT, v0
    and AT, AT, x
put_sum:
    sw v1, FX(C)
    sw v1, FC(C)
    sw AT, FV(C)
    sw v0, FN(C)
    sw v0, FZ(C)
    b put
    srlv v0, v0, SH
do_cmp:
    sllv AT, A, SH
    sllv x, B, SH
    subu v0, AT, x
    sltu v1, AT, x
    xor x, AT, x
    xor AT, AT, v0
    and AT, AT, x
    sw v1, FC(C)
    sw AT, FV(C)
    sw v0, FN(C)
    b done
    sw v0, FZ(C)

put_logic:                          # v0 goes to P, with the flags of a logical operation
    sllv AT, v0, SH
    srav AT, AT, SH
    sw AT, FN(C)
    sw AT, FZ(C)
    sw zero, FC(C)
    sw zero, FV(C)
put:                                # v0 goes to P
    beqz SH, 1f
    sltiu AT, SH, 24
    bnez AT, 2f
    nop
    b done
    sb v0, 0(P)
1:  swl v0, 0(P)
    b done
    swr v0, 3(P)
2:  sh v0, 0(P)
done:                               # CL: its clocks
    subu CY, CY, CL
    addu v0, IP, PB
    addu AT, T1, PB
    xor AT, AT, v0
    srl AT, AT, 7
    bnez AT, visit
    move v1, v0
    li v0, 1
    bgtzl CY, loop
    lhu OP, 0(IP)
leave:
    addu AT, IP, PB
    sw AT, PC(C)
    sw CY, CYC(C)
    ld B, 8(sp)
    ld L2, 16(sp)
    ld W, 24(sp)
    ld ra, 32(sp)
    jr ra
    addiu sp, sp, 40
turn:                               # a branch that is taken: IP
    subu CY, CY, CL
    addu v1, IP, PB
visit:                              # v1 = the 68000's address
    blez CY, leave
    li v0, 1
    srl x, v1, 19
    sltiu AT, x, 8
    beqz AT, leave                  # (work RAM: jit.c looks after code that changes)
    sll x, x, 2
    lui AT, %hi(jit_win)
    addu AT, AT, x
    lw IP, %lo(jit_win)(AT)
    andi x, v1, 1
    sll AT, v1, 13
    beqz IP, 1f
    srl AT, AT, 13
    addu IP, IP, AT
    bnez x, 2f
    subu PB, v1, IP
    andi AT, v1, 0xffff
    addiu AT, AT, 128
    srl AT, AT, 16
    bnez AT, leave
    srl AT, v1, 3
    andi AT, AT, 0xfff8
    lui x, %hi(jit_at_place)
    addu x, x, AT
    lw AT, %lo(jit_at_place)(x)
    srl A, v1, 1
    srlv AT, AT, A
    andi AT, AT, 1
    bnez AT, leave                  # something starts here
    srl x, v1, 15
    xor x, x, A
    andi x, x, 0x3fff
    lui AT, %hi(jit_warmth)
    addu x, x, AT
    lui P, %hi(jit_warm)
    lw P, %lo(jit_warm)(P)
    lbu A, %lo(jit_warmth)(x)
    sltu P, A, P
    beqz P, leave                   # worth making now
    addiu AT, A, 1
    bnez A, 3f
    sb AT, %lo(jit_warmth)(x)
    lui x, %hi(jit_soon)            # the first time: jit_ahead() shall look at it
    addiu x, x, %lo(jit_soon)
    lw AT, 0x4000(x)
    lw P, 0x4004(x)
    addiu A, AT, 1
    subu P, AT, P
    sltiu P, P, 4096
    beqz P, 3f
    andi AT, AT, 4095
    sw A, 0x4000(x)
    sll AT, AT, 2
    addu x, x, AT
    addiu AT, v1, 1                 # (odd: not if it is in the middle of something)
    sw AT, 0(x)
3:  b loop
    lhu OP, 0(IP)
1:  subu IP, v1, PB
2:  b leave
    nop

# ---- the instructions, by their first four bits ----
g1: b g123
    li SH, 24
g3: b g123
    li SH, 16
g2: li SH, 0
g123:                               # MOVE, MOVEA
    jal ea
    li CL, 4
    jal get
    nop
    srl AT, OP, 6
    andi AT, AT, 7
    addiu x, AT, -1
    beqz x, movea
    srl v0, OP, 9
    andi v0, v0, 7
    sll x, AT, 3
    or v0, v0, x
    sltiu x, v0, 0x3a
    beqz x, back
    xori AT, AT, 4
    sltiu AT, AT, 1                 # -(An) takes two less here
    sll AT, AT, 1
    subu CL, CL, AT
    move B, A
    jal ea
    li W, 1
    b put_logic
    move v0, B
movea:
    jal dx
    sll v0, A, 1
    addiu AT, AT, 32
to_an:                              # A goes to the address register at AT, unless its upper bits would lead translated code astray
    xor v0, v0, A
    bltz v0, back
    nop
    b done
    sw A, 0(AT)

g7: andi AT, OP, 0x100              # MOVEQ
    bnez AT, back
    li SH, 0
    sll v0, OP, 24
    sra v0, v0, 24
    jal dx
    li CL, 4
    b put_logic
    move P, AT

g6: sll v1, OP, 24                  # Bcc, BRA, BSR
    sra v1, v1, 24
    li CL, 8
    bnez v1, 1f
    addu v1, v1, T1
    lh v1, 0(IP)
    addiu IP, IP, 2
    li CL, 12
    addu v1, v1, T1
1:  srl AT, OP, 8
    andi AT, AT, 15
    addiu x, AT, -1
    beqz x, bsr
    addiu v1, v1, 2
    jal cond
    nop
    beqz v0, done
    li AT, 10
    move CL, AT
    b turn
    move IP, v1
bsr:
    li CL, 18
    addu v1, v1, PB
call:                               # to v1 (a 68000's address), the way back is IP
    move B, v1
    lw v1, 60(C)
    li W, 1
    li SH, 0
    jal place
    addiu v1, v1, -4
    addiu CL, CL, -4                # (place() adds them for a long word)
    addu AT, IP, PB
    swl AT, 0(P)
    swr AT, 3(P)
    sw v1, 60(C)
    b turn
    subu IP, B, PB

cond:                               # v0 = 1: the condition AT holds. Keeps v1
    lw x, FN(C)
    lw v0, FV(C)
    lw P, FZ(C)
    lw A, FC(C)
    srl x, x, 31
    srl v0, v0, 31
    sltiu P, P, 1
    or B, A, P                      # bit 1: C or Z, 2: C, 3: Z, 4: V, 5: N, 6: N and V differ, 7: that or Z; the condition is that it is 0
    sll B, B, 1
    sll A, A, 2
    or B, B, A
    sll A, P, 3
    or B, B, A
    sll A, v0, 4
    or B, B, A
    sll A, x, 5
    or B, B, A
    xor x, x, v0
    sll A, x, 6
    or B, B, A
    or x, x, P
    sll x, x, 7
    or B, B, x
    srl x, AT, 1
    srlv B, B, x
    xor B, B, AT
    xori v0, B, 1
    jr ra
    andi v0, v0, 1

g5: srl AT, OP, 6                   # ADDQ, SUBQ, DBcc
    andi AT, AT, 3
    addiu AT, AT, -3
    beqz AT, dbcc
    srl B, OP, 9
    andi B, B, 7
    li AT, 8
    bnez B, 1f
    andi x, v0, 0x38
    move B, AT
1:  addiu x, x, -8
    beqz x, addq_a
    li CL, 8
    jal size
    li W, 1
    jal ea
    nop
    jal get
    andi v0, OP, 0x38
    bnez v0, 1f
    nop
    beqz SH, 2f                     # Dn: 4, 8 for a long word
    nop
    b 2f
    li CL, 4
1:  bnez SH, 2f
    nop
    addiu CL, CL, 4
2:  andi AT, OP, 0x100
    bnez AT, do_sub
    nop
    b do_add
    nop
addq_a:
    sll v0, OP, 2
    andi v0, v0, 0x1c
    addu v0, v0, C
    lw AT, 32(v0)
    andi x, OP, 0x100
    beqz x, 1f
    nop
    subu B, zero, B
1:  addu AT, AT, B
    b done
    sw AT, 32(v0)
dbcc:
    andi x, v0, 0x38
    addiu x, x, -8
    bnez x, back                    # (Scc)
    srl AT, OP, 8
    jal cond
    andi AT, AT, 15
    lh v1, 0(IP)
    addiu IP, IP, 2
    bnez v0, done
    li CL, 12
    sll v0, OP, 2
    andi v0, v0, 0x1c
    addu v0, v0, C
    lhu AT, 2(v0)
    addiu x, AT, -1
    sh x, 2(v0)
    beqz AT, done
    li CL, 14
    li CL, 10
    addu v1, v1, T1
    b turn
    addiu IP, v1, 2

# OR, SUB, CMP, EOR, AND, ADD
g8: b alu
    li L2, 0
g9: b alu
    li L2, 4
gb: b alu
    li L2, 8
gc: b alu
    li L2, 12
gd: li L2, 16
alu:
    sw L2, 4(sp)
    srl AT, OP, 6
    andi AT, AT, 3
    addiu AT, AT, -3
    beqz AT, alu_a
    nop
    jal size
    nop
    andi AT, OP, 0x100
    bnez AT, alu_to
    nop
    jal ea
    li CL, 4
    jal get
    nop
    lw x, 4(sp)
    bnez SH, 2f
    move B, A
    li AT, 8
    addiu CL, CL, 2                 # a long word: 6, 8 from a register or #n
    beq x, AT, 2f
    andi AT, OP, 0x3f
    sltiu v0, AT, 16
    bnez v0, 1f
    xori AT, AT, 0x3c
    bnez AT, 2f
    nop
1:  addiu CL, CL, 2
2:  jal dx
    srl v0, SH, 3
    lw A, 0(AT)
    addu P, AT, v0
alu_do:
    lui AT, %hi(alus)
    addu AT, AT, x
    lw AT, %lo(alus)(AT)
    jr AT
    nop
alu_to:
    lw x, 4(sp)
    addiu x, x, -8
    bnez x, 1f
    andi AT, v0, 0x38
    addiu x, AT, -8
    beqz x, back                    # CMPM
    li AT, 16                       # (EOR may go to Dn)
1:  sltiu AT, AT, 16
    bnez AT, back                   # ADDX, SBCD, EXG...
    li W, 1
    bnez SH, 1f
    li CL, 8
    li CL, 12
1:  jal ea
    nop
    jal get
    andi v0, OP, 0x38
    bnez v0, 1f
    nop
    addiu CL, CL, -4                # (EOR to Dn: 4 and 8)
1:  jal dx
    lw x, 4(sp)
    lw B, 0(AT)
    xori AT, x, 8
    bnez AT, alu_do
    nop
    b do_eor
    nop
alu_a:                              # ADDA, SUBA, CMPA
    andi AT, L2, 11
    addiu x, L2, -12
    beqz L2, back                   # (DIV, MUL)
    andi AT, OP, 0x100
    beqz x, back
    li SH, 16
    bnez AT, 1f
    li CL, 8
    b 2f
    nop
1:  li SH, 0
    li CL, 6
2:  jal ea
    nop
    jal get
    nop
    jal dx
    lw x, 4(sp)
    addiu AT, AT, 32
    addiu v0, x, -8
    bnez v0, 1f
    move B, A
    beqz SH, 3f                     # CMPA: 6 for both
    nop
    addiu CL, CL, -2
3:  li SH, 0
    b do_cmp
    lw A, 0(AT)
1:  bnez SH, 2f
    andi v0, OP, 0x3f
    sltiu v1, v0, 16
    bnez v1, 1f
    xori v0, v0, 0x3c
    bnez v0, 2f
    nop
1:  addiu CL, CL, 2
2:  lw A, 0(AT)
    addiu x, x, -4
    bnez x, 1f
    nop
    subu B, zero, B
1:  addu A, A, B
    b to_an
    sll v0, A, 1

# ORI, ANDI, SUBI, ADDI, EORI, CMPI, and the bits
g0: andi AT, OP, 0x100
    bnez AT, bit_d
    srl x, OP, 9
    andi x, x, 7
    addiu AT, x, -4
    beqz AT, bit_s
    addiu AT, x, -7
    beqz AT, back
    xori AT, v0, 0x3c
    beqz AT, back
    nop
    jal size
    sw x, 4(sp)
    lhu B, 0(IP)
    bnez SH, 1f
    addiu IP, IP, 2
    lhu AT, 0(IP)
    addiu IP, IP, 2
    sll B, B, 16
    or B, B, AT
1:  lw x, 4(sp)
    addiu x, x, -6
    beqz x, 1f                      # CMPI
    li CL, 8
    li W, 1
    li CL, 12
1:  jal ea
    nop
    jal get
    andi v0, OP, 0x38
    lw x, 4(sp)
    addiu AT, x, -6
    beqz AT, cmpi
    nop
    bnez v0, 1f
    nop
    addiu CL, CL, -4                # Dn: 8, 16
1:  bnez SH, 2f
    sll x, x, 2
    addiu CL, CL, 8
2:  lui AT, %hi(imms)
    addu AT, AT, x
    lw AT, %lo(imms)(AT)
    jr AT
    nop
cmpi:
    bnez SH, do_cmp
    nop
    bnez v0, do_cmp
    addiu CL, CL, 4
    b do_cmp
    addiu CL, CL, 2

bit_s:
    lhu B, 0(IP)
    addiu IP, IP, 2
    b bits
    li CL, 4
bit_d:
    andi AT, v0, 0x38
    addiu AT, AT, -8
    beqz AT, back                   # MOVEP
    nop
    jal dx
    li CL, 0
    lw B, 0(AT)
bits:                               # BTST, BCHG, BCLR, BSET of bit B
    xori AT, v0, 0x3c
    beqz AT, back
    andi AT, v0, 0x38
    srl x, OP, 6
    beqz AT, bit_r
    andi x, x, 3
    andi B, B, 7
    li SH, 24
    addiu CL, CL, 4
    beqz x, 1f
    sw x, 4(sp)
    addiu CL, CL, 4
    li W, 1
1:  jal ea
    nop
    jal get
    lw x, 4(sp)
    b bit_do
    nop
bit_r:
    li SH, 0
    sll P, v0, 2
    addu P, P, C
    lw A, 0(P)
    andi AT, B, 16
    srl AT, AT, 3                   # 2 more for the upper half
    beqz x, bit_do
    addiu CL, CL, 6
    addu CL, CL, AT
    xori AT, x, 2
    bnez AT, bit_do
    nop
    addiu CL, CL, 2
bit_do:
    li AT, 1
    sllv B, AT, B
    and AT, A, B
    beqz x, done
    sw AT, FZ(C)
    or v0, A, B
    addiu x, x, -2
    bgtz x, put                     # BSET
    nop
    beqz x, 1f
    nop
    b put
    xor v0, A, B
1:  b put                           # BCLR (the bit is in v0 now)
    subu v0, v0, B

# the rest: one register, jumps, MOVEM
g4: andi AT, OP, 0x100
    bnez AT, lea
    srl x, OP, 7
    andi x, x, 0x1c
    lui AT, %hi(fours)
    addu AT, AT, x
    lw AT, %lo(fours)(AT)
    jr AT
    andi v1, OP, 0xc0
only:                               # v1 = the address alone
    sltiu AT, v0, 0x3c
    beqz AT, back
    srl x, v0, 3
    li AT, 0xe4
    srlv AT, AT, x
    andi AT, AT, 1
    beqz AT, back
    li W, 2
    b ea
    li SH, 16
lea:
    andi v1, OP, 0xc0
    xori v1, v1, 0xc0
    bnez v1, back
    nop
    jal only
    li CL, 0
    jal dx
    move A, v1
    addiu AT, AT, 32
    xori x, CL, 10
    bnez x, to_an
    sll v0, A, 1
    b to_an
    li CL, 12
clr:
    jal size
    li W, 1
    jal ea
    li CL, 8
    jal unary
    nop
    b put_logic
    li v0, 0
neg:
    jal size
    li W, 1
    jal ea
    li CL, 8
    jal unary
    nop
    jal get
    nop
    move B, A
    b do_sub
    li A, 0
not:
    jal size
    li W, 1
    jal ea
    li CL, 8
    jal unary
    nop
    jal get
    nop
    b put_logic
    nor v0, A, zero
unary:                              # clocks: 8 and 12, a register 4 and 6
    andi AT, OP, 0x38
    beqz AT, 1f
    nop
    bnez SH, 2f
    nop
    jr ra
    addiu CL, CL, 4
1:  bnez SH, 2f
    addiu CL, CL, -4
    addiu CL, CL, 2
2:  jr ra
    nop
tst:
    jal size
    nop
    jal ea
    li CL, 4
    jal get
    nop
    sw A, FN(C)
    sw A, FZ(C)
    sw zero, FC(C)
    b done
    sw zero, FV(C)
four:                               # SWAP, PEA, EXT, MOVEM to memory
    beqz v1, back
    andi AT, v0, 0x38
    addiu x, v1, -0x40
    bnez x, 1f
    nop
    bnez AT, pea
    sll v0, v0, 2
    addu P, v0, C                   # SWAP
    lw AT, 0(P)
    li SH, 0
    li CL, 4
    srl v0, AT, 16
    sll AT, AT, 16
    b put_logic
    or v0, v0, AT
1:  bnez AT, movem_to
    sll v0, v0, 2
    addu P, v0, C                   # EXT
    li CL, 4
    andi AT, OP, 0x40
    beqz AT, 1f
    li SH, 0
    b put_logic
    lh v0, 2(P)
1:  lb v0, 3(P)
    sh v0, 2(P)
    sw v0, FN(C)
    sw v0, FZ(C)
    sw zero, FC(C)
    b done
    sw zero, FV(C)
pea:
    srl v0, v0, 2
    jal only
    li CL, 8
    move A, v1
    xori x, CL, 18
    bnez x, 1f
    li SH, 0
    li CL, 20
1:  lw v1, 60(C)
    li W, 1
    jal place
    addiu v1, v1, -4
    addiu CL, CL, -4
    swl A, 0(P)
    swr A, 3(P)
    b done
    sw v1, 60(C)
seven:                              # JSR, JMP, RTS, NOP, LINK, UNLK
    andi AT, v1, 0x80
    beqz AT, 1f
    li AT, 12
    jal only
    li CL, 0
    li AT, 12                       # JMP: 8 and 10 with and without a displacement, 14 with an index, 12 for xxx.L
    beq CL, AT, 2f
    xori AT, CL, 8
    sltu AT, zero, AT
    sll AT, AT, 1
    addu CL, CL, AT
    addiu CL, CL, 2
2:  andi AT, OP, 0x40
    beqz AT, call_8
    nop
    b turn
    subu IP, v1, PB
call_8:
    b call
    addiu CL, CL, 8
1:  xori AT, OP, 0x4e75
    beqz AT, rts
    xori AT, OP, 0x4e71
    beqz AT, done
    li CL, 4
    srl AT, OP, 4
    xori AT, AT, 0x4e5
    bnez AT, back
    andi AT, OP, 8
    andi v0, OP, 7
    sll v0, v0, 2
    addu v0, v0, C
    bnez AT, unlk
    li SH, 0
    addiu AT, C, 28
    beq v0, AT, back                # LINK
    lw v1, 60(C)
    li W, 1
    jal place
    addiu v1, v1, -4
    lw A, 32(v0)
    lh AT, 0(IP)
    addiu IP, IP, 2
    li CL, 16
    swl A, 0(P)
    swr A, 3(P)
    sw v1, 32(v0)
    addu v1, v1, AT
    b done
    sw v1, 60(C)
unlk:
    lw v1, 32(v0)
    sll AT, v1, 1
    xor AT, AT, v1
    bltz AT, back
    nop
    jal place
    nop
    jal get
    li CL, 12
    sll AT, A, 1
    xor AT, AT, A
    bltz AT, back
    addiu v1, v1, 4
    sw v1, 60(C)
    b done
    sw A, 32(v0)
rts:
    lw v1, 60(C)
    jal place
    li SH, 0
    jal get
    li CL, 16
    addiu v1, v1, 4
    sw v1, 60(C)
    b turn
    subu IP, A, PB

movem_to:
    lhu B, 0(IP)
    addiu IP, IP, 2
    andi v0, OP, 0x3f
    andi x, v0, 0x38
    addiu AT, x, -0x18
    beqz AT, back
    addiu AT, x, -0x20
    bnez AT, 5f
    li W, 1
    andi v0, OP, 7
    sll v0, v0, 2
    addu v0, v0, C
    lw v1, 32(v0)
    li SH, 16
    jal place
    addiu v1, v1, -2
    andi AT, v1, 0xffff
    sltiu AT, AT, 64
    bnez AT, back
    addiu P, P, 2
    addiu v1, v1, 2
    li CL, 8
    andi SH, OP, 0x40
    addiu x, C, 60
1:  beqz B, 4f
    andi AT, B, 1
    beqz AT, 3f
    srl B, B, 1
    beqz SH, 2f
    lw A, 0(x)
    addiu P, P, -4
    addiu v1, v1, -4
    addiu CL, CL, 8
    swl A, 0(P)
    b 3f
    swr A, 3(P)
2:  addiu P, P, -2
    addiu v1, v1, -2
    addiu CL, CL, 4
    sh A, 0(P)
3:  b 1b
    addiu x, x, -4
4:  b done
    sw v1, 32(v0)
5:  sltiu AT, v0, 0x3a
    beqz AT, back
    li SH, 16
    jal ea
    li CL, 4
    andi AT, v1, 0xffff
    addiu AT, AT, 64
    srl AT, AT, 16
    bnez AT, back
    andi SH, OP, 0x40
    move x, C
1:  beqz B, done
    andi AT, B, 1
    beqz AT, 3f
    srl B, B, 1
    beqz SH, 2f
    lw A, 0(x)
    addiu CL, CL, 8
    swl A, 0(P)
    swr A, 3(P)
    b 3f
    addiu P, P, 4
2:  sh A, 0(P)
    addiu CL, CL, 4
    addiu P, P, 2
3:  b 1b
    addiu x, x, 4
movem_from:
    andi AT, v1, 0x80
    beqz AT, back
    lhu B, 0(IP)
    addiu IP, IP, 2
    andi AT, OP, 7                  # (not if the address comes from a register of the list)
    addiu AT, AT, 8
    srlv AT, B, AT
    andi AT, AT, 1
    bnez AT, back
    sltiu AT, v0, 0x3c
    beqz AT, back
    srl x, v0, 3
    li AT, 0xec
    srlv AT, AT, x
    andi AT, AT, 1
    beqz AT, back
    addiu x, x, -3
    bnez x, 1f
    li SH, 16
    xori v0, v0, 8                  # (An)+: as (An) first
1:  jal ea
    li CL, 8
    andi AT, v1, 0xffff
    addiu AT, AT, 64
    srl AT, AT, 16
    bnez AT, back
    andi SH, OP, 0x40
    move x, C
    addiu v0, C, 32
1:  beqz B, 5f
    andi AT, B, 1
    beqz AT, 4f
    srl B, B, 1
    beqz SH, 2f
    addiu CL, CL, 4
    lwl A, 0(P)
    lwr A, 3(P)
    addiu CL, CL, 4
    addiu P, P, 4
    b 3f
    addiu v1, v1, 4
2:  lh A, 0(P)
    addiu P, P, 2
    addiu v1, v1, 2
3:  sltu AT, x, v0
    bnez AT, 4f
    sw A, 0(x)
    sll AT, A, 1
    xor AT, AT, A
    bltz AT, back
4:  addiu x, x, 4
    b 1b
    nop
5:  andi AT, OP, 0x38
    xori AT, AT, 0x18
    bnez AT, done
    andi v0, OP, 7
    sll v0, v0, 2
    addu v0, v0, C
    b done
    sw v1, 32(v0)

ge: srl x, OP, 3                    # shifts of a register, but not through X
    andi x, x, 3
    xori AT, x, 2
    beqz AT, back
    nop
    jal size
    srl B, OP, 9
    andi B, B, 7
    andi AT, OP, 0x20
    beqz AT, 1f
    sll AT, B, 2
    addu AT, AT, C
    lw B, 0(AT)
    b 2f
    andi B, B, 63
1:  bnez B, 2f
    nop
    li B, 8
2:  sll CL, B, 1
    bnez SH, 1f
    addiu CL, CL, 6
    addiu CL, CL, 2
1:  andi P, OP, 7
    sll P, P, 2
    addu P, P, C
    lw A, 0(P)
    srl AT, SH, 3
    addu P, P, AT
    beqz B, put_logic               # by 0: X stays
    move v0, A
    andi v0, OP, 0x100
    addiu v1, x, -3
    beqz v1, roll
    sllv A, A, SH
    beqz v0, right
    li L2, 0
    dsll32 v1, A, 0
    dsrl32 v1, v1, 0
    dsllv v0, v1, B
    dsrl32 v1, v0, 0
    andi v1, v1, 1
    bnez x, 2f
    sll v0, v0, 0
    sltiu AT, B, 32                 # ASL: has the sign changed on the way?
    beqz AT, 1f
    sltu L2, zero, A
    srav AT, v0, B
    xor AT, AT, A
    sltu L2, zero, AT
1:  sll L2, L2, 31
2:  move AT, v0
    b shifted
    srlv v0, v0, SH
right:
    beqz x, 1f
    srav A, A, SH
    sllv A, A, SH
    dsll32 A, A, 0
    dsrl32 A, A, 0
    dsrlv A, A, SH
1:  dsll A, A, 1
    dsrav v0, A, B
    andi v1, v0, 1
    dsra v0, v0, 1
    sll v0, v0, 0
    sllv AT, v0, SH
shifted:
    sw v1, FX(C)
rolled:
    sw v1, FC(C)
    sw L2, FV(C)
    sw AT, FN(C)
    b put
    sw AT, FZ(C)
roll:
    dsll32 A, A, 0
    dsrl32 A, A, 0
    dsrlv A, A, SH
    li v1, 32
    bnez v0, 1f
    subu v1, v1, SH
    subu B, zero, B
1:  addiu AT, v1, -1
    and B, B, AT
    subu v1, v1, B
    dsllv B, A, B
    dsrlv v1, A, v1
    or B, B, v1
    sll B, B, 0
    andi v1, B, 1
    sllv AT, B, SH
    bnez v0, 1f
    li L2, 0
    srl v1, AT, 31
1:  b rolled
    move v0, B

    .section .rodata.cold_run, "a", @progbits
    .align 4
groups: .word g0, g1, g2, g3, g4, g5, g6, g7, g8, g9, back, gb, gc, gd, ge, back
modes:  .word e_dn, e_an, e_ind, e_post, e_pre, e_disp, e_index, e_more
fours:  .word back, clr, neg, not, four, tst, movem_from, seven
imms:   .word do_or, do_and, do_sub, do_add, back, do_eor
alus:   .word do_or, do_sub, do_cmp, do_and, do_add

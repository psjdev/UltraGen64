# memset() instead of the C library's: whole cache lines are claimed without reading from memory first what is overwritten anyway (create
# dirty exclusive, as CLAIM in md.h does). About a hundred lines a frame.
#define v0 $2
#define v1 $3
#define a0 $4
#define a1 $5
#define a2 $6
#define a3 $7
    .set noreorder
    .set noat
    .set mips3
    .section .text.memset, "ax", @progbits
    .globl memset
    .type memset, @function
memset:
    sltiu $1, a2, 32
    bnez $1, 5f
    move v0, a0
    andi a1, a1, 0xff
    dsll v1, a1, 8
    or a1, a1, v1
    dsll v1, a1, 16
    or a1, a1, v1
    dsll32 v1, a1, 0
    or a1, a1, v1
    sdl a1, 0(a0)               # up to a multiple of 8
    subu v1, $0, a0
    andi v1, v1, 7
    addu a0, a0, v1
    subu a2, a2, v1
    andi v1, a0, 8              # of 16
    beqz v1, 1f
    srl $1, a0, 29
    sd a1, 0(a0)
    addiu a0, a0, 8
    addiu a2, a2, -8
1:  addiu v1, $0, -16
    and v1, a2, v1
    addu a3, a0, v1             # up to here whole lines (one at least)
    xori $1, $1, 4
    bnez $1, 3f                 # not in cached memory without the TLB
    andi a2, a2, 15
2:  cache 0xd, 0(a0)
    sd a1, 0(a0)
    addiu a0, a0, 16
    bne a0, a3, 2b
    sd a1, -8(a0)
    b 4f
    andi v1, a2, 8
3:  sd a1, 0(a0)
    addiu a0, a0, 16
    bne a0, a3, 3b
    sd a1, -8(a0)
    andi v1, a2, 8
4:  beqz v1, 5f
    andi a2, a2, 7
    sd a1, 0(a0)
    addiu a0, a0, 8
5:  beqz a2, 7f
    addu a3, a0, a2
6:  addiu a0, a0, 1
    bne a0, a3, 6b
    sb a1, -1(a0)
7:  jr $31
    nop
    .size memset, . - memset

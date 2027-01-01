############################################################
# Puts together the lines of planes that scroll by columns, when they are so different sideways from line to line that strips
# (rsp_cols.S) would hold little more than one line each. Runs when rsp_vdp.S has unpacked the rows, and loads that again for the
# rest. Each line of a plane is 21 pieces of 16 pixels out of those rows. From one line to the next, all of them move sideways by the
# same: so one DMA brings a piece of two lines, if they are in the same row of cells. For the other columns, the second line comes
# extra. While one plane's pieces are on their way, those before them are put in order.
############################################################
#include <rsp.inc>
#include "vdpr.h"
    .set noat

    .data
    .org VDATA
    .align 3

    .text
#define head    s0
#define lineno  s1
#define linep   s2
#define source  s3
#define target  s4          /* where the line goes; plane B's lies LAYER_B behind it */
#define key     s5          /* whose heights are here: number, and the picture's width */
#define plane   s6          /* 0 or 2 */
#define ptab    s7          /* 0 or 128 */
#define height  gp
#define wide    k0          /* pixels across the plane - 1 */
#define both    k1          /* this line and the next one: 1, or 0 if it goes alone */
#define buf     fp          /* where this plane's pieces go, GA_PIECES or the other one */
#define out     a0          /* the lines whose pieces were asked for before: where they go, and bytes - 1 (0: there are none) */
#define outlen  a1
#define F_ON   1            /* LF_ */
#define F_H40  2
#define F_COLS 8

.macro WAIT_FULL r
9:  mfc0 \r, COP0_DMA_FULL
    bnez \r, 9b
    nop
.endm
.macro WAIT_IDLE r
9:  mfc0 \r, COP0_DMA_BUSY
    bnez \r, 9b
    nop
.endm
.macro COPY_IN sp, ram, len
    mtc0 \sp, COP0_DMA_SPADDR
    mtc0 \ram, COP0_DMA_RAMADDR
    mtc0 \len, COP0_DMA_READ
.endm

.macro COPY_OUT sp, ram, len
    mtc0 \sp, COP0_DMA_SPADDR
    mtc0 \ram, COP0_DMA_RAMADDR
    mtc0 \len, COP0_DMA_WRITE
.endm
.macro PIECE op, n, base, at, at2           # a column of two lines
    .if \n == 0
    \op $v12, \at, \base
    \op $v13, \at2, \base
    .elseif \n == 1
    \op $v14, \at, \base
    \op $v15, \at2, \base
    .elseif \n == 2
    \op $v16, \at, \base
    \op $v17, \at2, \base
    .elseif \n == 3
    \op $v18, \at, \base
    \op $v19, \at2, \base
    .elseif \n == 4
    \op $v20, \at, \base
    \op $v21, \at2, \base
    .elseif \n == 5
    \op $v22, \at, \base
    \op $v23, \at2, \base
    .else
    \op $v24, \at, \base
    \op $v25, \at2, \base
    .endif
.endm

    .globl _start
_start:
    vxor $v00, $v00, $v00
    lw head, VP_GATHER(zero)
    sw zero, VP_GATHER(zero)    # rsp_vdp.S goes on from here the next time
    sw zero, VP_NSTRIP(zero)
    li t1, GA_HEAD
    li t2, G_LINES-1
    COPY_IN t1, head, t2
    WAIT_IDLE t0
    lw t3, GA_HEAD+G_ROWS(zero)
    li t1, GA_NT
    li t2, 255
    COPY_IN t1, t3, t2
    WAIT_IDLE t0
    # where the rows of the two planes lie
    lw t9, GA_HEAD+G_SHIFT(zero)
    addiu t8, t9, -5            # that is part of a row's name
    addiu t9, 1
    li ptab, 0
    li plane, 0
1:  li t1, 0                    # row
2:  lhu t2, GA_HEAD+G_NTS(plane)
    sllv t3, t1, t9
    addu t2, t3
    andi t2, 0xffff
    or t2, t8
    mtc2 t2, $v01.e0
    li t4, 0
3:  lqv $v02, GA_NT, t4
    addiu t4, 16
    veq $v02, $v02, $v01.e0
    cfc2 t3, COP2_CTRL_VCC
    andi t3, 0xff
    bnez t3, 4f
    andi t0, t4, 0xff
    bnez t0, 3b
    nop
    li t3, 1                    # (it is always there)
4:  addiu t4, -16
    srl t4, 1
5:  andi t0, t3, 1
    bnez t0, 6f
    srl t3, 1
    b 5b
    addiu t4, 1
6:  sll t3, t4, 13              # x 7168
    sll t4, 10
    subu t3, t4
    lw t0, GA_HEAD+G_ARENA(zero)
    addu t3, t0
    sll t0, t1, 2
    addu t0, ptab
    sw t3, GA_ROWS(t0)
    lw t0, GA_HEAD+G_DOWN(zero)
    bne t1, t0, 2b
    addiu t1, 1
    addiu plane, 2
    beqz ptab, 1b
    li ptab, 128
    # numbers for all lines
    lw t0, GA_HEAD+G_DOWN(zero)
    sll t0, 2
    mtc2 t0, $v03.e0            # row x 4
    li t0, 7
    mtc2 t0, $v03.e1
    li t0, 896
    mtc2 t0, $v03.e2
    li t0, 0x8000
    mtc2 t0, $v03.e3
    lw wide, GA_HEAD+G_ACROSS(zero)
    lw height, GA_HEAD+G_HEIGHT(zero)
    lw target, GA_HEAD+G_LAYER(zero)
    addiu source, head, G_LINES
    li key, -1
    li buf, GA_PIECES
    li outlen, 0
    li lineno, 0
eight:
    li linep, GA_LINES
    li t1, 127
    WAIT_FULL t0
    COPY_IN linep, source, t1
    WAIT_IDLE t0
    addiu source, 128
line:
    lbu t7, 8(linep)            # flags
    andi t1, t7, F_ON|F_COLS
    xori t1, F_ON|F_COLS
    bnez t1, line_next
    li both, 0
    lhu t2, 14(linep)
    sll t2, 2
    andi t1, t7, F_H40
    or t2, t1
    bne t2, key, heights
    # the next one too?
    andi t0, linep, 0x70
    xori t0, 0x70
    beqz t0, pieces
    addiu t1, lineno, 1
    beq t1, height, pieces
    lbu t1, 24(linep)
    lhu t3, 30(linep)
    andi t0, t1, F_H40
    sll t3, 2
    or t3, t0
    bne t3, key, pieces
    andi t1, F_ON|F_COLS
    xori t1, F_ON|F_COLS
    bnez t1, pieces
    nop
    li both, 1
pieces:
    mtc2 lineno, $v04.e0
    li plane, 0
    li ptab, 0
    move t9, target
a_plane:
    mtc2 ptab, $v04.e1
    lqv $v05, GA_HIGH+0x00, ptab
    lqv $v06, GA_HIGH+0x10, ptab
    lqv $v07, GA_HIGH+0x20, ptab
    vaddc $v05, $v05, $v04.e0   # the line of the plane
    addu t0, linep, plane
    vaddc $v06, $v06, $v04.e0
    lhu t6, 0(t0)               # sideways
    vaddc $v07, $v07, $v04.e0
    sll t1, both, 4
    vmudl $v08, $v05, $v03.e3
    addu t0, t1
    vmudl $v09, $v06, $v03.e3
    lhu t1, 0(t0)               # (and the line after it)
    vmudl $v10, $v07, $v03.e3
    addiu t6, 15
    vand $v05, $v05, $v03.e1
    andi t6, 0xfff0
    vand $v06, $v06, $v03.e1
    addiu t6, -16               # the first column begins there
    vand $v07, $v07, $v03.e1
    and t6, wide                # (a row's first 384 pixels stand behind it again)
    vand $v08, $v08, $v03.e0
    addiu t1, 15
    vand $v09, $v09, $v03.e0
    andi t1, 0xfff0
    vand $v10, $v10, $v03.e0
    addiu t1, -16
    vor $v08, $v08, $v04.e1
    and t1, wide
    vor $v09, $v09, $v04.e1
    subu a2, t1, t6             # so much further to the right
    vor $v10, $v10, $v04.e1
    move a3, t1
    veq $v11, $v05, $v03.e1     # the last line of a row
    cfc2 t8, COP2_CTRL_VCC
    veq $v11, $v06, $v03.e1
    cfc2 v0, COP2_CTRL_VCC
    veq $v11, $v07, $v03.e1
    cfc2 v1, COP2_CTRL_VCC
    vmudn $v05, $v05, $v03.e2
    sqv $v08, GA_ROW+0x00, zero
    vmudn $v06, $v06, $v03.e2
    sqv $v09, GA_ROW+0x10, zero
    vmudn $v07, $v07, $v03.e2
    sqv $v10, GA_ROW+0x20, zero
    andi t8, 0xff
    andi v0, 0xff
    sll v0, 8
    or t8, v0
    andi v1, 0x1f
    sll v1, 16
    or t8, v1
    sqv $v05, GA_SUB+0x00, zero
    sqv $v06, GA_SUB+0x10, zero
    sqv $v07, GA_SUB+0x20, zero
    addiu t5, a2, 896-16
    sll t5, 20
    ori t5, 1<<12|15
    move t4, buf
    li t1, 0
piece:                          # t1: column x 2
    lhu t2, GA_ROW(t1)
    lhu t3, GA_SUB(t1)
    addiu t1, 2
    lw t2, GA_ROWS(t2)
    addu t3, t6
    addiu t6, 16
    addu t2, t3
    WAIT_FULL t0
    mtc0 t4, COP0_DMA_SPADDR
    mtc0 t2, COP0_DMA_RAMADDR
    mtc0 t5, COP0_DMA_READ
    slti t0, t1, 42
    bnez t0, piece
    addiu t4, 32
    beqz both, 3f
    addiu t4, buf, 16
    # the next line of columns that go on in another row
    lw v0, GA_HEAD+G_DOWN(zero)
    sll v0, 2
    beqz t8, 3f
    li t1, 0
1:  andi t0, t8, 1
    beqz t0, 2f
    srl t8, 1
    lhu t2, GA_ROW(t1)
    subu t2, ptab
    addiu t2, 4
    and t2, v0
    addu t2, ptab
    lw t2, GA_ROWS(t2)
    addu t2, a3
    li t3, 15
    WAIT_FULL t0
    COPY_IN t4, t2, t3
2:  addiu t1, 2
    addiu a3, 16
    bnez t8, 1b
    addiu t4, 32
3:  jal order                   # the plane before this one
    xori buf, GA_PIECES^GA_PIECES2
    move out, t9
    li outlen, 351
    beqz both, 4f
    lui t0, LAYER_B>>16
    li outlen, 703
4:  ori t0, LAYER_B&0xffff
    addu t9, t0
    li plane, 2
    beqz ptab, a_plane
    li ptab, 128
line_next:
    sll t0, both, 4
    addu linep, t0
    sll t0, both, 8             # x 352
    addu target, t0
    sll t0, both, 6
    addu target, t0
    sll t0, both, 5
    addu target, t0
    addu lineno, both
    addiu lineno, 1
    beq lineno, height, done
    addiu target, 352
    addiu linep, 16
    andi t0, linep, 0x7f
    bnez t0, line
    nop
    b eight
    nop

# The pieces in buf, two after each other for one column, to two lines; and out with these. They are all there,
# for two more have been asked for since. So has the last line gone that lay where these two are made.
order:
    beqz outlen, 2f
    move t1, buf
    li t2, GA_LINE
    .set k, 0
    .rept 3
    .irp n, 0, 1, 2, 3, 4, 5, 6
    PIECE lqv, \n, t1, 32*(k+\n), 32*(k+\n)+16
    .endr
    .irp n, 0, 1, 2, 3, 4, 5, 6
    PIECE sqv, \n, t2, 16*(k+\n), 16*(k+\n)+352
    .endr
    .set k, k+7
    .endr
    WAIT_FULL t0
    COPY_OUT t2, out, outlen
2:  jr ra
    nop

# The heights of both planes' columns for the lines from here on
heights:
    move key, t2
    lhu t1, 14(linep)
    sll t2, t1, 6               # x 80
    sll t1, 4
    addu t2, t1
    addu t2, head
    addiu t2, G_COLS
    li t1, GA_COLS
    li t3, 79
    WAIT_FULL t0
    COPY_IN t1, t2, t3
    WAIT_IDLE t0
    andi t1, key, F_H40
    lhu t3, GA_COLS+76(zero)    # left of the first whole column
    lhu t0, GA_COLS+78(zero)
    bnez t1, 1f
    and t3, t0
    li t3, 0
1:  sh t3, GA_HIGH(zero)
    sh t3, GA_HIGH+128(zero)
    .set k, 0
    .rept 10
    lw t0, GA_COLS+8*k(zero)
    lw t1, GA_COLS+8*k+4(zero)
    srl t2, t0, 16
    sh t2, GA_HIGH+4*k+2(zero)
    sh t0, GA_HIGH+4*k+2+128(zero)
    srl t2, t1, 16
    sh t2, GA_HIGH+4*k+4(zero)
    sh t1, GA_HIGH+4*k+4+128(zero)
    .set k, k+1
    .endr
    b line
    nop

done:
    WAIT_IDLE t0
    jal order
    xori buf, GA_PIECES^GA_PIECES2
    WAIT_IDLE t0
    lw s0, VP_VDP(zero)
    li t3, 0xFE0-1
    j load
    li t2, 0x1000
    .org 0xFE0
load:                           # as in rsp_plan.S
    COPY_IN t2, s0, t3
    WAIT_IDLE t0
    j _start
    nop

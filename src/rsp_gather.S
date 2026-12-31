############################################################
# Puts together the lines of planes that scroll by columns, when they are so different sideways from line to line that strips
# (rsp_cols.S) would hold little more than one line each. Runs when rsp_vdp.S has unpacked the rows, and loads that again for the
# rest. Each line of a plane is up to 21 pieces of 16 pixels out of those rows. RSP DMAs run in the order they were asked for: so
# nothing has to be waited for, one line of memory is enough.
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
#define runp    k1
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
    lhu t2, 14(linep)
    sll t2, 2
    andi t1, t7, F_H40
    or t2, t1
    bne t2, key, heights
    nop
pieces:
    mtc2 lineno, $v04.e0
    li plane, 0
    li ptab, 0
    li runp, GA_RUNS
    move t9, target
a_plane:
    lqv $v05, GA_HIGH+0x00, ptab
    lqv $v06, GA_HIGH+0x10, ptab
    lqv $v07, GA_HIGH+0x20, ptab
    vaddc $v05, $v05, $v04.e0   # the line of the plane
    vaddc $v06, $v06, $v04.e0
    vaddc $v07, $v07, $v04.e0
    vmudl $v08, $v05, $v03.e3
    vmudl $v09, $v06, $v03.e3
    vmudl $v10, $v07, $v03.e3
    vand $v05, $v05, $v03.e1
    vand $v06, $v06, $v03.e1
    vand $v07, $v07, $v03.e1
    vand $v08, $v08, $v03.e0
    vand $v09, $v09, $v03.e0
    vand $v10, $v10, $v03.e0
    vmudn $v05, $v05, $v03.e2
    vmudn $v06, $v06, $v03.e2
    vmudn $v07, $v07, $v03.e2
    sqv $v08, GA_ROW+0x00, zero
    sqv $v09, GA_ROW+0x10, zero
    sqv $v10, GA_ROW+0x20, zero
    sqv $v05, GA_SUB+0x00, zero
    sqv $v06, GA_SUB+0x10, zero
    sqv $v07, GA_SUB+0x20, zero
    addu t0, linep, plane
    lhu t6, 0(t0)               # sideways
    addiu t6, 15
    andi t6, 0xfff0
    addiu t6, -16               # the first column begins there
    and t6, wide                # (a row's first 384 pixels stand behind it again)
    lbu t1, 0(runp)
piece:                          # t1: column x 2
    lbu t5, 1(runp)             # bytes - 1
    lhu t2, GA_ROW(t1)
    lhu t3, GA_SUB(t1)
    addu t2, ptab
    lw t2, GA_ROWS(t2)
    sll t4, t1, 3
    addu t3, t6
    addu t3, t4
    addu t2, t3
    addiu t4, GA_LINE
    WAIT_FULL t0
    COPY_IN t4, t2, t5
    addiu runp, 2
    lbu t1, 0(runp)
    xori t0, t1, 0xff
    bnez t0, piece
    nop
    WAIT_FULL t0
    li t4, GA_LINE
    li t5, 351
    mtc0 t4, COP0_DMA_SPADDR
    mtc0 t9, COP0_DMA_RAMADDR
    mtc0 t5, COP0_DMA_WRITE
    lui t0, LAYER_B>>16
    ori t0, LAYER_B&0xffff
    addu t9, t0
    li runp, GA_RUNS+48
    li plane, 2
    beqz ptab, a_plane
    li ptab, 128
line_next:
    addiu lineno, 1
    beq lineno, height, done
    addiu target, 352
    addiu linep, 16
    andi t0, linep, 0x7f
    bnez t0, line
    nop
    b eight
    nop

# The heights of both planes' columns for the lines from here on, and which columns that follow each other have the same: a run is
# the first one x 2 and the bytes of a line - 1, 0xff ends them.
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
    li plane, 0
    li ptab, 0
    li runp, GA_RUNS
1:  lhu t3, GA_COLS+76(zero)    # left of the first whole column
    lhu t0, GA_COLS+78(zero)
    andi t1, key, F_H40
    bnez t1, 2f
    and t3, t0
    li t3, 0
2:  sh t3, GA_HIGH(ptab)
    li t1, 2                    # column x 2
    sb zero, 0(runp)
    li t5, 15
3:  sll t0, t1, 1
    addu t0, plane
    lhu t2, GA_COLS-4(t0)
    addu t0, t1, ptab
    sh t2, GA_HIGH(t0)
    beq t2, t3, 4f
    move t3, t2
    sb t5, 1(runp)
    addiu runp, 2
    sb t1, 0(runp)
    li t5, -1
4:  addiu t5, 16
    addiu t1, 2
    andi t0, t5, 0x100          # (16 at most, that is what fits a byte)
    beqz t0, 5f
    nop
    li t0, 255
    sb t0, 1(runp)
    addiu runp, 2
    addiu t0, t1, -2
    sb t0, 0(runp)
    li t5, 15
5:  slti t0, t1, 42
    bnez t0, 3b
    nop
    sb t5, 1(runp)
    li t0, 0xff
    sb t0, 2(runp)
    li runp, GA_RUNS+48
    li plane, 2
    beqz ptab, 1b
    li ptab, 128
    b pieces
    nop

done:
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

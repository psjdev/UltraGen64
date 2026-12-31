############################################################
# Runs before rsp_plan.S, and loads it, when lines of the picture scroll by columns: each pair of cells has its own height.
#   It copies the lines (md.h, line_t), as that program does it otherwise. A line whose columns all stand at the same height
#   becomes one that doesn't scroll by columns. Of the others, those that follow each other and show the same cells get a layer
#   of their own, columns of equal height side by side in one strip; such a line gets the place of its first pixel there instead
#   of its scrolling. First all of plane A, then of plane B, from the bottom to the top: so the layers can be stacked down from the
#   end of the memory, and the rows of the name tables get what is left.
############################################################
#include <rsp.inc>
#include "vdpr.h"
    .set noat

    .data
    .org PDATA
    .space PPARAMS
    .align 3

    .text
#define PITCH 352           /* bytes a line of a layer */
#define F_ON   1            /* LF_ */
#define F_H40  2
#define F_COLS 8

#define linep   s0          /* in CL_LINES */
#define lineno  s1
#define plane   s2          /* 0 for plane A and 2 for B */
#define source  s3          /* where the lines come from and go to */
#define target  s4
#define layer   s5          /* the next layer ends before this */
#define outp    s6          /* in CL_OUT, and where that goes */
#define outr    s7
#define height  t8
#define idx     t9          /* the heights that CL_NEW has */
#define uneven  k0          /* they aren't all the same; that of the first one, and of the one cut off at the left edge */
#define v0height k1
#define edge    gp
#define start   fp          /* the layer in work: its last line, or -1; plane layout, flags, heights, first column of its lines */
#define gset    a0
#define gflags  a1
#define gidx    a2
#define gcol    a3
#define some    v1          /* pixels that its lines are moved by sideways, all of them or'ed */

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

    .globl _start
_start:
    vxor $v00, $v00, $v00
    veq $v02, $v00, $v00        # (clears what is left in VCO)
    lw height, P_HEIGHT(zero)
    lw layer, P_LAYEND(zero)
    lw outr, P_STRIPS(zero)
    li outp, CL_OUT
    li plane, 0
    lw source, P_LINES(zero)
pass:
    lw target, P_LCOPY(zero)
    addiu lineno, height, -1
    andi t0, lineno, 0xf8       # the last 8
    sll t0, 4
    addu source, t0
    addu target, t0
    andi linep, lineno, 7
    sll linep, 4                # (CL_LINES is 0)
    li idx, -1
    li start, -1
eight:
    li t0, CL_LINES
    li t1, 127
    COPY_IN t0, source, t1
    WAIT_IDLE t0
line:
    lbu t7, 8(linep)            # flags
    andi t1, t7, F_ON|F_COLS
    xori t1, F_ON|F_COLS
    bnez t1, none
    lbu t3, 12(linep)
    bnez plane, 1f              # nothing of plane A shows on a line full of window
    lbu t4, 10(linep)
    bnez t4, 1f
    andi t5, t7, F_H40
    sll t5, 2
    addiu t5, 32
    lbu t4, 11(linep)
    slt t4, t4, t5
    beqz t4, none
    nop
1:  sll t4, t3, 3               # x 12
    sll t3, 2
    addu t3, t4
    addiu t3, P_SETS
    lhu t2, 14(linep)
    beq t2, idx, 3f
    move idx, t2
    # other heights: this plane's
    sll t4, t2, 6               # x 80
    sll t5, t2, 4
    addu t4, t5
    lw t5, P_COLS(zero)
    addu t4, t5
    li t5, CL_COLS
    li t1, 79
    COPY_IN t5, t4, t1
    WAIT_IDLE t0
    addu t5, plane              # (B's come 2 bytes behind A's)
    li t4, 0
    lhu v0height, 0(t5)
    li uneven, 0
2:  lhu t6, 0(t5)
    addiu t5, 4
    xor t1, t6, v0height
    or uneven, t1
    sh t6, CL_NEW+2(t4)
    addiu t4, 2
    slti t1, t4, 40
    bnez t1, 2b
    nop
    lhu t4, CL_COLS+76(zero)
    lhu edge, CL_COLS+78(zero)
    and edge, t4
3:  andi t4, t7, F_H40
    bnez t4, 1f
    move t4, edge
    li t4, 0                    # what a row begins with left of the first column
1:  sh t4, CL_NEW(zero)
    addu t5, linep, plane
    lhu t6, 0(t5)               # sideways
    bnez uneven, columns
    andi t1, t6, 15
    beqz t1, 1f
    addu t1, v0height, lineno
    bne t4, v0height, columns
    nop
1:  bltz start, 1f              # all the same: as if it were the whole plane's
    sh t1, 4(t5)
    jal layer_done
    nop
1:  b next
    nop
none:
    bltz start, next
    nop
    jal layer_done
    nop
    b next
    nop

columns:                        # t2: which heights, t3: layout, t6: sideways, t7: flags
    addiu t4, t6, 15
    srl t4, 4
    lhu t1, 8(t3)               # cells across - 1
    srl t1, 1
    and t4, t1                  # the first whole column
    andi t7, F_ON|F_H40|F_COLS
    bltz start, 2f
    nop
    bne t4, gcol, 1f
    nop
    bne t3, gset, 1f
    nop
    bne t7, gflags, 1f
    nop
    beq t2, gidx, 3f
    li t1, CL_NEW
    lqv $v02, 0x00, t1          # other ones, but the same heights?
    lqv $v03, 0x10, t1
    lqv $v04, 0x20, t1
    lqv $v05, CL_HAVE-CL_NEW+0x00, t1
    lqv $v06, CL_HAVE-CL_NEW+0x10, t1
    lqv $v07, CL_HAVE-CL_NEW+0x20, t1
    vxor $v02, $v02, $v05
    vxor $v03, $v03, $v06
    vxor $v04, $v04, $v07
    vor $v02, $v02, $v03
    vor $v02, $v02, $v04
    vne $v02, $v02, $v00
    cfc2 t1, COP2_CTRL_VCC
    andi t1, 0xff
    beqz t1, 3f
    move gidx, t2
1:  sw t2, CL_SAVE+0(zero)
    sw t3, CL_SAVE+4(zero)
    sw t4, CL_SAVE+8(zero)
    jal layer_done
    sw t7, CL_SAVE+12(zero)
    lw t2, CL_SAVE+0(zero)
    lw t3, CL_SAVE+4(zero)
    lw t4, CL_SAVE+8(zero)
    lw t7, CL_SAVE+12(zero)
2:  li t1, CL_NEW               # a new layer
    lqv $v02, 0x00, t1
    lqv $v03, 0x10, t1
    lqv $v04, 0x20, t1
    sqv $v02, CL_HAVE-CL_NEW+0x00, t1
    sqv $v03, CL_HAVE-CL_NEW+0x10, t1
    sqv $v04, CL_HAVE-CL_NEW+0x20, t1
    move start, lineno
    move gidx, t2
    move gset, t3
    move gcol, t4
    move gflags, t7
    li some, 0
3:  addu t5, linep, plane
    lhu t6, 0(t5)
    subu t6, zero, t6
    andi t6, 15
    or some, t6
    subu t1, start, lineno      # 9 + so many lines before the end, 16 - t6 to the right
    addiu t1, 9
    sll t2, t1, 8               # x 352
    sll t3, t1, 6
    addu t2, t3
    sll t3, t1, 5
    addu t2, t3
    subu t2, layer, t2
    addiu t2, 16
    subu t2, t6
    srl t3, t2, 16
    sh t3, 0(t5)
    sh t2, 4(t5)
    lbu t7, 8(linep)
    li t1, LINE_AT_A
    sllv t1, t1, plane          # LINE_AT_B is 4 times that
    or t7, t1
    sb t7, 8(linep)
next:
    beqz plane, 1f
    lbu t7, 8(linep)
    andi t7, 0xff^F_COLS
    sb t7, 8(linep)
1:  addiu linep, -16
    bgez linep, line
    addiu lineno, -1
    jal lines_out
    addiu source, -128
    addiu target, -128
    bgez lineno, eight
    li linep, 7*16
    bltz start, 1f
    nop
    jal layer_done
    nop
1:  lw source, P_LCOPY(zero)
    beqz plane, pass
    li plane, 2
    # what is left of the list
    andi t1, outp, 0x7f
    beqz t1, 1f
    subu outp, t1
    addiu t0, t1, -1
    COPY_OUT outp, outr, t0
    addu outr, t1
1:  lw t0, P_STRIPS(zero)
    subu t0, outr, t0
    srl t0, 4
    sw t0, P_NCOLS(zero)
    sw zero, P_LINES(zero)
    # so many rows have room before the layers, and one more
    lw t1, P_WHAT(zero)
    andi t1, PLAN_WIDE
    beqz t1, 1f
    li t2, 896*8
    li t2, 1408*8
1:  lw t3, P_ARENA(zero)
    lw t4, P_MOST(zero)
    addu t3, t2
    li t1, 0
2:  addu t3, t2
    sltu t0, layer, t3
    bnez t0, 1f
    nop
    bne t1, t4, 2b
    addiu t1, 1
    addiu t1, -1
1:  sw t1, P_MOST(zero)
    WAIT_IDLE t0
    lw s0, P_PCODE(zero)
    li t3, 0xFE0-1
    j load
    li t2, 0x1000

lines_out:
    li t0, CL_LINES
    li t1, 127
    COPY_OUT t0, target, t1
    WAIT_IDLE t0
    jr ra
    nop

# The layer begins below line lineno: lists its strips. Uses t0-t7, v0.
#define ccol   t7           /* column, from 0 */
#define row    t6
#define rowend t5
#define dst    t4
#define ncells v0
layer_done:
    subu t0, start, lineno
    addiu t0, 16
    sll t1, t0, 8               # x 352
    sll t2, t0, 6
    addu t1, t2
    sll t2, t0, 5
    addu t1, t2
    subu t1, layer, t1
    lw t2, P_LAYERS(zero)
    sltu t2, t1, t2
    bnez t2, no_room                 # no room: draw.c has looked that this can't be
    sw t1, CL_NEXT(zero)
    sw ra, CL_RA(zero)
    sltu t0, zero, some
    xori ccol, t0, 1
run:
    andi t0, gflags, F_H40
    sll t0, 1
    addiu t0, 16                # columns: 16 or 20
    slt t0, t0, ccol
    bnez t0, runs_done
    sll t1, ccol, 1
    lhu t2, CL_HAVE(t1)         # its height
    li ncells, 0
1:  addiu ncells, 2             # and how many have the same
    addiu t1, 2
    srl t3, t1, 1
    andi t0, gflags, F_H40
    sll t0, 1
    addiu t0, 16
    slt t0, t0, t3
    bnez t0, 1f
    lhu t3, CL_HAVE(t1)
    beq t3, t2, 1b
    nop
1:  addu t0, lineno, t2
    addiu t0, 1
    srl row, t0, 3
    addu t0, start, t2
    srl rowend, t0, 3
    # its first line, from the layer's end: 9 + last line - (row * 8 - height)
    addiu t0, 9
    sll t1, row, 3
    subu t0, t1
    sll t1, t0, 8
    sll t3, t0, 6
    addu t1, t3
    sll t3, t0, 5
    addu t1, t3
    subu dst, layer, t1
    sll t1, ccol, 4
    addu dst, t1
rows:
    lhu t0, 10(gset)            # cells down - 1
    and t0, row
    lbu t1, 6(gset)
    addiu t1, 1
    sllv t0, t0, t1
    addu t1, gset, plane
    lhu t1, 0(t1)               # the name table
    addu t0, t1
    andi t0, 0xffff
    lhu t1, 8(gset)             # cells across - 1
    sll t1, 1
    addiu t1, 1
    addu t2, gcol, ccol
    addiu t2, -1
    sll t2, 2
    and t2, t1                  # the first cell
    li t3, 2
    bne ncells, t3, 1f
    nop
    andi t3, t2, 0xf8           # one column alone: only 8 bytes of the row
    addu t0, t3
    andi t2, 7
    li t1, 7
1:  sw dst, 0(outp)
    sh t0, 4(outp)
    sh t1, 6(outp)
    sh t2, 8(outp)
    sb zero, 10(outp)
    sb ncells, 11(outp)
    sll t0, ncells, 3
    sh t0, 14(outp)
    subu t0, zero, t0
    addiu t0, PITCH
    sh t0, 12(outp)
    addiu outp, 16
    andi t0, outp, 0x7f
    bnez t0, 2f
    addiu t1, outp, -128
    WAIT_IDLE t0                # (then the other 8 are gone for sure)
    li t0, 127
    COPY_OUT t1, outr, t0
    addiu outr, 128
2:  andi outp, CL_OUT|0xff
    addiu row, 1
    slt t0, rowend, row
    beqz t0, rows
    addiu dst, PITCH*8
    srl t0, ncells, 1
    b run
    addu ccol, t0
runs_done:
    lw layer, CL_NEXT(zero)
    lw ra, CL_RA(zero)
no_room:
    jr ra
    li start, -1

    .org 0xFE0
load:                           # as in rsp_plan.S, whose code is written over this
    COPY_IN t2, s0, t3
    WAIT_IDLE t0
    j _start
    nop

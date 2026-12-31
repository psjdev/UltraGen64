############################################################
# Runs between the first and the second half of rsp_plan.S, and loads that again, when lines of the picture scroll by columns:
# each pair of cells has its own height. Reads only copies, the CPU goes on writing meanwhile.
#   It changes the copy of the lines (md.h, line_t). A line whose columns all stand at the same height
#   becomes one that doesn't scroll by columns. The others get a line each in a layer, and the place of their first pixel there
#   instead of their scrolling. What a column shows on lines that follow each other, as long as its height stays the same, is
#   listed as strips of 8 lines, of which the first and the last may be cut; neighbours that are alike go together. There are two
#   layers, for pictures that have every other line at a very different place sideways: a line goes on in the one that has its
#   columns, or takes the one that the line before didn't use.
#   Where the lines are so different sideways that this gives strips of a line or two, rsp_gather.S does it instead, later on: then
# each line gets one of its own in a layer (gather).
#   First all of plane A, then of plane B, from the bottom to the top: so the layers can be put down from the end of the memory,
#   and the rows of the name tables get what is left.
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
#define layer   s5          /* where the last layer begins */
#define outp    s6          /* in CL_OUT, and where that goes */
#define outr    s7
#define idx     t8          /* the heights that CL_NEW has */
#define uneven  k0          /* they aren't all the same; that of the first one, and of the one cut off at the left edge */
#define v0height k1
#define edge    gp
#define base    fp          /* the layer in work: where line 0 has its place in it, or 0 */
#define used    t9          /* the line that used it last */
#define gset    a0          /* those lines' plane layout (0: none yet), flags, heights, first column */
#define gflags  a1
#define gidx    a2
#define gcol    a3
#define every   $1          /* see all_done */
#define some    v1          /* pixels that lines were moved by sideways since the left edge got its height, all of them or'ed */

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
    lw layer, P_LAYEND(zero)
    lw outr, P_STRIPS(zero)
    li outp, CL_OUT
    lw t9, P_GATHER(zero)
    li plane, 0
    bnez t9, gather
    lw source, P_LINES(zero)
pass:
    lw target, P_LCOPY(zero)
    lw lineno, P_HEIGHT(zero)
    addiu lineno, -1
    andi t0, lineno, 0xf8       # the last 8
    sll t0, 4
    addu source, t0
    addu target, t0
    andi linep, lineno, 7
    sll linep, 4                # (CL_LINES is 0)
    li idx, -1
    li base, 0
    li gset, 0
    sw zero, CL_OTHER+0(zero)
    sw zero, CL_OTHER+4(zero)
eight:
    li t0, CL_LINES
    li t1, 127
    COPY_IN t0, source, t1
    WAIT_IDLE t0
line:
    lbu t7, 8(linep)            # flags
    andi t1, t7, F_ON|F_COLS
    xori t1, F_ON|F_COLS
    bnez t1, next
    lbu t3, 12(linep)
    bnez plane, 1f              # nothing of plane A shows on a line full of window
    lbu t4, 10(linep)
    bnez t4, 1f
    andi t5, t7, F_H40
    sll t5, 2
    addiu t5, 32
    lbu t4, 11(linep)
    slt t4, t4, t5
    beqz t4, next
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
1:  b next                      # all the same: as if it were the whole plane's
    sh t1, 4(t5)

columns:                        # t2: which heights, t3: layout, t6: sideways, t7: flags
    addiu t4, t6, 15
    srl t4, 4
    lhu t1, 8(t3)               # cells across - 1
    srl t1, 1
    and t4, t1                  # the first whole column
    andi t7, F_ON|F_H40|F_COLS
    jal fits
    nop
    bnez t0, 1f
    nop
    jal swap                    # with the other layer?
    nop
    jal fits
    nop
    bnez t0, 1f
    nop
    beqz gset, 2f               # no: a new start in that one
    sw t2, CL_SAVE+0(zero)
    sw t3, CL_SAVE+4(zero)
    sw t4, CL_SAVE+8(zero)
    jal all_done
    sw t7, CL_SAVE+12(zero)
    lw t2, CL_SAVE+0(zero)
    lw t3, CL_SAVE+4(zero)
    lw t4, CL_SAVE+8(zero)
    lw t7, CL_SAVE+12(zero)
2:  li t1, CL_NEW
    lqv $v02, 0x00, t1
    lqv $v03, 0x10, t1
    lqv $v04, 0x20, t1
    sqv $v02, CL_HAVE-CL_NEW+0x00, t1
    sqv $v03, CL_HAVE-CL_NEW+0x10, t1
    sqv $v04, CL_HAVE-CL_NEW+0x20, t1
    mtc2 lineno, $v05.e0
    vor $v05, $v00, $v05.e0
    sqv $v05, CL_FROM-CL_NEW+0x00, t1
    sqv $v05, CL_FROM-CL_NEW+0x10, t1
    sqv $v05, CL_FROM-CL_NEW+0x20, t1
    move gidx, t2
    move gset, t3
    move gcol, t4
    move gflags, t7
    li some, 0
    bnez base, 3f
    addiu t0, lineno, 1         # room for this line and all above it
    jal times
    nop
    subu layer, t1
    b 3f
    move base, layer
1:  beq t2, gidx, 3f            # it goes on. Other heights?
    li t1, CL_NEW
    lqv $v02, 0x00, t1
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
    jal some_done
    li every, 0
3:  move used, lineno
    addu t5, linep, plane
    lhu t6, 0(t5)
    subu t6, zero, t6
    andi t6, 15
    or some, t6
    jal times
    move t0, lineno
    addu t2, base, t1
    addiu t2, 16                # 16 - t6 to the right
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
    jal all_done
    nop
    jal swap
    nop
    jal all_done
    nop
    lw source, P_LCOPY(zero)
    beqz plane, pass
    li plane, 2
lists_end:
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

# For rsp_gather.S: every line that scrolls by columns gets one of its own in a layer of each plane. t9: what that program gets
gather:
    li t1, CL_BUF
    li t2, G_LINES-1
    COPY_IN t1, t9, t2
    WAIT_IDLE t0
    lw target, P_LCOPY(zero)
    lw layer, CL_BUF+G_LAYER(zero)
    lw t8, CL_BUF+G_NCOLS(zero)
    move t7, layer              # this line's
    addiu t6, t9, G_LINES       # the copies
    li t5, 240/8
1:  li t0, CL_LINES
    li t1, 127
    COPY_IN t0, source, t1
    WAIT_IDLE t2
    COPY_OUT t0, t6, t1
    WAIT_IDLE t2
    li linep, CL_LINES
2:  lbu t4, 8(linep)
    andi t0, t4, F_COLS
    beqz t0, 3f
    andi t0, t4, F_ON
    beqz t0, 3f
    andi t4, 0xff^F_COLS
    lhu t1, 0(linep)
    lhu t2, 2(linep)
    subu t1, zero, t1
    andi t1, 15
    subu t1, t7, t1
    addiu t1, 16
    subu t2, zero, t2
    andi t2, 15
    subu t2, t7, t2
    li t3, LAYER_B+16
    addu t2, t3
    sh t1, 4(linep)
    srl t1, 16
    sh t1, 0(linep)
    sh t2, 6(linep)
    srl t2, 16
    sh t2, 2(linep)
    ori t4, LINE_AT_A|LINE_AT_B
3:  sb t4, 8(linep)
    addiu linep, 16
    andi t0, linep, 0x7f
    bnez t0, 2b
    addiu t7, PITCH
    li t0, CL_LINES
    li t1, 127
    COPY_OUT t0, target, t1
    WAIT_IDLE t2
    addiu source, 128
    addiu target, 128
    addiu t5, -1
    bnez t5, 1b
    addiu t6, 128
    # the heights, 8 lots at a time
    lw source, P_COLS(zero)
    li t0, CL_BUF
    li t1, 639
4:  COPY_IN t0, source, t1
    WAIT_IDLE t2
    COPY_OUT t0, t6, t1
    WAIT_IDLE t2
    addiu source, 640
    addiu t8, -8
    bgtz t8, 4b
    addiu t6, 640
    b lists_end
    nop

lines_out:
    li t0, CL_LINES
    li t1, 127
    COPY_OUT t0, target, t1
    WAIT_IDLE t0
    jr ra
    nop

# t1 = t0 lines. Uses v0.
times:
    sll t1, t0, 8               # x 352
    sll v0, t0, 6
    addu t1, v0
    sll v0, t0, 5
    jr ra
    addu t1, v0

# t0: can a line with the first column t4, the layout t3 and the flags t7 go on in the layer in work?
fits:
    subu t0, used, lineno       # (what lies between is drawn in vain)
    slti t0, t0, 16
    bne t4, gcol, 1f
    nop
    bne t3, gset, 1f
    nop
    beq t7, gflags, 2f
    nop
1:  li t0, 0
2:  jr ra
    nop

# Work goes on in the other layer. Uses t0, t1.
.macro SWAP r, at
    lw t0, CL_OTHER+\at(zero)
    sw \r, CL_OTHER+\at(zero)
    move \r, t0
.endm
swap:
    SWAP base, 0
    SWAP gset, 4
    SWAP gflags, 8
    SWAP gidx, 12
    SWAP gcol, 16
    SWAP some, 20
    SWAP used, 24
    li t1, CL_HAVE
1:  lqv $v02, 0x00, t1
    lqv $v03, CL_HAVE2-CL_HAVE, t1
    addiu t1, 16
    sqv $v03, -0x10, t1
    andi t0, t1, 0x3f
    xori t0, 0x30
    bnez t0, 1b
    sqv $v02, CL_HAVE2-CL_HAVE-0x10, t1
    andi t0, t1, 0x40           # and the same with CL_FROM
    bnez t0, 1b
    addiu t1, 0x10
    jr ra
    nop

# Lists what the columns show whose height is another one on line lineno than on those before it, or of all of them. Uses t0-t8, v0, k1.
#define ccol   t7           /* column, from 0 */
#define last   t2           /* its lines: from used to that */
#define row    t6
#define rowend t5
#define dst    t4
#define ncells v0
#define vert   k1
all_done:
    beqz gset, not_any
    li every, 1
some_done:
    sw ra, CL_RA(zero)
    sw v0height, CL_SAVE+16(zero)
    sw idx, CL_SAVE+24(zero)
    li ccol, 0
run:
    andi t0, gflags, F_H40
    sll t0, 1
    addiu t0, 16                # columns: 16 or 20
    slt t0, t0, ccol
    bnez t0, runs_done
    sll t1, ccol, 1
    lhu vert, CL_HAVE(t1)       # its height
    lhu t3, CL_NEW(t1)
    bnez every, 1f
    lhu last, CL_FROM(t1)
    beq t3, vert, run
    addiu ccol, 1
    addiu ccol, -1
1:  li ncells, 0
    bnez ccol, 2f
    sltu t0, zero, some         # the left edge: on none of its lines is anything of it seen
    li some, 0
    bnez t0, 2f
    nop
    sh t3, CL_HAVE(zero)
    sh lineno, CL_FROM(zero)
    b run
    li ccol, 1
2:  sh t3, CL_HAVE(t1)
    sh lineno, CL_FROM(t1)
    addiu ncells, 2             # and how many are like it
    addiu t1, 2
    srl t3, t1, 1
    andi t0, gflags, F_H40
    sll t0, 1
    addiu t0, 16
    slt t0, t0, t3
    bnez t0, 1f
    lhu t3, CL_HAVE(t1)
    lhu t0, CL_FROM(t1)
    bne t3, vert, 1f
    nop
    bne t0, last, 1f
    lhu t3, CL_NEW(t1)
    bnez every, 2b
    nop
    bne t3, vert, 2b
    nop
1:  addu t0, used, vert
    srl row, t0, 3
    addu t0, last, vert
    srl rowend, t0, 3
    sll t0, row, 3              # where its first line is on the screen, may be above used
    subu t0, vert
    sll t1, t0, 8               # x 352
    sll t3, t0, 6
    addu t1, t3
    sll t3, t0, 5
    addu t1, t3
    addu dst, base, t1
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
    addu t8, gcol, ccol
    addiu t8, -1
    sll t8, 2
    and t8, t1                  # the first cell
    li t3, 2
    bne ncells, t3, 1f
    nop
    andi t3, t8, 0xf8           # one column alone: only 8 bytes of the row
    addu t0, t3
    andi t8, 7
    li t1, 7
1:  sh t0, 4(outp)
    sh t1, 6(outp)
    sh t8, 8(outp)
    sb zero, 10(outp)
    sb ncells, 11(outp)
    sll t0, ncells, 3
    sh t0, 14(outp)
    subu t0, zero, t0
    addiu t0, PITCH
    sh t0, 12(outp)
    # which of its 8 lines
    sll t0, row, 3
    subu t0, vert
    # which part of the picture needs it, if it is drawn in two
    lw t8, P_TO(zero)
    slt t1, t0, t8
    slt t3, used, t8
    and t1, t3
    xori t1, 1
    sll t1, 15                  # STRIP_LOWER
    addiu t3, t0, 7
    slt t3, t3, t8
    slt t8, last, t8
    or t3, t8
    sll t3, 14                  # STRIP_UPPER
    or t1, t3
    lhu t3, 6(outp)
    or t3, t1
    sh t3, 6(outp)
    addiu t1, t0, 7
    subu t1, last               # so many too many at the end
    bgtz t1, 1f
    subu t3, used, t0           # and before
    li t1, 0
1:  blez t3, 1f
    move t8, dst
    addu t1, t3
    sll t0, t3, 8               # x 352
    addu t8, t0
    sll t0, t3, 6
    addu t8, t0
    sll t0, t3, 5
    addu t8, t0
    sw t8, 0(outp)
    sb t1, 0(outp)
    srl t0, ncells, 1           # x so many columns
    li t1, 0
2:  addiu t0, -1
    bnez t0, 2b
    addu t1, t3
    b 3f
    sb t1, 8(outp)
1:  sw t8, 0(outp)
    sb t1, 0(outp)
3:
    addiu outp, 16
    andi t0, outp, 0x7f
    bnez t0, 2f
    addiu t1, outp, -128
    WAIT_IDLE t0                # (then the other 8 are gone for sure)
    li t0, 127
    COPY_OUT t1, outr, t0
    lw t0, P_STRIPEND(zero)     # (more than there is room for: the rest isn't drawn)
    beq outr, t0, 2f
    nop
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
    lw v0height, CL_SAVE+16(zero)
    lw idx, CL_SAVE+24(zero)
    lw ra, CL_RA(zero)
    beqz every, 1f
    nop
not_any:
    li gset, 0
1:  jr ra
    nop

    .org 0xFE0
load:                           # as in rsp_plan.S, whose code is written over this
    COPY_IN t2, s0, t3
    WAIT_IDLE t0
    j _start
    nop

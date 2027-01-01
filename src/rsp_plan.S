############################################################
# What comes before the drawing (rsp_vdp.S), in a program of its own that loads that one at its end:
#   lines    a copy of the picture's lines (md.h, line_t), colour changes and heights of columns, since the next picture's are written over them
#   copy     brings the copy of the video memory up to date and notes which 32 bytes of it are new, then sets signal 0.
#            If lines scroll by columns, rsp_cols.S runs now and comes back to here
#   segs     finds where each line has its layers: which rows of the name tables it shows, unpacked (8 lines of 8-bit pixels each).
#            They are kept from picture to picture
#   strips   lists the pieces of these rows that are missing or not good any more
# Rows are pieces of 4 cells (32 cells: twice the same), with the first 48 cells again at the end, see draw.c.
############################################################
#include <rsp.inc>
#include "vdpr.h"
    .set noat

    .data
    .org PDATA
    .space PPARAMS
KEYS:   .space 16           /* for plane A, B and the window: the last row's name */
IDXS:   .space 16           /* and which it is */
RA1:    .long 0
RA2:    .long 0
SAVE:   .long 0
FLAGS:  .long 0             /* the last entry's */
WPIECE: .long 0             /* the window's last piece of a line */
    .align 4
    .align 3

    .text
#define vz    $v00
#define vkey  $v01
#define vinc  $v08          /* what a line has more than the one before if nothing but its height is different */
#define vnext $v09          /* such a line */
#define quick $1            /* the line before had no window */
#define PITCH 896           /* bytes a line: 64 cells and 48; with 128 cells: 1408 */

#define linep   s0          /* in PL_LINEB */
#define lineno  s1
#define outp    s2          /* in PL_OUTB */
#define outr    s3          /* and where that goes */
#define newhi   s4          /* KBs that changed */
#define newlo   s5
#define new32   s6          /* the same for pairs of them */
#define ata     s7
#define atb     k0
#define pitcha  k1
#define pitchb  gp
#define nexta   t8          /* vertical place that goes on from the line before */
#define nextb   t9
#define hsa     a0
#define hsb     a1
#define kind    a2          /* flags and plane layout of the line before */
#define setp    a3
#define atw     v1
#define sprr    fp

#define F_ON    0x100       /* LF_ in kind */
#define F_H40   0x200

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
    vxor vz, vz, vz
    veq $v02, vz, vz            # (clears what is left in VCO)
    lw t3, P_WHAT(zero)
    andi t0, t3, PLAN_COPIED    # back from rsp_cols.S
    bnez t0, copied
    andi t3, PLAN_COLS
# ---- lines ----
    li t9, 960-1                # (240 lines in 4 steps: what lies behind them is being written)
    lw s0, P_LINES(zero)
    li t1, 0
    beqz s0, 2f
    lw s1, P_LCOPY(zero)
    li t1, 4
2:  jal copies
    nop
    lw s0, P_CHANGES(zero)      # the same with the changes
    lw s1, P_CCOPY(zero)
    jal copies
    lw t1, P_NCOPY(zero)
    lw s0, P_COLS(zero)         # and the heights of the columns
    lw s1, P_HCOPY(zero)
    beqz t3, copy
    nop
    jal copies
    lw t1, P_NHCOPY(zero)
# ---- copy ----
copy:
    li t9, 1024-1
    lw s0, P_VRAM(zero)
    lw s1, P_COPY(zero)
    lw t1, P_DIRTY(zero)        # KBs 0-31, bit 31 first
    lw t2, P_MARK(zero)
    lw t5, P_CLEAN(zero)
    li s2, PL_BITS
    li new32, 0
    li s7, 1
    sll s7, 31                  # the pair's bit
    li v0, 0                    # the word in work: which changed
copy_kb:
    bgez t1, copy_same
    move t6, t5
    li t6, 1024
    li t7, PL_BUFA
    li t8, PL_BUFB
    WAIT_FULL t0
    COPY_IN t7, s0, t9
    WAIT_FULL t0
    COPY_IN t8, s1, t9
    li a0, PL_BUFA+1024
    li v1, 0
    WAIT_IDLE t0
1:  lqv $v02, 0x00, t7          # 32 bytes, new and old
    lqv $v03, 0x00, t8
    lqv $v04, 0x10, t7
    lqv $v05, 0x10, t8
    vxor $v02, $v02, $v03
    addiu t7, 32
    vxor $v04, $v04, $v05
    addiu t8, 32
    vor $v02, $v02, $v04
    sll v1, 1
    vne $v02, $v02, vz
    cfc2 t0, COP2_CTRL_VCC
    andi t0, 0xff
    sltu t0, zero, t0
    bne t7, a0, 1b
    or v1, t0
    beqz v1, copy_same
    li t7, PL_BUFA
    WAIT_FULL t0
    COPY_OUT t7, s1, t9
    b 2f
    nop
copy_same:
    li v1, 0
2:  bgez t2, 3f
    addu s0, t6
    li v1, -1
3:  sw v1, 0(s2)
    addiu s2, 4
    sltu t0, zero, v1
    sll v0, 1
    or v0, t0
    beqz v1, 4f
    addiu s1, 1024
    or new32, s7
4:  andi t0, s2, 4
    bnez t0, 5f
    sll t1, 1
    srl s7, 1
5:  andi t0, s2, 0x7f
    bnez t0, copy_kb
    sll t2, 1
    andi t0, s2, 0x80
    beqz t0, 6f
    move newlo, v0
    move newhi, v0
    lw t1, P_DIRTY+4(zero)
    lw t2, P_MARK+4(zero)
    b copy_kb
    li v0, 0
6:  WAIT_IDLE t0
    li t0, SP_WSTATUS_SET_SIG0
    mtc0 t0, COP0_SP_STATUS
    lw t0, P_WHAT(zero)
    andi t1, t0, PLAN_COLS
    beqz t1, planned
    xori t0, PLAN_COLS|PLAN_COPIED
    # the CPU can go on writing. Lines that scroll by columns come first, from the copies
    sw t0, P_WHAT(zero)
    sw newlo, PL_KEPT+0(zero)
    sw newhi, PL_KEPT+4(zero)
    sw new32, PL_KEPT+8(zero)
    lw t0, P_LCOPY(zero)
    sw t0, P_LINES(zero)
    lw t0, P_HCOPY(zero)
    sw t0, P_COLS(zero)
    lw s0, P_CCODE(zero)
    li t3, 0xFE0-1
    j load
    li t2, 0x1000
# t1 pieces of 960 bytes from s0 to s1. Uses t0, t2.
copies:
    beqz t1, 2f
    li t2, PL_BUFA
1:  WAIT_FULL t0
    COPY_IN t2, s0, t9
    WAIT_FULL t0
    COPY_OUT t2, s1, t9
    addiu s0, 960
    addiu s1, 960
    addiu t1, -1
    bnez t1, 1b
    xori t2, PL_BUFA^PL_BUFB
2:  jr ra
    nop
copied:
    lw newlo, PL_KEPT+0(zero)
    lw newhi, PL_KEPT+4(zero)
    lw new32, PL_KEPT+8(zero)
planned:
    # room for the drawing program's data; its parameters come behind it
    lw t0, P_WHAT(zero)
    andi t1, t0, PLAN_LISTS
    beqz t1, finish
    li outr, -1                 # (draw.c has counted)

# ---- segs ----
    andi t1, t0, PLAN_DROP
    bnez t1, drop
    li t2, PL_NT
    lw t1, P_ROWS(zero)
    li t3, PL_ROWS-1
    COPY_IN t2, t1, t3
    addiu t1, PL_ROWS
    li t2, PL_LAST
    li t3, PL_ROWS2-1
    WAIT_FULL t0
    COPY_IN t2, t1, t3
    b rows_here
    nop
drop:
    vnor $v02, vz, vz
1:  sqv $v02, 0x00, t2          # no names
    sqv $v02, 0x10, t2
    addiu t2, 32
    andi t0, t2, 0xff
    bnez t0, 1b
    nop
1:  sqv vz, 0x00, t2
    sqv vz, 0x10, t2
    addiu t2, 32
    slti t0, t2, PL_NEED
    bnez t0, 1b
    nop
    li t2, PL_LAST
1:  sqv vz, 0x00, t2
    addiu t2, 16
    slti t0, t2, PL_LAST+PL_ROWS2
    bnez t0, 1b
    nop
rows_here:
    WAIT_IDLE t0
    lw t0, P_NCOLS(zero)
    bltz t0, 1f
    lw t1, P_MOST(zero)
    sw t0, PL_NCOLS(zero)
    sw t1, PL_MOST(zero)
1:  lw t1, PL_MOST(zero)
    sw t1, P_MOST(zero)         # there may be less room for rows than in the last picture
    li t0, 0xffff
2:  sll t2, t1, 1
    sh t0, PL_NT(t2)
    slti t2, t1, 127
    bnez t2, 2b
    addiu t1, 1
    li t2, PL_NEED
1:  sqv vz, 0x00, t2
    sqv vz, 0x10, t2
    sqv vz, 0x20, t2
    sqv vz, 0x30, t2
    addiu t2, 64
    slti t0, t2, PL_BITS
    bnez t0, 1b
    nop
    # rsp_gather.S takes pieces from all over both planes: all of their rows
    lw t0, P_GATHER(zero)
    beqz t0, 3f
    li t2, 0
    li t6, 0
1:  li t1, 0
2:  lhu t4, P_SETS(t2)
    lbu t0, P_SETS+6(zero)
    addiu t3, t0, 1
    sllv t3, t1, t3
    addu t4, t3
    andi t4, 0xffff
    addiu t0, -5
    jal row
    or t4, t0
    andi t0, t4, 2              # (pieces, see there)
    bnez t0, 4f
    li t3, -1
    li t3, 0xffff
4:  sll t0, t6, 2
    sw t3, PL_NEED(t0)
    lhu t0, P_SETS+10(zero)
    bne t1, t0, 2b
    addiu t1, 1
    beqz t2, 1b
    li t2, 2
3:
    li t0, -1
    sw t0, %lo(KEYS)(zero)
    sw zero, %lo(IDXS)(zero)
    sw zero, %lo(IDXS+4)(zero)
    sw t0, %lo(KEYS+4)(zero)
    sw t0, %lo(KEYS+8)(zero)
    sw t0, %lo(WPIECE)(zero)
    li kind, 0
    li quick, 0
    li t0, 1
    vxor vinc, vinc, vinc
    mtc2 t0, vinc.e2
    mtc2 t0, vinc.e3
    li outp, PL_OUTB
    lw outr, P_SEGS(zero)
    lw lineno, P_FROM(zero)
    li linep, PL_LINEB
    lw t1, P_LCOPY(zero)
    sll t0, lineno, 4
    addu t1, t0
    sw t1, P_LCOPY(zero)
    lw sprr, P_SLAYER(zero)     # + SPITCH for each line
    sll t0, lineno, 8
    addu sprr, t0
    sll t0, lineno, 7
    addu sprr, t0
    li t3, 127
    WAIT_FULL t0
    COPY_IN linep, t1, t3
    li nexta, -1
    li nextb, -1
line:
    lw t0, P_TO(zero)
    beq lineno, t0, segs_done
    andi t0, linep, 0x7f
    bnez t0, 1f
    lw t1, P_LCOPY(zero)
    WAIT_IDLE t0                # these 8 are here; the next ones may come
    addiu t1, 128
    sw t1, P_LCOPY(zero)
    xori t2, linep, 0x80
    li t3, 127
    COPY_IN t2, t1, t3
1:  lqv $v02, 0x00, linep
    veq $v03, $v02, vnext
    vadd vnext, $v02, vinc
    beqz quick, 1f
    andi t1, lineno, 7
    beqz t1, 1f
    cfc2 t0, COP2_CTRL_VCC
    andi t0, 0xff
    xori t0, 0xff
    bnez t0, 1f
    andi t1, nexta, 7
    beqz t1, 1f
    andi t1, nextb, 7
    beqz t1, 1f
    addu t0, ata, pitcha        # most lines are only one further down
    addu t1, atb, pitchb
    move ata, t0
    move atb, t1
    addiu nexta, 1
    addiu nextb, 1
    lw t3, %lo(FLAGS)(zero)
    jal out
    li t2, 0
    b line_next
    nop
1:  lbu t6, 8(linep)            # flags
    lbu t7, 12(linep)           # layout
    li quick, 0
    andi t0, t6, F_ON>>8
    beqz t0, line_off
    sll t0, t6, 8
    or t0, t7
    beq t0, kind, 2f
    sll t1, t7, 3               # x 12
    move kind, t0
    sll t0, t7, 2
    addu t1, t0
    addiu setp, t1, P_SETS
    li nexta, -1
    li nextb, -1
    li t0, -1
    sw t0, %lo(WPIECE)(zero)
2:  # plane B
    lhu t1, 6(linep)
    lhu t0, 2(linep)
    andi t2, t6, LINE_AT_B
    beqz t2, 1f
    sll t0, 16
    or atb, t0, t1
    b 8f
    li nextb, -1
1:  srl t0, 16
    bne t1, nextb, slow_b
    andi t2, t1, 7
    beqz t2, slow_b
    nop
    beq t0, hsb, 3f
    addu atb, pitchb
    lhu t4, 8(setp)             # only moved sideways, maybe around the plane's end
    sll t4, 3
    ori t4, 7
    and t3, t0, t4
    and t4, hsb
    subu t4, t3, t4
    addu atb, t4
    xor t4, t0, hsb
    srl t4, 3
    beqz t4, 3f
    move hsb, t0
    move t0, t3
    jal needs
    li t2, 2
    b 3f
    nop
slow_b:
    li t2, 2
    addiu t3, nextb, -1         # where the line before was
    move t4, atb
    move t5, pitchb
    move v0, hsb
    jal place
    move hsb, t0
    move atb, t4
    move pitchb, t5
    lhu t1, 6(linep)
3:  addiu nextb, t1, 1
8:  # does the window cover all of the line? Then there is nothing of plane A
    lbu t4, 10(linep)
    lbu t5, 11(linep)
    bnez t4, 4f
    li t2, 32
    andi t0, kind, F_H40
    beqz t0, 5f
    nop
    li t2, 40
5:  slt t0, t5, t2
    bnez t0, 4f
    nop
    lw ata, P_ARENA(zero)
    b 6f
    li nexta, -1
4:  lhu t1, 4(linep)
    lhu t0, 0(linep)
    lbu t2, 8(linep)
    andi t2, LINE_AT_A
    beqz t2, 1f
    sll t0, 16
    or ata, t0, t1
    b 6f
    li nexta, -1
1:  srl t0, 16
    bne t1, nexta, slow_a
    andi t2, t1, 7
    beqz t2, slow_a
    nop
    beq t0, hsa, 7f
    addu ata, pitcha
    lhu t4, 8(setp)             # only moved sideways, maybe around the plane's end
    sll t4, 3
    ori t4, 7
    and t3, t0, t4
    and t4, hsa
    subu t4, t3, t4
    addu ata, t4
    xor t4, t0, hsa
    srl t4, 3
    beqz t4, 7f
    move hsa, t0
    move t0, t3
    jal needs
    li t2, 0
    b 7f
    nop
slow_a:
    li t2, 0
    addiu t3, nexta, -1         # where the line before was
    move t4, ata
    move t5, pitcha
    move v0, hsa
    jal place
    move hsa, t0
    move ata, t4
    move pitcha, t5
    lhu t1, 4(linep)
7:  addiu nexta, t1, 1
6:  # what the drawing has to know of the line
    lbu t6, 8(linep)
    lw t1, P_SMASK(zero)
    lw t2, P_OPS(zero)
    srl t0, lineno, 3
    srlv t1, t1, t0
    andi t1, 1
    sll t1, 1                   # SEG_SPR
    srlv t2, t2, t0
    andi t2, 1
    sll t2, 5                   # SEG_OPS
    or t3, t1, t2
    andi t1, t6, 4              # LF_SH = SEG_SH
    or t3, t1
    andi t1, t6, 16             # LF_LEFT = SEG_LEFT * 2
    srl t1, 1
    or t3, t1
    ori t3, SEG_ANY
    lbu t4, 10(linep)
    lbu t5, 11(linep)
    slt t0, t4, t5
    bnez t0, window
    move t0, ata
    move t1, atb
    li t2, 0
    li quick, 1
    ori t3, SEG_LAST
    jal out
    sw t3, %lo(FLAGS)(zero)
line_next:
    addiu linep, 16
    andi linep, (PL_LINEB|0xff)
    addiu lineno, 1
    b line
    addiu sprr, SPITCH
line_off:
    li t0, 0
    li t1, 0
    li t2, 0
    jal out
    li t3, SEG_ANY|SEG_OFF|SEG_LAST
    b line_next
    li kind, 0                  # the next one goes on from nothing

# A line with a window from cell t4 to t5: up to three pieces. t3: the flags
window:
    sw t3, %lo(RA2)(zero)
    # the same as on the line before?
    sll t0, t4, 8
    or t0, t5
    sll t0, 8
    srl t1, lineno, 3
    or t0, t1
    lw t1, %lo(WPIECE)(zero)
    beq t0, t1, w_here
    addiu atw, PITCH
    sw t0, %lo(WPIECE)(zero)
    # its row: 64 cells, or 32 in narrow pictures
    lhu t2, 4(setp)
    srl t1, lineno, 3
    andi t3, kind, F_H40
    bnez t3, 1f
    sll t0, t1, 7
    sll t0, t1, 6
1:  addu t0, t2
    andi t0, 0xffff
    sltu t3, zero, t3
    li t6, 0
    jal row
    or t4, t0, t3
    # its pieces
    lbu t0, 10(linep)
    lbu t2, 11(linep)
    sll t7, t0, 3
    subu t2, t0
    jal pieces
    sll v0, t2, 3
    jal row_at
    andi t1, lineno, 7
    sll t0, t1, 10              # x 896
    addu t3, t0
    sll t0, t1, 7
    subu atw, t3, t0
w_here:
    lbu t4, 10(linep)
    beqz t4, 2f
    lw t3, %lo(RA2)(zero)
    move t0, ata                # left of it
    move t1, atb
    jal out
    li t2, 0
2:  lbu t2, 10(linep)
    sll t2, 3
    addu t0, atw, t2
    addu t1, atb, t2
    lw t3, %lo(RA2)(zero)
    lbu t6, 11(linep)
    sll t6, 3
    lw t7, P_W(zero)
    slt t6, t6, t7
    bnez t6, 3f
    nop
    jal out
    ori t3, SEG_LAST
    b line_next
    nop
3:  jal out
    nop
    lbu t2, 11(linep)           # right of it
    sll t2, 3
    addu t0, ata, t2
    addu t1, atb, t2
    lw t3, %lo(RA2)(zero)
    jal out
    ori t3, SEG_LAST
    b line_next
    nop

# An entry of the list: t0, t1 the places, t2 x, t3 flags. Uses t4.
out:
    sw t0, 0(outp)
    sw t1, 4(outp)
    sh t2, 8(outp)
    sb t3, 10(outp)
    sb lineno, 11(outp)
    sw sprr, 12(outp)
# t0-t4 as the 16 bytes at outp are written: out with them if 8 entries are full
out_next:
    addiu outp, 16
    andi t4, outp, 0x7f
    bnez t4, 2f
    addiu t4, outp, -128
    WAIT_IDLE t0                # (then the other 8 are gone for sure)
    li t0, 127
    COPY_OUT t4, outr, t0
    addiu outr, 128
2:  jr ra
    andi outp, (PL_OUTB|0xff)
# The rest of a list. outr: its end. Uses t0, t1.
out_rest:
    andi t1, outp, 0x7f
    beqz t1, 3f
    subu outp, t1
    WAIT_IDLE t0
    addiu t0, t1, -1
    COPY_OUT outp, outr, t0
    addu outr, t1
3:  WAIT_IDLE t0
    jr ra
    li outp, PL_OUTB

# Where a plane's line begins: t0 and t1 its scrolling, t2 0 for plane A and 2 for B. t4: the place of its first pixel,
# t5: from there to the next line. Uses t0-t7, v0. Before: v0, t3 the scrolling of the line before (t3 < 0: none), t4, t5 its place.
place:
    xor t6, t1, t3
    srl t6, 3
    bnez t6, 1f
    subu t3, t1, t3
    bne t0, v0, 1f              # another line of the same cells:
    sll t6, t3, 10              # t5 times so many lines down
    sll t7, t3, 7
    addiu t3, t5, -PITCH
    bnez t3, 2f
    addu t4, t6
    jr ra
    subu t4, t7
2:  addu t4, t7
    sll t7, 1
    jr ra
    addu t4, t7
1:
    sw ra, %lo(RA1)(zero)
    addu t6, setp, t2
    lhu t6, 0(t6)               # the name table
    lhu t3, 10(setp)            # cells down - 1
    srl t4, t1, 3
    and t4, t3
    lbu t5, 6(setp)             # its width is 1 << that
    addiu t7, t5, 1
    sllv t4, t4, t7
    addu t4, t6
    andi t4, 0xffff
    addiu t5, -5
    or t4, t5                   # the row's name
    lhu t3, 8(setp)             # cells across - 1
    sll t3, 3
    ori t3, 7
    and t0, t3
    sll t5, t2, 1
    lw t7, %lo(KEYS)(t5)
    beq t7, t4, 1f
    lw t6, %lo(IDXS)(t5)
    sw t4, %lo(KEYS)(t5)
    sw t0, %lo(RA2)(zero)
    jal row
    sw t1, %lo(SAVE)(zero)
    lw t0, %lo(RA2)(zero)
    lw t1, %lo(SAVE)(zero)
    sll t5, t2, 1
    sw t6, %lo(IDXS)(t5)
1:  ori t7, t0, 7
    andi t3, kind, F_H40
    bnez t3, 2f
    li v0, 320
    li v0, 256
2:  jal pieces
    nop
    jal row_at
    andi t1, 7
    addu t0, t3
    andi t5, t4, 3
    addiu t5, -2
    beqz t5, 3f
    sll t2, t1, 10              # x 896
    addu t0, t2
    sll t2, t1, 7
    subu t4, t0, t2
    lw ra, %lo(RA1)(zero)
    jr ra
    li t5, PITCH
3:  addu t0, t2                 # x 1408
    sll t2, t1, 8
    addu t0, t2
    sll t2, t1, 7
    addu t4, t0, t2
    lw ra, %lo(RA1)(zero)
    jr ra
    li t5, 1408

# The same row as on the line before (plane t2), from pixel t0 on.
needs:
    sll t5, t2, 1
    lw t4, %lo(KEYS)(t5)
    lw t6, %lo(IDXS)(t5)
    ori t7, t0, 7
    andi t3, kind, F_H40
    bnez t3, pieces
    li v0, 320
    li v0, 256
# Marks the pieces under v0 pixels from t7 on as needed in row t6, whose name is t4. Uses t3, t5, t7, v0.
pieces:
    andi t3, t7, 31
    addu t3, v0
    addiu t3, 31
    srl t3, 5
    li v0, 1
    sllv v0, v0, t3
    addiu v0, -1                # so many ones
    srl t7, 5
    andi t5, t4, 2
    beqz t5, 1f
    sllv t3, v0, t7             # 32 pieces: around the end
    subu t7, zero, t7
    srlv v0, v0, t7
    b 2f
    or t3, v0
1:  andi t7, 15                 # 16
    sllv t3, v0, t7
    srl v0, t3, 16
    or t3, v0
    andi t3, 0xffff
2:  sll t5, t6, 2
    lw v0, PL_NEED(t5)
    or v0, t3
    jr ra
    sw v0, PL_NEED(t5)

# t3: where row t6 lies. Uses t5, t7.
row_at:
    lw t7, P_WHAT(zero)
    andi t7, PLAN_WIDE
    sll t3, t6, 13
    beqz t7, 1f
    sll t5, t6, 10
    addu t3, t5                 # 11 KB each
    sll t5, 1
    b 2f
    addu t3, t5
1:  subu t3, t5                 # 7
2:  lw t7, P_ARENA(zero)
    jr ra
    addu t3, t7

# t6: which row has the name t4; if none has, one that this picture and the last one don't show is made that. Uses t3, t5, t7, v0.
# t6 before: where to look first. (Neighbours were often made one after the other.)
row:
    mtc2 t4, vkey.e0
    sll t7, t6, 1
    andi t7, 0xf0               # (PL_NT is 0)
    move t5, t7
1:  lqv $v02, 0x00, t7
    addiu t6, t7, 16
    veq $v02, $v02, vkey.e0
    cfc2 t3, COP2_CTRL_VCC
    andi t3, 0xff
    bnez t3, 3f
    andi t6, 0xf0
    bne t6, t5, 1b
    move t7, t6
    # none
    lw v0, P_MOST(zero)
    lw t6, PL_TURN(zero)
    sll v0, 1
2:  lw t3, P_MOST(zero)
    addiu t6, 1
    slt t5, t6, t3
    bnez t5, 4f
    slt t5, t3, v0              # the first time around: the last picture's stay
    li t6, 0
4:  sll t7, t6, 2
    lw t7, PL_NEED(t7)
    bnez t7, 5f
    lbu t7, PL_LAST(t6)
    beqz t7, 6f
    nop
    beqz t5, 6f
    nop
5:  addiu v0, -1
    bnez v0, 2b
    nop
    jr ra
    move t6, t3                 # all are in use: the one behind them, where anything may be
6:  sw t6, PL_TURN(zero)
    sll t7, t6, 1
    sh t4, PL_NT(t7)
    sll t7, 1
    sw zero, PL_USES(t7)
    jr ra
    sw zero, PL_GOOD(t7)
3:  srl t6, t7, 1
1:  andi t5, t3, 1
    bnez t5, 2f
    srl t3, 1
    b 1b
    addiu t6, 1
2:  jr ra
    nop

segs_done:
    jal out_rest
    nop
    lw t0, P_SEGS(zero)
    subu t0, outr, t0
    srl t0, 4
    sw t0, P_SEGS(zero)         # how many

# ---- strips ----
#define rowno   s0
#define rowname s1
#define need    s7
#define good    a0
#define uses    a1
#define pc      a2          /* piece */
#define npc     a3
#define top     k1          /* 1 << 31 */
#define inrow   gp          /* pieces that the name table has for the row - 1, x 8 */
#define missing v1
#define rowaddr fp
#define fetched k0
    lw outr, P_STRIPS(zero)
    lw t0, PL_NCOLS(zero)       # (those of rsp_cols.S are there)
    sll t0, 4
    addu outr, t0
    li rowno, 0
    li top, 1
    sll top, 31
strips:
    lw t0, P_MOST(zero)
    beq rowno, t0, strips_done
    sll t1, rowno, 1
    lhu rowname, PL_NT(t1)
    sll t2, rowno, 2
    lw need, PL_NEED(t2)
    lw uses, PL_USES(t2)
    lw good, PL_GOOD(t2)
    sltu t3, zero, need
    sb t3, PL_LAST(rowno)
    beqz need, 4f
    li fetched, 0
    nor missing, zero, good
4:  # does it name anything that is new?
    srl t3, rowname, 10
    andi t5, t3, 32
    beqz t5, 1f
    move t4, newhi
    move t4, newlo
1:  sllv t4, t4, t3
    and t4, top
    and t5, uses, new32
    or t4, t5
    beqz t4, not_new
    andi t0, rowname, 3
    bnez need, 1f
    nop
    sw zero, PL_GOOD(t2)        # nobody sees it: it is made again when needed
    b strips_next
    sw zero, PL_USES(t2)
1:  bnez good, 1f
    nop
    b not_new
    li uses, 0
1:
    jal fetch
    li pc, 0
    # which of its pieces?
1:  srlv t0, good, pc
    andi t0, 1
    beqz t0, 5f
    sll t0, pc, 3
    and t0, inrow
    andi t1, rowname, 0xffc0
    addu t1, t0
    srl t1, 5                   # the 32 bytes of the name table where it is
    srl t2, t1, 3
    andi t2, 0xfc
    lw t3, PL_BITS(t2)
    sllv t3, t3, t1
    lhu t1, PL_NTB+0(t0)        # and its four patterns
    lhu t2, PL_NTB+2(t0)
    lhu t4, PL_NTB+4(t0)
    lhu t5, PL_NTB+6(t0)
    srl t6, t1, 3
    srl t7, t2, 3
    srl t8, t4, 3
    srl t9, t5, 3
    andi t6, 0xfc
    andi t7, 0xfc
    andi t8, 0xfc
    andi t9, 0xfc
    lw t6, PL_BITS(t6)
    lw t7, PL_BITS(t7)
    lw t8, PL_BITS(t8)
    lw t9, PL_BITS(t9)
    sllv t6, t6, t1
    sllv t7, t7, t2
    sllv t8, t8, t4
    sllv t9, t9, t5
    or t3, t6
    or t7, t8
    or t3, t7
    or t3, t9
    bgez t3, 5f
    li t0, 1
    sllv t0, t0, pc
    xor good, t0
5:  addiu pc, 1
    bne pc, npc, 1b
    nop
not_new:
    beqz need, strips_next
    nor t0, zero, good
    and missing, need, t0
    beqz missing, 6f
    or good, missing
    beqz fetched, 7f
    li pc, 0
    b 8f
    nop
7:  jal fetch
    nop
8:  # runs of pieces that are missing, 10 at most, and none over the place from where on a row isn't there twice
    srlv t0, missing, pc
    beqz t0, 6f
    andi t0, 1
    beqz t0, 9f
    move t1, pc
10: sll t0, t1, 3               # patterns that this piece needs
    and t0, inrow
    lhu t2, PL_NTB+0(t0)
    lhu t3, PL_NTB+2(t0)
    lhu t4, PL_NTB+4(t0)
    lhu t5, PL_NTB+6(t0)
    srl t2, 6
    srlv t2, top, t2
    or uses, t2
    srl t3, 6
    srlv t3, top, t3
    or uses, t3
    srl t4, 6
    srlv t4, top, t4
    or uses, t4
    srl t5, 6
    srlv t5, top, t5
    or uses, t5
    addiu t1, 1
    beq t1, npc, 11f
    srlv t0, missing, t1
    andi t0, 1
    beqz t0, 11f
    subu t0, t1, pc
    slti t0, t0, 10
    beqz t0, 11f
    li t0, 12
    bne t1, t0, 10b
    nop
11: subu t2, t1, pc             # so many
    andi t0, rowname, 0xffc0
    sh t0, 4(outp)
    ori t0, inrow, 7
    sh t0, 6(outp)
    sll t3, pc, 3
    and t3, t0
    sh t3, 8(outp)
    slti t0, pc, 12
    beqz t0, 12f
    li t3, 0
    sll t3, npc, 2
12: sb t3, 10(outp)
    sll t3, t2, 2
    sb t3, 11(outp)
    sll t3, t2, 5
    sh t3, 14(outp)
    sll t4, npc, 5              # a line: cells * 8 + 384
    addiu t4, 384
    subu t4, t3
    sh t4, 12(outp)
    sll t3, pc, 5
    addu t3, rowaddr
    sw t3, 0(outp)
    jal out_next
    move pc, t1
    b 13f
    nop
9:  addiu pc, 1
13: bne pc, npc, 8b
    nop
6:  sll t2, rowno, 2
    sw good, PL_GOOD(t2)
    sw uses, PL_USES(t2)
strips_next:
    b strips
    addiu rowno, 1

# The row's names, all of them; how many there are, and where the row lies
fetch:
    li t0, 64
    andi t1, rowname, 3
    sllv t0, t0, t1             # bytes
    addiu inrow, t0, -8
    addiu t0, -1
    andi t2, rowname, 0xffc0
    lw t3, P_COPY(zero)
    addu t2, t3
    li t3, PL_NTB
    WAIT_FULL t4
    COPY_IN t3, t2, t0
    andi t1, 2
    beqz t1, 1f
    li npc, 16
    li npc, 32
1:  li fetched, 1
    sw ra, %lo(RA1)(zero)
    jal row_at
    move t6, rowno
    move rowaddr, t3
    lw ra, %lo(RA1)(zero)
    WAIT_IDLE t0
    jr ra
    nop

strips_done:
    jal out_rest
    nop
    lw t0, P_STRIPS(zero)
    subu outr, t0
    srl outr, 4
    # the rows' lists are kept
    lw t1, P_ROWS(zero)
    li t2, PL_NT
    li t3, PL_ROWS-1
    COPY_OUT t2, t1, t3
    addiu t1, PL_ROWS
    li t2, PL_LAST
    li t3, PL_ROWS2-1
    WAIT_FULL t0
    COPY_OUT t2, t1, t3
# ---- on to the drawing ----
finish:
    lw t5, P_SEGS(zero)
    lw t6, P_VPARAMS(zero)
    lw t1, P_VDATA(zero)
    WAIT_FULL t0
    li t2, VDATA
    li t3, 0x1000-VDATA-1
    COPY_IN t2, t1, t3
    WAIT_FULL t0
    li t3, VPARAMS-1
    COPY_IN t2, t6, t3
    WAIT_IDLE t0
    bltz outr, 1f
    li t1, 0
    sw outr, VP_NSTRIP(zero)
    sw t5, VP_NSEG(zero)
1:  lw t0, VP_SMASK(zero)       # straight to the planes if there are no sprites
    lw s0, VP_VDP(zero)
    beqz t0, 1f
    nop
    lw s0, VP_SPRITES(zero)
1:  li t3, 0xFE0-1
    j load
    li t2, 0x1000
    .org 0xFE0
load:                           # what this program and the next one don't have in common ends before this
    COPY_IN t2, s0, t3
    WAIT_IDLE t0
    j _start
    nop

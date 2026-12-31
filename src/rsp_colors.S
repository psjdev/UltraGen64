############################################################
# What comes after the drawing (rsp_vdp.S), in a program of its own that that one loads: the commands with which the RDP turns
# the colour numbers into the picture, and the palettes for them, by the colour changes that were noted (md.h, frame_t).
#   The colour numbers go through TMEM in pieces of 6 lines (its lower half holds 2 KB), the palette lies in the upper half;
#   between lines only what has changed of it is loaded: 64 colours each in normal, shadow and highlight.
############################################################
#include <rsp.inc>
#include "vdpr.h"
    .set noat

    .data
    .org PC_K
K1:     .half 0x000E, 0x00E0, 0x0E00, 0x8000, 0x4000, 0x2000, 4682, 0       /* 4682: 65536 / 14, as in vdp_rgb555 */
K2:     .half 1, 2, 64, 2048, 62, 31, 7, 224
K3:     .half 0x0007, 0x0038, 0x01C0, 0x2000, 0x0400, 0, 0, 0
    .align 3

    .text
#define vz    $v00
#define vK1   $v01
#define vK2   $v02
#define vK3   $v03
#define one   $v04

#define lineno  s0
#define stop    s1          /* the line after this piece of 6 */
#define height  s2
#define pal     s3          /* what the line before had, x 256, and its backdrop */
#define at      s4          /* the palette that the changes so far make */
#define chp     s5          /* in PC_CHB */
#define nch     s6          /* changes to come */
#define cmd     s7          /* in PC_CMD */
#define back    k0          /* the backdrop's colour now */
#define tlut    k1          /* where the next palette goes */
#define lo      a0          /* what has changed of the palette, x 2 */
#define hi      a1
#define begin   a2          /* the first line of a rectangle */
#define now     a3
#define first   v0          /* and of the piece */
#define shades  fp
#define y0      gp
#define wide    t9          /* (width - 1) * 4 */
#define chram   t8          /* where the next changes are */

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
_start:                         # (the parameters are here already)
    vxor vz, vz, vz
    li t0, PC_K
    lqv vK1, 0x00, t0
    lqv vK2, 0x10, t0
    lqv vK3, 0x20, t0
    vadd one, vz, vK2.e0
    # the lines' palettes and backdrops, 960 bytes at a time
    lw t1, PC_LINES(zero)
    li t2, PC_TAB
    li t3, 960-1
    li t4, 4
1:  li t5, PC_LINEB
    WAIT_FULL t0
    COPY_IN t5, t1, t3
    WAIT_IDLE t0
2:  lbu t6, 9(t5)
    lbu t7, 13(t5)
    sll t6, 8
    or t6, t7
    sh t6, 0(t2)
    addiu t5, 16
    slti t0, t5, PC_LINEB+960
    bnez t0, 2b
    addiu t2, 2
    addiu t4, -1
    bnez t4, 1b
    addiu t1, 960
    # the first palette, 9 bits a colour
    li t1, PC_PAL0
    li t2, PC_CRAM
1:  lqv $v10, 0, t1
    vand $v11, $v10, vK1.e0
    vand $v12, $v10, vK1.e1
    vand $v13, $v10, vK1.e2
    vmudl $v11, $v11, vK1.e3
    vmadl $v11, $v12, vK1.e4
    vmadl $v11, $v13, vK1.e5
    addiu t1, 16
    sqv $v11, 0x00, t2
    sqv $v11, PC_SHOWN-PC_CRAM, t2
    slti t0, t1, PC_PAL0+128
    bnez t0, 1b
    addiu t2, 16
    # the first changes
    lw chram, PC_CHANGES(zero)
    li chp, PC_CHB
    li t3, 256-1
    COPY_IN chp, chram, t3
    addiu chram, 256
    lw nch, PC_N(zero)
    lw height, PC_HEIGHT(zero)
    lw wide, PC_WIDE(zero)
    lw y0, PC_Y0(zero)
    lw shades, PC_SHADES(zero)
    lw tlut, PC_TLUT(zero)
    li cmd, PC_CMD
    li lineno, 0
    li at, 0
    li pal, -1
    li back, -1
    li t4, PC_HEAD
1:  lw t0, 0(t4)
    lw t1, 4(t4)
    jal put
    addiu t4, 8
    slti t2, t4, PC_HEAD+40
    bnez t2, 1b
    nop

piece:
    beq lineno, height, borders
    addiu stop, lineno, 6
    move first, lineno
    slt t0, height, stop
    beqz t0, 1f
    nop
    move stop, height
1:  lui t0, 0x2700              # wait for the one before
    jal put
    li t1, 0
    lui t0, 0x3d48
    ori t0, 319
    jal put
    lw t1, PC_PIX(zero)
    sll t1, wide, 12
    addiu t2, stop, -1
    sll t2, 2
    or t1, t2
    lui t0, 0x3400
    sll t2, lineno, 2
    jal put
    or t0, t2
line:
    move begin, lineno
    sll t0, lineno, 1
    lhu now, PC_TAB(t0)
    beq now, pal, same
    li hi, -1
    # ---- another palette, or another backdrop ----
    li lo, 128
    bgez pal, 1f
    move pal, now
    li lo, 0                    # the first: all of it
    li hi, 126
1:  srl t7, now, 8
change:
    beqz nch, changed
    lhu t0, 0(chp)
    andi t1, t0, 0x8000         # (CHANGE_NEW)
    beqz t1, 1f
    srl t1, t0, 8
    beq at, t7, changed
    nop
    addiu at, 1
1:  andi t1, 0x7e
    andi t0, 511
    sh t0, PC_CRAM(t1)
    andi t2, t1, 47*2
    beqz t2, 2f                 # 0 and 16 show the backdrop's colour
    addiu chp, 2
    sh t0, PC_SHOWN(t1)
    slt t2, t1, lo
    beqz t2, 3f
    slt t2, hi, t1
    move lo, t1
3:  beqz t2, 2f
    nop
    move hi, t1
2:  andi t2, chp, 0x7f
    bnez t2, change
    addiu nch, -1
    WAIT_IDLE t0                # these are read: more of them there
    addiu t2, chp, -128
    li t0, 127
    COPY_IN t2, chram, t0
    addiu chram, 128
    b change
    andi chp, PC_CHB|0xff
changed:
    andi t0, now, 0x3f
    sll t0, 1
    lhu t1, PC_CRAM(t0)
    beq t1, back, 1f
    slti t2, hi, 32
    move back, t1
    sh back, PC_SHOWN(zero)     # 16: empty with priority, see draw.c
    sh back, PC_SHOWN+32(zero)
    beqz t2, 1f
    li lo, 0
    li hi, 32
1:  bltz hi, same
    andi lo, 0x78               # in words of 64 bits
    ori hi, 6
    # as the RDP wants them
    WAIT_IDLE t0
    andi t1, lo, 0x70
1:  lqv $v10, PC_SHOWN, t1
    vand $v11, $v10, vK3.e0
    vand $v12, $v10, vK3.e1
    vand $v13, $v10, vK3.e2
    vmudl $v12, $v12, vK3.e3
    vmudl $v13, $v13, vK3.e4
.macro SHADE k, a, at
    vmudn $v14, $v11, vK2.e\k
    vmadn $v14, one, vK2.e\a
    vmudn $v15, $v12, vK2.e\k
    vmadn $v15, one, vK2.e\a
    vmudn $v16, $v13, vK2.e\k
    vmadn $v16, one, vK2.e\a
    vmudl $v14, $v14, vK1.e6
    vmudl $v15, $v15, vK1.e6
    vmudl $v16, $v16, vK1.e6
    vmudn $v14, $v14, vK2.e3
    vmadn $v14, $v15, vK2.e2
    vmadn $v14, $v16, vK2.e1
    vmadn $v14, one, vK2.e0
    sqv $v14, \at, t1
.endm
    SHADE 4, 6, PC_RGB
    addiu t0, shades, -1
    beqz t0, 2f
    nop
    SHADE 5, 6, PC_RGB+0x80
    SHADE 5, 7, PC_RGB+0x100
2:  addiu t1, 16
    slt t0, hi, t1
    beqz t0, 1b
    nop
    bnez begin, 1f
    nop
    lhu t0, PC_RGB(zero)        # (the upper border's colour)
    sh t0, PC_TOP(zero)
1:  beq begin, first, 1f        # (that piece has waited already)
    lui t0, 0x2700
    jal put
    li t1, 0
1:  subu t7, hi, lo             # bytes - 2
    li t6, 0
    addiu t5, lo, PC_RGB
1:  lui t0, 0x3d10
    jal put
    move t1, tlut
    srl t0, lo, 1
    sll t1, t6, 6
    addu t0, t1
    addiu t0, 256
    lui t1, 0x3500              # tile 7: this part of the palette
    or t0, t1
    jal put
    lui t1, 0x0700
    lui t0, 0x3000
    lui t1, 0x0700
    sll t2, t7, 13              # (colours - 1) * 4, 12 bits further up
    jal put
    or t1, t2
    addiu t0, t7, 1
    WAIT_FULL t1
    COPY_OUT t5, tlut, t0
    addiu t5, 128
    addiu t6, 1
    addu tlut, t7
    bne t6, shades, 1b
    addiu tlut, 2
same:                           # the lines from here on that have it too
1:  addiu lineno, 1
    beq lineno, stop, 1f
    sll t0, lineno, 1
    lhu t0, PC_TAB(t0)
    beq t0, pal, 1b
    nop
1:  lui t0, 0x2400
    sll t1, wide, 12
    or t0, t1
    addu t1, y0, lineno
    addiu t1, -1
    sll t1, 2
    or t0, t1
    addu t1, y0, begin
    jal put
    sll t1, 2
    sll t0, begin, 5
    lui t1, 4 << 10
    jal put
    ori t1, 1 << 10
    bne lineno, stop, line
    nop
    b piece
    nop

    # ---- the borders have the backdrop's colour ----
borders:
    beqz y0, 1f
    lhu t5, PC_TOP(zero)
    li t6, 0
    addiu t7, y0, -1
    jal fill
    lui t4, 0x0030
    lhu t5, PC_RGB(zero)
    li t0, 240
    subu t6, t0, y0
    li t7, 239
    jal fill
    li t4, 0
1:  lui t0, 0x2900
    jal put
    li t1, 0
    # the rest, and where it ends
    andi t2, cmd, 0xff
    beqz t2, 1f
    subu t3, cmd, t2
    lw t1, PC_LIST(zero)
    addiu t0, t2, -1
    WAIT_FULL t4
    COPY_OUT t3, t1, t0
    addu t1, t2
    sw t1, PC_LIST(zero)
1:  li t3, PC_LIST
    lw t1, PC_END(zero)
    li t0, 7
    WAIT_FULL t4
    COPY_OUT t3, t1, t0
    WAIT_IDLE t0
    break

# lines t6 to t7 in the colour t5; t4: not 0 for the first one
fill:
    move t3, ra
    lui t0, 0x2700
    jal put
    li t1, 0
    beqz t4, 1f
    lui t0, 0x2f30
    jal put
    li t1, 0
1:  sll t1, t5, 16
    or t1, t5
    jal put
    lui t0, 0x3700
    sll t0, wide, 12
    sll t1, t7, 2
    or t0, t1
    lui t1, 0x3600
    or t0, t1
    jal put
    sll t1, t6, 2
    jr t3
    nop

# The command t0, t1 goes to the list. Uses t0-t3.
put:
    sw t0, 0(cmd)
    sw t1, 4(cmd)
    addiu cmd, 8
    andi t0, cmd, 0xff
    bnez t0, 2f
    addiu t2, cmd, -256
    WAIT_IDLE t0                # (then the other half is gone for sure)
    lw t1, PC_LIST(zero)
    li t0, 255
    COPY_OUT t2, t1, t0
    addiu t1, 256
    sw t1, PC_LIST(zero)
2:  jr ra
    andi cmd, PC_CMD|0x1ff

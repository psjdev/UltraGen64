############################################################
# Draws a noted frame (md.h, frame_t) the way src/render_ref.c does. Four steps:
#   copy     brings the copy of the video memory up to date, then sets signal 0
#   strips   unpacks the name table rows that are seen into rows of 8-bit pixels
#   sprites  draws the sprites, 8 lines at a time, into a layer of their own
#   lines    puts the layers of each line together
# A pixel is P O CC cccc: priority, opaque, palette, colour; 0 where nothing is.
############################################################
#include <rsp.inc>
#include "vdpr.h"
#include "opt.inc"
    .set noat

    .data
    .org VDATA
    .space VPARAMS
    .align 4
K1:     .half 0xF000, 0x0F00, 0x00F0, 0x000F, 0x1000, 0x0100, 16, 1
K2:     .half 0x0F0F, 0x0101, 0x4040, 0x0400, 0x00FF, 8, 7, 0xFFFF
K3:     .half 0x1F80, 0x2000, 0x4000, 0x1F00, 0x0780, 0x0700, 64, 0x2800   /* pixels times 128, as luv loads them */
ONES:   .half 1, 1, 1, 1, 1, 1, 1, 1
LANE:   .half 0, 1, 2, 3, 4, 5, 6, 7
EVEN:   .half 1, 0, 1, 0, 1, 0, 1, 0
    .align 3

    .text
#define vz    $v00
#define vK1   $v01
#define vK2   $v02
#define vK3   $v03
#define one   $v04
#define vat   $v05
#define c0v   $v06
#define c1v   $v07
#define vEVEN $v31

/* row pointers */
#define p0 s0
#define p1 s1
#define p2 s2
#define p3 s3
#define p4 s4
#define p5 s5
#define p6 s6
#define p7 s7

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

    .globl _start
_start:
    vxor vz, vz, vz
    li t0, %lo(K1)
    lqv vK1, 0x00, t0
    lqv vK2, 0x10, t0
    lqv vK3, 0x20, t0
    lqv one, 0x30, t0
    lqv vEVEN, 0x50, t0

# ---- copy ----
    lw s0, VP_VRAM(zero)
    lw s1, VP_COPY(zero)
    lw t1, VP_DIRTY(zero)       # pages 0-31, bit 31 first
    li t3, 0                    # which buffer
    li t4, 1024-1
    li s2, 2
copy_word:
    beqz t1, copy_none
    li t2, 32
copy_page:
    bgez t1, 1f
    sll t1, 1
    WAIT_FULL t0
    mtc0 t3, COP0_DMA_SPADDR
    mtc0 s0, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_READ
    WAIT_FULL t0
    mtc0 t3, COP0_DMA_SPADDR
    mtc0 s1, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_WRITE
    xori t3, 0x400
1:  addiu s0, 1024
    addiu t2, -1
    bnez t2, copy_page
    addiu s1, 1024
    b copy_next
copy_none:
    li t2, -0x8000
    subu s0, t2
    subu s1, t2
copy_next:
    addiu s2, -1
    bnez s2, copy_word
    lw t1, VP_DIRTY+4(zero)
    WAIT_IDLE t0
    li t0, SP_WSTATUS_SET_SIG0
    mtc0 t0, COP0_SP_STATUS

# ---- strips ----
#define ntoff   a0
#define mask    a1
#define count   a2
#define cellw    a3
#define nextw   v0
#define buf     v1
#define lastw   k0
#define listp   k1
#define nlist   gp
#define vbase   fp
    lw nlist, VP_NSTRIP(zero)
    lw vbase, VP_COPY(zero)
    li listp, LISTB+128
strip:
    beqz nlist, sprites
    addiu nlist, -1
    li t0, LISTB+128
    bne listp, t0, 1f
    lw t1, VP_STRIPS(zero)
    li listp, LISTB
    WAIT_FULL t0
    mtc0 listp, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    li t0, 127
    mtc0 t0, COP0_DMA_READ
    addiu t1, 128
    sw t1, VP_STRIPS(zero)
    WAIT_IDLE t0
1:  lhu t0, 4(listp)            # the name table's row
    lw t1, VP_NTS(zero)
    addu t0, t1
    lhu mask, 6(listp)
    li t1, NTBUF
    WAIT_FULL t2
    mtc0 t1, COP0_DMA_SPADDR
    mtc0 t0, COP0_DMA_RAMADDR
    ori t2, mask, 7
    mtc0 t2, COP0_DMA_READ
    lhu ntoff, 8(listp)
    lbu count, 11(listp)
    lhu t0, 14(listp)           # bytes a line
    li p0, ROWS
    addu p1, p0, t0
    addu p2, p1, t0
    addu p3, p2, t0
    addu p4, p3, t0
    addu p5, p4, t0
    addu p6, p5, t0
    addu p7, p6, t0
    li buf, CELLS
    li lastw, -1
    WAIT_IDLE t2
    # the first pattern
    lhu nextw, NTBUF(ntoff)
    addiu ntoff, 2
    and ntoff, mask
    andi t0, nextw, 0x7ff
    sll t0, 5
    addu t0, vbase
    mtc0 buf, COP0_DMA_SPADDR
    mtc0 t0, COP0_DMA_RAMADDR
    li t9, 31
    mtc0 t9, COP0_DMA_READ
cell:
    move cellw, nextw
    lhu nextw, NTBUF(ntoff)     # one pattern ahead (one too many at the end does no harm)
    move t8, buf
    addiu ntoff, 2
    and ntoff, mask
    andi t0, nextw, 0x7ff
    sll t0, 5
    addu t0, vbase
    WAIT_IDLE t2
    beq nextw, cellw, 1f         # the same again: it is here already
    nop
    xori buf, 0x20
    mtc0 buf, COP0_DMA_SPADDR
    mtc0 t0, COP0_DMA_RAMADDR
    mtc0 t9, COP0_DMA_READ
1:  beq cellw, lastw, again
    move lastw, cellw
    jal decode
    li t7, VP_ATTR
cell_next:
    addiu count, -1
    bnez count, cell
    nop
    # out they go; the next strip's name table waits its turn behind this
    lw t1, 0(listp)
    lhu t2, 12(listp)
    li t3, ROWS
    WAIT_FULL t0
    mtc0 t3, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    sll t2, 20
    lhu t3, 14(listp)
    addiu t3, (7<<12)-1
    or t2, t3
    lbu t4, 10(listp)           # the plane's width, if it shows here a second time
    mtc0 t2, COP0_DMA_WRITE
    beqz t4, strip
    addiu listp, 16
    sll t4, 3
    addu t1, t4
    WAIT_FULL t0
    li t3, ROWS
    mtc0 t3, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    j strip
    mtc0 t2, COP0_DMA_WRITE
again:                          # the same cell as the one before: copy its 8 pixels
    ldv $v16.e0, -8, p0
    ldv $v17.e0, -8, p1
    ldv $v18.e0, -8, p2
    ldv $v19.e0, -8, p3
    ldv $v20.e0, -8, p4
    ldv $v21.e0, -8, p5
    ldv $v22.e0, -8, p6
    ldv $v23.e0, -8, p7
eight:                          # 8 pixels each from v16-v23
    sdv $v16.e0, 0, p0
    sdv $v17.e0, 0, p1
    sdv $v18.e0, 0, p2
    sdv $v19.e0, 0, p3
    sdv $v20.e0, 0, p4
    sdv $v21.e0, 0, p5
    sdv $v22.e0, 0, p6
    sdv $v23.e0, 0, p7
    addiu p0, 8
    addiu p1, 8
    addiu p2, 8
    addiu p3, 8
    addiu p4, 8
    addiu p5, 8
    addiu p6, 8
    j cell_next
    addiu p7, 8

# ---- a pattern of 32 bytes at t8, for the name table word in cellw, to 8 rows at p0-p7 ----
# t7: table of attributes. Uses t0-t2, v6, v7, v16-v29.
decode:
    srl t0, cellw, 13
    sll t0, 2
    addu t0, t7
    llv vat.e0, 0, t0
    andi t1, cellw, 0x1000
    bnez t1, vflip
    andi t1, cellw, 0x800
    lqv c0v, 0x00, t8
    beqz t1, decode_go
    lqv c1v, 0x10, t8
hflip:                          # turn the four pixels of each word around, and the two words
#ifdef PLAIN
    OPT_BEGIN hflip, 0x3fff0000, 0
    vne $v29, vEVEN, vz
    .irp v, $v06, $v07
    vand $v16, \v, vK1.e0
    vand $v17, \v, vK1.e1
    vand $v18, \v, vK1.e2
    vand $v19, \v, vK1.e3
    vmudl $v20, $v16, vK1.e6
    vmadl $v20, $v17, vK1.e4
    vmudn $v21, $v18, vK1.e6
    vmadn $v21, $v19, vK1.e4
    vor $v20, $v20, $v21
    vor $v21, vz, $v20.q1
    vmrg \v, $v21, $v20.q0
    .endr
    OPT_END hflip
#else
#include "../rsp/opt/rsp_vdp_hflip.inc"
#endif
    j decode_go
    nop
vflip:
    llv c0v.e0, 28, t8
    llv c0v.e2, 24, t8
    llv c0v.e4, 20, t8
    llv c0v.e6, 16, t8
    llv c1v.e0, 12, t8
    llv c1v.e2, 8, t8
    llv c1v.e4, 4, t8
    bnez t1, hflip
    llv c1v.e6, 0, t8
decode_go:
    # two bytes of pixels a lane: each word's first two (u) and last two (w)
.macro DEC v, ra, rb, rc, rd
    vand $v16, \v, vK1.e0
    vand $v17, \v, vK1.e1
    vand $v18, \v, vK1.e2
    vand $v19, \v, vK1.e3
    vmudl $v20, $v16, vK1.e4
    vmadl $v20, $v17, vK1.e5
    vmudn $v21, $v18, vK1.e6
    vmadn $v21, $v19, one
    vadd $v22, $v20, vK2.e0         # colour 0 stays below 16
    vadd $v23, $v21, vK2.e0
    vmudl $v22, $v22, vK1.e4
    vmudl $v23, $v23, vK1.e4
    vand $v22, $v22, vK2.e1
    vand $v23, $v23, vK2.e1
    vmudn $v22, $v22, vat.e0        # the attributes, where there is something
    vmadn $v22, $v20, one
    vmadn $v20, one, vat.e1         # the priority for shadow, everywhere
    vmudn $v23, $v23, vat.e0
    vmadn $v23, $v21, one
    vmadn $v21, one, vat.e1
    ssv $v20.e0, 0, \ra
    ssv $v21.e0, 2, \ra
    ssv $v20.e1, 4, \ra
    ssv $v21.e1, 6, \ra
    ssv $v20.e2, 0, \rb
    ssv $v21.e2, 2, \rb
    ssv $v20.e3, 4, \rb
    ssv $v21.e3, 6, \rb
    ssv $v20.e4, 0, \rc
    ssv $v21.e4, 2, \rc
    ssv $v20.e5, 4, \rc
    ssv $v21.e5, 6, \rc
    ssv $v20.e6, 0, \rd
    ssv $v21.e6, 2, \rd
    ssv $v20.e7, 4, \rd
    ssv $v21.e7, 6, \rd
    addiu \ra, 8
    addiu \rb, 8
    addiu \rc, 8
    addiu \rd, 8
.endm
#ifdef PLAIN
    OPT_BEGIN decode, 0x3fff0000, 0
    DEC $v06, p0, p1, p2, p3
    DEC $v07, p4, p5, p6, p7
    OPT_END decode
#else
#include "../rsp/opt/rsp_vdp_decode.inc"
#endif
    jr ra
    nop

# ---- sprites ----
#define lineno  a0              /* the strip's first line */
#define smask   a1
#define sprp    a2
#define spre    k1
#define layer   gp
#define scol    k0
#define srow    v0
#define sx      v1
#define sj      t9
#define vline   $v08
#define vcnt    $v09
#define vdots   $v10
#define vseen   $v11
#define vlim    $v12            /* width in dots, sprites a line + 1 */
#define vin     $v13
#define vmc     $v14
#define vones   $v15            /* 0xffff everywhere */
sprites:
    lw smask, VP_SMASK(zero)
    beqz smask, lines
    lw layer, VP_SLAYER(zero)
    li lineno, 0
    lw t0, VP_WIDTH(zero)
    mtc2 t0, vlim.e0
    lw t0, VP_MAXSPR(zero)
    addiu t0, 1
    mtc2 t0, vlim.e1
    vor vones, vz, vK2.e7
    li t0, TMPZ
    sqv vz, 0x00, t0
    sqv vz, 0x10, t0
    sqv vz, 0x20, t0
    sqv vz, 0x30, t0
    sqv vz, 0x80, t0
    sqv vz, 0x90, t0
    sqv vz, 0xA0, t0
    sqv vz, 0xB0, t0
sstrip:
    andi t0, smask, 1
    beqz t0, sstrip_next
    srl t0, lineno, 1
    andi t0, 0x78
    lw t1, VP_LISTS(t0)         # the sprites of these 16 lines: how many, and where
    WAIT_IDLE t2                # the strip before is on its way
    li t2, NTBUF
    mtc0 t2, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    srl spre, t1, 21
    mtc0 spre, COP0_DMA_READ    # one more than that, it doesn't matter
    andi spre, 0x7f8
    addiu spre, NTBUF-8         # the last one
    li t0, ROWS
    li t1, ROWS+ROWLEN*8
1:  sqv vz, 0x00, t0
    sqv vz, 0x10, t0
    sqv vz, 0x20, t0
    sqv vz, 0x30, t0
    sqv vz, 0x40, t0
    sqv vz, 0x50, t0
    sqv vz, 0x60, t0
    addiu t0, 0x80
    bne t0, t1, 1b
    sqv vz, -0x10, t0
    li t0, %lo(LANE)
    lqv vline, 0, t0
    mtc2 lineno, vcnt.e0
    vadd vline, vline, vcnt.e0
    vxor vdots, vdots, vdots
    vxor vseen, vseen, vseen
    vxor vcnt, vcnt, vcnt
    WAIT_IDLE t0
    li sprp, NTBUF
sprite:
    lh t1, 0(sprp)              # y
    lbu t2, 7(sprp)             # height in lines
    sub sj, t1, lineno          # where its top is in the strip
    slti t3, sj, 8
    beqz t3, sprite_next
    add t4, sj, t2
    blez t4, sprite_next
    lh sx, 2(sprp)
    # which of the 8 lines it is on, and may still be on
    mtc2 t1, $v16.e0
    mtc2 t2, $v16.e1
    vsub $v17, vline, $v16.e0
    vge $v18, $v17, vz
    vmrg vin, vones, vz
    vlt $v18, $v17, $v16.e1
    vmrg vin, vin, vz
    lbu t5, 6(sprp)             # width in cells, and its group
    andi t3, t5, 0xF8
    beqz t3, 1f
    andi t5, 7
    addiu t3, VP_GROUPS-8       # which holds from this line to that
    llv $v16.e2, 0, t3
    vge $v18, vline, $v16.e2
    vmrg vin, vin, vz
    vlt $v18, vline, $v16.e3
    vmrg vin, vin, vz
1:  vsub vcnt, vcnt, vin
    vlt $v18, vcnt, vlim.e1
    vmrg vin, vin, vz
    vlt $v18, vdots, vlim.e0
    vmrg vin, vin, vz
    li t3, -128
    beq sx, t3, masks
    li scol, 0
    vor vseen, vseen, vin
    lhu a3, 4(sprp)             # attributes
    srl t2, 3
    # mirrored it starts at the right: what a full line leaves out is always the end of the pattern
    andi t3, a3, 0x800
    beqz t3, scolumn
    sll t4, t5, 3
    addu sx, t4
    addiu sx, -8
scolumn:
    vlt $v18, vdots, vlim.e0
    vmrg vmc, vin, vz
    vand $v18, vmc, vK2.e5
    vadd vdots, vdots, $v18
    slti t3, sx, -7
    bnez t3, scolumn_next
    lw t4, VP_WIDTH(zero)
    slt t3, sx, t4
    beqz t3, scolumn_next
    li srow, 0
    move t6, sj
srow_loop:
    slti t3, t6, -7
    bnez t3, srow_next
    slti t3, t6, 8
    beqz t3, scolumn_next
    # the cell: counted down first, then across
    move t0, scol
    andi t3, a3, 0x1000
    beqz t3, 2f
    move t1, srow
    sub t1, t2, srow
    addiu t1, -1
2:  addu t1, a3
3:  blez t0, 5f                 # t1 += t0 * height
    addiu t0, -1
    b 3b
    addu t1, t2
5:  andi t1, 0x7ff
    sll t0, t1, 5
    addu t0, vbase
    li t8, CELLS
    WAIT_IDLE t3                # nothing else may be on its way into the cell
    mtc0 t8, COP0_DMA_SPADDR
    mtc0 t0, COP0_DMA_RAMADDR
    li t3, 31
    mtc0 t3, COP0_DMA_READ
    sw t2, VP_DIRTY(zero)       # decode uses t0-t2
    li p0, TMPZ+64
    li p1, TMPZ+72
    li p2, TMPZ+80
    li p3, TMPZ+88
    li p4, TMPZ+96
    li p5, TMPZ+104
    li p6, TMPZ+112
    li p7, TMPZ+120
    WAIT_IDLE t3
    jal decode
    li t7, VP_ATTRS
    # row k of the strip is row k - t6 of the cell; beyond it lies emptiness
    sll t0, t6, 3
    li t1, TMPZ+64
    sub t0, t1, t0
    addiu t1, sx, ROWS+8
    addiu t3, t1, ROWLEN*2
    addiu t4, t1, ROWLEN*4
    addiu t7, t1, ROWLEN*6
.macro MERGE k, da, oa, db, ob
    ldv $v16.e0, (\k*8), t0
    ldv $v16.e4, (\k*8+32), t0
    ldv $v17.e0, \oa, \da
    ldv $v17.e4, \ob, \db
    vand $v16, $v16, vmc.h\k
    vand $v18, $v17, vK2.e2         # who came first stays
    vmudl $v18, $v18, vK2.e3
    vmudn $v18, $v18, vK2.e4
    vand $v19, $v16, $v18
    vxor $v16, $v16, $v19
    vor $v17, $v17, $v16
    sdv $v17.e0, \oa, \da
    sdv $v17.e4, \ob, \db
.endm
#ifdef PLAIN
    OPT_BEGIN merge, 0x3fff0000, 0
    MERGE 0, t1, 0, t4, 0
    MERGE 1, t1, 336, t4, 336
    MERGE 2, t3, 0, t7, 0
    MERGE 3, t3, 336, t7, 336
    OPT_END merge
#else
#include "../rsp/opt/rsp_vdp_merge.inc"
#endif
    lw t2, VP_DIRTY(zero)
srow_next:
    addiu srow, 1
    bne srow, t2, srow_loop
    addiu t6, 8
scolumn_next:
    addiu scol, 1
    srl t3, a3, 7
    andi t3, 16
    sub sx, t3                  # 8 to the left if mirrored
    bne scol, t5, scolumn
    addiu sx, 8
sprite_next:
    bne sprp, spre, sprite
    addiu sprp, 8
    # out with the strip
    WAIT_FULL t0
    li t1, ROWS
    mtc0 t1, COP0_DMA_SPADDR
    mtc0 layer, COP0_DMA_RAMADDR
    li t1, ROWLEN*8-1
    mtc0 t1, COP0_DMA_WRITE
sstrip_next:
    srl smask, 1
    addiu lineno, 8
    bnez smask, sstrip
    addiu layer, ROWLEN*8
    j lines
    nop
masks:                          # x = 0: ends the lines that had a sprite already, elsewhere it only counts
    sll t5, 3
    mtc2 t5, $v16.e0
    vand $v17, vin, vseen
    vxor $v18, vin, $v17
    vand $v17, $v17, vK3.e6
    vand $v18, $v18, $v16.e0
    vadd vcnt, vcnt, $v17
    j sprite_next
    vadd vdots, vdots, $v18

# ---- the lines of the picture ----
#define LSET    0x3F0           /* A, B and sprites, 336 each; two sets */
#define LOUT    0x7E0           /* two lines of 320 and what is written too far */
#define LOUTLEN 0x180
#define seta    s0
#define outl    s1
#define nseg    s2
#define segp    s3
#define na      s4              /* the next segment: places in DMEM, flags, x, line */
#define nb      s5
#define nflags  s6
#define nx      s7
#define nline   a0
#define ca      a1              /* the one in work */
#define cb      a2
#define cs      a3
#define cflags  v0
#define cout    v1
#define cline   k0
#define ccnt    k1
#define vS      $v05
lines:
    lw nseg, VP_NSEG(zero)
    li segp, LISTB+128
    li seta, 0
    li outl, LOUT
    vor vS, vz, vK3.e1
    WAIT_IDLE t0
    jal seg_load
    nop
line:
    beqz nflags, 1f             # flags are never 0 (see SEG_LAST and draw.c)
    move ca, na
    move cb, nb
    addiu cs, seta, ROWLEN*2+8
    addu cs, nx
    move cflags, nflags
    addu cout, outl, nx
    move cline, nline
    lw t0, VP_WIDTH(zero)
    sub ccnt, t0, nx
    jal seg_load
    xori seta, LSET
    # the pixels
    andi t0, cflags, SEG_OFF
    bnez t0, l_off
    andi t0, cflags, SEG_SH
    bnez t0, l_sh
    andi t0, cflags, SEG_SPR
    beqz t0, l_nospr
    nop
.macro GRP n, spr
    luv $v16.e0, (\n*8), ca
    luv $v17.e0, (\n*8), cb
    vor $v18, $v16, vK3.e0
    vge $v18, $v18, $v17
    vmrg $v19, $v16, $v17
    .if \spr
    luv $v20.e0, (\n*8), cs
    vor $v21, $v20, vK3.e0
    vge $v21, $v21, $v19
    vmrg $v19, $v20, $v19
    .endif
    vand $v19, $v19, vK3.e0
    suv $v19.e0, (\n*8), cout
.endm
.macro GRPS spr
    .irp n, 0, 1, 2, 3, 4, 5, 6, 7
    GRP \n, \spr
    .endr
.endm
l_spr:
#ifdef PLAIN
    OPT_BEGIN spr, 0xffffffc0, 0
    GRPS 1
    OPT_END spr
#else
#include "../rsp/opt/rsp_vdp_spr.inc"
#endif
    addiu ccnt, -64
    addiu ca, 64
    addiu cb, 64
    addiu cs, 64
    bgtz ccnt, l_spr
    addiu cout, 64
    j l_end
    nop
l_nospr:
#ifdef PLAIN
    OPT_BEGIN nospr, 0xffffffc0, 0
    GRPS 0
    OPT_END nospr
#else
#include "../rsp/opt/rsp_vdp_nospr.inc"
#endif
    addiu ccnt, -64
    addiu ca, 64
    addiu cb, 64
    bgtz ccnt, l_nospr
    addiu cout, 64
    j l_end
    nop
# Shadow and highlight. An empty pixel of a cell with priority is colour 16 here: nothing else is, and
# the palette has the backdrop's colour there too.
.macro PLANES n                     # v19: the planes, v22: where neither has priority
    luv $v16.e0, (\n*8), ca
    luv $v17.e0, (\n*8), cb
    vxor $v22, $v16, vK3.e1
    vxor $v18, $v17, vK3.e1
    vge $v22, $v22, $v18
    vlt $v22, $v22, vK3.e7
    vmrg $v22, vS, vz
    vor $v18, $v16, vK3.e0
    vge $v18, $v18, $v17
    vmrg $v19, $v16, $v17
.endm
.macro GRPSHN n
    PLANES \n
    vand $v23, $v19, vK3.e0
    vor $v23, $v23, $v22
    suv $v23.e0, (\n*8), cout
.endm
.macro GRPSH n, ops
    PLANES \n
    luv $v20.e0, (\n*8), cs
    vor $v21, $v20, vK3.e0
    vge $v21, $v21, $v19
    vmrg $v20, $v20, vz             # the sprite where it is on top
    vmrg $v23, $v20, $v19
    vand $v25, $v20, vK3.e4
    veq $v25, $v25, vK3.e5
    vmrg $v26, vz, $v22             # sprite colour 14 is never dark
    vand $v25, $v20, vK3.e2
    vne $v25, $v25, vz
    vmrg $v26, vz, $v26             # nor one with priority
    .if \ops
    vand $v24, $v20, vK3.e0         # its colour
    vge $v21, $v24, vK3.e3
    vmrg $v23, $v19, $v23           # colours 62 and 63 only change the light
    veq $v25, $v24, vK3.e0
    vmrg $v26, vS, $v26             # 63: shadow
    vsub $v27, vS, $v22
    vadd $v27, $v27, $v27
    veq $v25, $v24, vK3.e3
    vmrg $v26, $v27, $v26           # 62: highlight, or back to normal
    .endif
    vand $v23, $v23, vK3.e0
    vor $v23, $v23, $v26
    suv $v23.e0, (\n*8), cout
.endm
.macro STEP n, loop
    addiu ccnt, -\n
    addiu ca, \n
    addiu cb, \n
    addiu cs, \n
    bgtz ccnt, \loop
    addiu cout, \n
.endm
l_sh:
    andi t0, cflags, SEG_SPR
    beqz t0, l_shn
    andi t0, cflags, SEG_OPS
    beqz t0, l_shs
    nop
l_sho:
#ifdef PLAIN
    OPT_BEGIN sho, 0xffffffc0, 0
    GRPSH 0, 1
    GRPSH 1, 1
    OPT_END sho
#else
#include "../rsp/opt/rsp_vdp_sho.inc"
#endif
    STEP 16, l_sho
    b l_end
    nop
l_shs:
#ifdef PLAIN
    OPT_BEGIN shs, 0xffffffc0, 0
    GRPSH 0, 0
    GRPSH 1, 0
    OPT_END shs
#else
#include "../rsp/opt/rsp_vdp_shs.inc"
#endif
    STEP 16, l_shs
    b l_end
    nop
l_shn:
#ifdef PLAIN
    OPT_BEGIN shn, 0xffffffc0, 0
    GRPSHN 0
    GRPSHN 1
    GRPSHN 2
    GRPSHN 3
    OPT_END shn
#else
#include "../rsp/opt/rsp_vdp_shn.inc"
#endif
    STEP 32, l_shn
    b l_end
    nop
l_off:
    sqv vz, 0x00, cout
    sqv vz, 0x10, cout
    addiu ccnt, -32
    bgtz ccnt, l_off
    addiu cout, 32
l_end:
    andi t0, cflags, SEG_LAST
    beqz t0, line
    andi t0, cflags, SEG_LEFT
    beqz t0, 2f
    sll t1, cline, 8            # line * 320
    sdv vz.e0, 0, outl
2:  sll t2, cline, 6
    addu t1, t2
    lw t2, VP_OUT(zero)
    addu t1, t2
    WAIT_FULL t0
    mtc0 outl, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    li t0, 319
    mtc0 t0, COP0_DMA_WRITE
    xori outl, LOUT^(LOUT+LOUTLEN)
    j line
    nop
1:  WAIT_IDLE t0
    break

# brings the next segment's lines into set seta; nflags = 0 at the end of the list
seg_load:
    beqz nseg, 3f
    addiu nseg, -1
    li t0, LISTB+128
    bne segp, t0, 1f
    lw t1, VP_SEGS(zero)
    li segp, LISTB
    WAIT_FULL t0
    mtc0 segp, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    li t0, 127
    mtc0 t0, COP0_DMA_READ
    addiu t1, 128
    sw t1, VP_SEGS(zero)
    WAIT_IDLE t0
1:  lw t1, 0(segp)
    lw t2, 4(segp)
    lhu nx, 8(segp)
    lbu nflags, 10(segp)
    lbu nline, 11(segp)
    addiu segp, 16
    li t4, ROWLEN-1
    andi na, t1, 7
    addu na, seta
    andi nb, t2, 7
    addu nb, seta
    addiu nb, ROWLEN
    andi t0, nflags, SEG_OFF
    bnez t0, 4f
    addiu t3, seta, ROWLEN
    WAIT_FULL t0
    mtc0 seta, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_READ
    WAIT_FULL t0
    mtc0 t3, COP0_DMA_SPADDR
    mtc0 t2, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_READ
    andi t0, nflags, SEG_SPR
    beqz t0, 2f
    addiu t3, ROWLEN
    lw t1, -4(segp)
    WAIT_FULL t0
    mtc0 t3, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_READ
2:  jr ra
    nop
3:  li nflags, 0
4:  WAIT_IDLE t0                # nothing pushes out the lines of the one before
    jr ra
    nop

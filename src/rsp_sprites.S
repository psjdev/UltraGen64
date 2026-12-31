############################################################
# Draws the sprites into a layer of their own, and loads rsp_vdp.S, which puts it over the planes.
# One sprite after the other, as they come in the list, 8 lines of it at a time: the pixels of the layer under it are fetched, the
# sprite goes behind what is there already, and they are put back. How many sprites and cells each line has had is kept in tables,
# for what the video chip leaves out when a line is full.
# A pixel is P O CC cccc: priority, opaque, palette, colour; 0 where nothing is.
############################################################
#include <rsp.inc>
#include "vdpr.h"
    .set noat

    .data
    .org VDATA
    .align 3

    .text
#define vz    $v00
#define vK1   $v01          /* 0xF000, 0x0F00, 0x00F0, 0x000F, 0x1000, 0x0100, 16, 1    (rsp_vdp.S) */
#define vK2   $v02          /* 0x0F0F, 0x0101, 0x4040, 0x0400, 0x00FF, 8, 7, 0xFFFF */
#define vR    $v03          /* limits of this sprite, see below */
#define vlane $v04          /* 0 to 7 */
#define vfull $v05          /* cells a line holds (all these numbers x 128, as luv loads them) */
#define vup   $v06          /* 0xFFFF in the first four lanes; in the others */
#define vlow  $v07
#define vin   $v08          /* on which of the 8 lines the sprite is */
#define vcnt  $v09
#define vdots $v10
#define vseen $v11
#define vroom $v12
#define vat   $v13          /* attributes */
#define vones $v14
#define veven $v15
#define R_LO    e0          /* first line, line after the last */
#define R_HI    e1
#define R_ONE   e2          /* 128 */
#define R_MOST  e3          /* sprites a line + 1 */
#define R_FULL  e4
#define R_WIDE  e5          /* the sprite's width in cells */
#define R_END   e6          /* 64 sprites: the line takes no more */

#define sprp   s0
#define spre   s1
#define sx     s2
#define sy     s3
#define attr   s4
#define wide   s5
#define high   s6           /* in cells */
#define srow   s7
#define lfrom  k0           /* the lines that this list holds for */
#define lto    k1
#define rect   fp           /* SP_RECT, or the other one */
#define layer  gp           /* where x = 0 of line 0 is */
#define ytop   a0
#define tile   a1
#define rectr  a2
#define dst    a3
#define pat    v0
#define scol   v1
#define slo    t8           /* as lfrom and lto, for the sprite */
#define shi    t9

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
    li t0, VK1
    lqv vK1, 0x00, t0
    lqv vK2, 0x10, t0
    lqv vlane, 0x40, t0
    lqv veven, 0x50, t0
    vor vones, vz, vK2.e7
    vxor vR, vR, vR
    li t1, 4
    mtc2 t1, $v16.e0
    vlt $v17, vlane, $v16.e0
    vmrg vup, vones, vz
    vxor vlow, vup, vones
    li t1, 128
    mtc2 t1, vR.R_ONE
    li t1, 64*128
    mtc2 t1, vR.R_END
    lw t1, VP_MAXSPR(zero)
    addiu t1, 1
    sll t1, 7
    mtc2 t1, vR.R_MOST
    lw t1, VP_WIDTH(zero)
    sll t1, 4                       # / 8 * 128
    mtc2 t1, vR.R_FULL
    # nothing in the layer yet, nor in the tables
    li t0, 0
1:  sqv vz, 0x00, t0
    sqv vz, 0x10, t0
    sqv vz, 0x20, t0
    sqv vz, 0x30, t0
    addiu t0, 0x40
    slti t1, t0, SP_LIST
    bnez t1, 1b
    vor vfull, vz, vR.R_FULL
    li t0, SP_SOON-2
    sqv vz, 0x00, t0
    sqv vz, 0x10, t0
    sqv vz, 0x20, t0
    sqv vz, 0x30, t0
    lw layer, VP_SLAYER(zero)
    move t2, layer
    lw t3, VP_SMASK(zero)
    li t4, (SPITCH-336)<<20|3<<12|335
2:  andi t0, t3, 1
    beqz t0, 3f
    li t5, 0
    li t6, 2
    move t1, t2
4:  WAIT_FULL t0
    mtc0 t5, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_WRITE
    addiu t6, -1
    bnez t6, 4b
    addiu t1, SPITCH*4
3:  srl t3, 1
    bnez t3, 2b
    addiu t2, SPITCH*8
    addiu layer, 8                  # (the lines begin 8 pixels further to the left)
    WAIT_IDLE t0
    li rect, SP_RECT
    li t0, %lo(cells)
    sw t0, SP_WAYS+0(zero)
    li t0, %lo(cells_h)
    sw t0, SP_WAYS+4(zero)
    li t0, %lo(cells_v)
    sw t0, SP_WAYS+8(zero)
    li t0, %lo(cells_hv)
    sw t0, SP_WAYS+12(zero)
    # the picture may be only the upper or the lower part of one: from the first strip with sprites to the last
    lw t3, VP_SMASK(zero)
    li t1, -8
1:  andi t0, t3, 1
    srl t3, 1
    beqz t0, 1b
    addiu t1, 8
    sw t1, SP_FIRST(zero)
    addiu t1, 8
1:  beqz t3, 1f
    srl t3, 1
    b 1b
    addiu t1, 8
1:  sw t1, SP_LAST(zero)
    sw zero, SP_NEXT(zero)
    # ---- the lists, one for 16 lines each; nearly always it is the same one for all ----
list:
    lw lfrom, SP_NEXT(zero)
    slti t0, lfrom, 240
    beqz t0, done
    move lto, lfrom
    srl t0, lfrom, 1
    lw t1, VP_LISTS(t0)
1:  addiu lto, 16
    slti t2, lto, 240
    beqz t2, 2f
    srl t0, lto, 1
    lw t2, VP_LISTS(t0)
    beq t2, t1, 1b
    nop
2:  sw lto, SP_NEXT(zero)
    lw t2, SP_FIRST(zero)
    lw t3, SP_LAST(zero)
    slt t0, lfrom, t2
    beqz t0, 1f
    slt t0, t3, lto
    move lfrom, t2
1:  beqz t0, 1f
    srl spre, t1, 21                # bytes
    move lto, t3
1:
    andi spre, 0x7f8
    beqz spre, list
    li sprp, SP_LIST
    WAIT_IDLE t0
    mtc0 sprp, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    addiu t0, spre, -1
    mtc0 t0, COP0_DMA_READ
    addu spre, sprp
    WAIT_IDLE t0
sprite:
    lh sy, 0(sprp)
    lbu t0, 7(sprp)                 # lines
    slt t1, sy, lto
    beqz t1, sprite_next
    addu t1, sy, t0
    slt t1, lfrom, t1
    beqz t1, sprite_next
    srl high, t0, 3
    lh sx, 2(sprp)
    lhu attr, 4(sprp)
    lbu wide, 6(sprp)
    move slo, lfrom
    move shi, lto
    andi t3, wide, 0xF8             # holds only from this line to that
    beqz t3, 1f
    andi wide, 7
    lh t0, VP_GROUPS-8(t3)
    lh t1, VP_GROUPS-6(t3)
    slt t2, slo, t0
    beqz t2, 2f
    slt t2, t1, shi
    move slo, t0
2:  beqz t2, 1f
    nop
    move shi, t1
1:  mtc2 slo, vR.R_LO
    mtc2 shi, vR.R_HI
    sll t0, wide, 7
    mtc2 t0, vR.R_WIDE
    srl t0, attr, 13
    sll t0, 2
    lhu t0, VP_ATTRS(t0)
    mtc2 t0, vat.e0
    li srow, 0
    move ytop, sy
row:                                # 8 lines
    slt t0, ytop, shi
    beqz t0, sprite_next
    addiu t0, ytop, 7
    slt t0, t0, slo
    bnez t0, row_next
    addiu t1, ytop, SP_DOTS+8
    mtc2 ytop, $v16.e0
    luv vcnt.e0, SP_CNT-SP_DOTS, t1
    luv vdots.e0, 0, t1
    luv vseen.e0, SP_SEEN-SP_DOTS, t1
    vadd $v16, vlane, $v16.e0
    vge $v17, $v16, vR.R_LO
    vmrg vin, vones, vz
    vlt $v17, $v16, vR.R_HI
    vmrg vin, vin, vz
    vand $v17, vin, vR.R_ONE        # one more on these lines
    vadd vcnt, vcnt, $v17
    vlt $v17, vcnt, vR.R_MOST
    vmrg vin, vin, vz
    vlt $v17, vdots, vR.R_FULL
    vmrg vin, vin, vz
    vsub vroom, vfull, vdots
    vlt $v18, vroom, vR.R_WIDE      # so many cells fit
    vmrg $v19, vin, vz              # and on these lines not all of them
    li t2, -128
    beq sx, t2, masks
    vand $v18, $v18, vin
    vadd vdots, vdots, $v18
    vor vseen, vseen, vin
    vne $v17, vin, vz
    cfc2 t2, COP2_CTRL_VCC
    suv vcnt.e0, SP_CNT-SP_DOTS, t1
    suv vdots.e0, 0, t1
    suv vseen.e0, SP_SEEN-SP_DOTS, t1
    andi t2, 0xff
    beqz t2, row_next
    lw t3, VP_WIDTH(zero)
    slt t2, sx, t3
    beqz t2, row_next
    sll t2, wide, 3
    addu t2, sx
    blez t2, row_next
    vne $v17, $v19, vz
    # the patterns: counted down first, then across
    andi t2, attr, 0x1000
    beqz t2, 1f
    move tile, srow
    subu tile, high, srow
    addiu tile, -1
1:  addu tile, attr
    andi tile, 0x7ff
    lw t3, VP_COPY(zero)
    sll t0, tile, 5
    addu t3, t0
    li pat, SP_PATS
    addiu t2, wide, -1
    WAIT_FULL t0
    mtc0 pat, COP0_DMA_SPADDR
    mtc0 t3, COP0_DMA_RAMADDR
    addiu t4, high, -1
    sll t4, 25                      # skip x 32
    sll t5, t2, 12
    or t4, t5
    ori t4, 31
    # (around the end of the video memory: one by one)
    sll t5, high, 2
    addu t5, tile
    slti t5, t5, 0x800
    beqz t5, around
    nop
    mtc0 t4, COP0_DMA_READ
pats_here:
    # who puts the lines together wants to know which 32 pixels may have some
    sra t1, sx, 5
    bgez t1, 1f
    sll t3, wide, 3
    li t1, 0
1:  addu t2, sx, t3
    addiu t2, -1
    srl t2, 5
    li t3, 2
    sllv t3, t3, t2
    li t4, 1
    sllv t4, t4, t1
    subu t3, t4
    addiu t1, ytop, 8
    addiu t2, ytop, 15
    srl t1, 3
    sll t1, 1
    srl t2, 3
    sll t2, 1
    lhu t0, SP_SOON-2(t1)
    or t0, t3
    sh t0, SP_SOON-2(t1)
    lhu t0, SP_SOON-2(t2)
    or t0, t3
    sh t0, SP_SOON-2(t2)
    # what the layer has there
    sll rectr, ytop, 8              # x SPITCH
    sll t1, ytop, 7
    addu rectr, t1
    addu rectr, layer
    addu rectr, sx
    andi t1, sx, 7
    subu rectr, t1
    addu dst, rect, t1
    addiu dst, 128                  # (in reach of all offsets)
    li t4, (SPITCH-40)<<20|7<<12|39
    WAIT_FULL t0
    mtc0 rect, COP0_DMA_SPADDR
    mtc0 rectr, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_READ
    cfc2 t3, COP2_CTRL_VCC          # (of the vne above: some lines don't take all of it)
    andi t3, 0xff
    andi t1, attr, 0x800            # mirrored: from the right to the left
    beqz t1, 1f
    li t6, 8
    addiu t0, wide, -1
    sll t0, 3
    addu dst, t0
    li t6, -8
1:  andi t2, attr, 0x1800
    srl t2, 9                       # 4 or 8: which way
    lw t7, SP_WAYS(t2)
    vor $v16, vz, vin
    move scol, wide
    vxor vseen, vseen, vseen        # columns before this one
    WAIT_IDLE t0
    bnez t3, few
    nop
    jalr t7
    nop
    b row_out
    nop
few:                                # line by line there may be fewer
    vlt $v18, vseen, vroom
    vmrg $v16, vin, vz
    vadd vseen, vseen, vR.R_ONE
    sw scol, SP_SAVE(zero)
    jalr t7
    li scol, 1
    lw scol, SP_SAVE(zero)
    addiu scol, -1
    bnez scol, few
    nop
row_out:
    li t4, (SPITCH-40)<<20|7<<12|39
    WAIT_FULL t0
    mtc0 rect, COP0_DMA_SPADDR
    mtc0 rectr, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_WRITE
    xori rect, SP_RECT^SP_RECT2
row_next:
    addiu srow, 1
    bne srow, high, row
    addiu ytop, 8
sprite_next:
    addiu sprp, 8
    bne sprp, spre, sprite
    nop
    b list
    nop
masks:                              # x = 0: ends the lines that had a sprite already, elsewhere it only counts
    vne $v17, vseen, vz
    vmrg $v17, vin, vz
    vxor $v19, vin, $v17
    vand $v17, $v17, vR.R_END
    vand $v18, $v18, $v19
    vadd vcnt, vcnt, $v17
    vadd vdots, vdots, $v18
    suv vcnt.e0, SP_CNT-SP_DOTS, t1
    b row_next
    suv vdots.e0, 0, t1
around:
    move t5, tile
1:  WAIT_FULL t0
    lw t3, VP_COPY(zero)
    sll t0, t5, 5
    addu t3, t0
    mtc0 pat, COP0_DMA_SPADDR
    mtc0 t3, COP0_DMA_RAMADDR
    li t0, 31
    mtc0 t0, COP0_DMA_READ
    addu t5, high
    andi t5, 0x7ff
    addiu pat, 32
    bnez t2, 1b
    addiu t2, -1
    b pats_here
    li pat, SP_PATS

# ---- cells, from pat to dst, scol of them, t6 pixels to the right each, on the lines of v16 ----
# Two lines of a pattern are 8 bytes of two pixels; so are two lines of 8 pixels in the layer. All of it in fours: a result is there
# after 4 cycles.
cells:
    vand $v17, vup, $v16.e0
    vand $v18, vup, $v16.e2
    vand $v19, vup, $v16.e4
    vand $v20, vup, $v16.e6
    vand $v21, vlow, $v16.e1
    vand $v22, vlow, $v16.e3
    vand $v23, vlow, $v16.e5
    vand $v24, vlow, $v16.e7
    vor $v17, $v17, $v21
    vor $v18, $v18, $v22
    vor $v19, $v19, $v23
    vor $v20, $v20, $v24
1:
    lpv $v21.e0, 0, pat
    lpv $v22.e0, 8, pat
    lpv $v23.e0, 16, pat
    lpv $v24.e0, 24, pat
    vmudl $v29, $v21, vK1.e4
    vmudl $v30, $v22, vK1.e4
    vmudl $v31, $v23, vK1.e4
    vmudl $v16, $v24, vK1.e4
    vmudl $v21, $v21, vK1.e5
    vmudl $v22, $v22, vK1.e5
    vmudl $v23, $v23, vK1.e5
    vmudl $v24, $v24, vK1.e5
    vand $v29, $v29, vK1.e1
    vand $v30, $v30, vK1.e1
    vand $v31, $v31, vK1.e1
    vand $v16, $v16, vK1.e1
    vand $v21, $v21, vK1.e3
    vand $v22, $v22, vK1.e3
    vand $v23, $v23, vK1.e3
    vand $v24, $v24, vK1.e3
    vor $v21, $v21, $v29
    vor $v22, $v22, $v30
    vor $v23, $v23, $v31
    vor $v24, $v24, $v16
    vadd $v29, $v21, vK2.e0
    vadd $v30, $v22, vK2.e0
    vadd $v31, $v23, vK2.e0
    vadd $v16, $v24, vK2.e0
    ldv $v25.e0, -128, dst
    ldv $v25.e4, -88, dst
    ldv $v26.e0, -48, dst
    ldv $v26.e4, -8, dst
    ldv $v27.e0, 32, dst
    ldv $v27.e4, 72, dst
    ldv $v28.e0, 112, dst
    ldv $v28.e4, 152, dst
    vmudl $v29, $v29, vK1.e4
    vmudl $v30, $v30, vK1.e4
    vmudl $v31, $v31, vK1.e4
    vmudl $v16, $v16, vK1.e4
    vand $v29, $v29, vK2.e1
    vand $v30, $v30, vK2.e1
    vand $v31, $v31, vK2.e1
    vand $v16, $v16, vK2.e1
    vmudn $v29, $v29, vat.e0
    vmadn $v21, $v21, vK1.e7
    vmudn $v30, $v30, vat.e0
    vmadn $v22, $v22, vK1.e7
    vmudn $v31, $v31, vat.e0
    vmadn $v23, $v23, vK1.e7
    vmudn $v16, $v16, vat.e0
    vmadn $v24, $v24, vK1.e7
    vand $v29, $v25, vK2.e2       # who came first stays
    vand $v30, $v26, vK2.e2       # who came first stays
    vand $v31, $v27, vK2.e2       # who came first stays
    vand $v16, $v28, vK2.e2       # who came first stays
    vand $v21, $v21, $v17
    vand $v22, $v22, $v18
    vand $v23, $v23, $v19
    vand $v24, $v24, $v20
    vmudl $v29, $v29, vK2.e3
    vmudl $v30, $v30, vK2.e3
    vmudl $v31, $v31, vK2.e3
    vmudl $v16, $v16, vK2.e3
    vmudn $v29, $v29, vK2.e4
    vmudn $v30, $v30, vK2.e4
    vmudn $v31, $v31, vK2.e4
    vmudn $v16, $v16, vK2.e4
    vand $v29, $v29, $v21
    vand $v30, $v30, $v22
    vand $v31, $v31, $v23
    vand $v16, $v16, $v24
    vxor $v21, $v21, $v29
    vxor $v22, $v22, $v30
    vxor $v23, $v23, $v31
    vxor $v24, $v24, $v16
    vor $v25, $v25, $v21
    vor $v26, $v26, $v22
    vor $v27, $v27, $v23
    vor $v28, $v28, $v24
    addiu scol, -1
    addiu pat, 32
    sdv $v25.e0, -128, dst
    sdv $v25.e4, -88, dst
    sdv $v26.e0, -48, dst
    sdv $v26.e4, -8, dst
    sdv $v27.e0, 32, dst
    sdv $v27.e4, 72, dst
    sdv $v28.e0, 112, dst
    sdv $v28.e4, 152, dst
    bnez scol, 1b
    addu dst, t6
    jr ra
    nop
cells_v:
    vand $v17, vup, $v16.e7
    vand $v18, vup, $v16.e5
    vand $v19, vup, $v16.e3
    vand $v20, vup, $v16.e1
    vand $v21, vlow, $v16.e6
    vand $v22, vlow, $v16.e4
    vand $v23, vlow, $v16.e2
    vand $v24, vlow, $v16.e0
    vor $v17, $v17, $v21
    vor $v18, $v18, $v22
    vor $v19, $v19, $v23
    vor $v20, $v20, $v24
1:
    lpv $v21.e0, 0, pat
    lpv $v22.e0, 8, pat
    lpv $v23.e0, 16, pat
    lpv $v24.e0, 24, pat
    vmudl $v29, $v21, vK1.e4
    vmudl $v30, $v22, vK1.e4
    vmudl $v31, $v23, vK1.e4
    vmudl $v16, $v24, vK1.e4
    vmudl $v21, $v21, vK1.e5
    vmudl $v22, $v22, vK1.e5
    vmudl $v23, $v23, vK1.e5
    vmudl $v24, $v24, vK1.e5
    vand $v29, $v29, vK1.e1
    vand $v30, $v30, vK1.e1
    vand $v31, $v31, vK1.e1
    vand $v16, $v16, vK1.e1
    vand $v21, $v21, vK1.e3
    vand $v22, $v22, vK1.e3
    vand $v23, $v23, vK1.e3
    vand $v24, $v24, vK1.e3
    vor $v21, $v21, $v29
    vor $v22, $v22, $v30
    vor $v23, $v23, $v31
    vor $v24, $v24, $v16
    vadd $v29, $v21, vK2.e0
    vadd $v30, $v22, vK2.e0
    vadd $v31, $v23, vK2.e0
    vadd $v16, $v24, vK2.e0
    ldv $v25.e0, 152, dst
    ldv $v25.e4, 112, dst
    ldv $v26.e0, 72, dst
    ldv $v26.e4, 32, dst
    ldv $v27.e0, -8, dst
    ldv $v27.e4, -48, dst
    ldv $v28.e0, -88, dst
    ldv $v28.e4, -128, dst
    vmudl $v29, $v29, vK1.e4
    vmudl $v30, $v30, vK1.e4
    vmudl $v31, $v31, vK1.e4
    vmudl $v16, $v16, vK1.e4
    vand $v29, $v29, vK2.e1
    vand $v30, $v30, vK2.e1
    vand $v31, $v31, vK2.e1
    vand $v16, $v16, vK2.e1
    vmudn $v29, $v29, vat.e0
    vmadn $v21, $v21, vK1.e7
    vmudn $v30, $v30, vat.e0
    vmadn $v22, $v22, vK1.e7
    vmudn $v31, $v31, vat.e0
    vmadn $v23, $v23, vK1.e7
    vmudn $v16, $v16, vat.e0
    vmadn $v24, $v24, vK1.e7
    vand $v29, $v25, vK2.e2       # who came first stays
    vand $v30, $v26, vK2.e2       # who came first stays
    vand $v31, $v27, vK2.e2       # who came first stays
    vand $v16, $v28, vK2.e2       # who came first stays
    vand $v21, $v21, $v17
    vand $v22, $v22, $v18
    vand $v23, $v23, $v19
    vand $v24, $v24, $v20
    vmudl $v29, $v29, vK2.e3
    vmudl $v30, $v30, vK2.e3
    vmudl $v31, $v31, vK2.e3
    vmudl $v16, $v16, vK2.e3
    vmudn $v29, $v29, vK2.e4
    vmudn $v30, $v30, vK2.e4
    vmudn $v31, $v31, vK2.e4
    vmudn $v16, $v16, vK2.e4
    vand $v29, $v29, $v21
    vand $v30, $v30, $v22
    vand $v31, $v31, $v23
    vand $v16, $v16, $v24
    vxor $v21, $v21, $v29
    vxor $v22, $v22, $v30
    vxor $v23, $v23, $v31
    vxor $v24, $v24, $v16
    vor $v25, $v25, $v21
    vor $v26, $v26, $v22
    vor $v27, $v27, $v23
    vor $v28, $v28, $v24
    addiu scol, -1
    addiu pat, 32
    sdv $v25.e0, 152, dst
    sdv $v25.e4, 112, dst
    sdv $v26.e0, 72, dst
    sdv $v26.e4, 32, dst
    sdv $v27.e0, -8, dst
    sdv $v27.e4, -48, dst
    sdv $v28.e0, -88, dst
    sdv $v28.e4, -128, dst
    bnez scol, 1b
    addu dst, t6
    jr ra
    nop
cells_h:
    vand $v17, vup, $v16.e0
    vand $v18, vup, $v16.e2
    vand $v19, vup, $v16.e4
    vand $v20, vup, $v16.e6
    vand $v21, vlow, $v16.e1
    vand $v22, vlow, $v16.e3
    vand $v23, vlow, $v16.e5
    vand $v24, vlow, $v16.e7
    vor $v17, $v17, $v21
    vor $v18, $v18, $v22
    vor $v19, $v19, $v23
    vor $v20, $v20, $v24
    vne $v16, veven, vz             # (for the vmrg below)
1:
    lpv $v21.e0, 0, pat
    lpv $v22.e0, 8, pat
    lpv $v23.e0, 16, pat
    lpv $v24.e0, 24, pat
    vand $v29, $v21, vK1.e1
    vand $v30, $v22, vK1.e1
    vand $v31, $v23, vK1.e1
    vand $v16, $v24, vK1.e1
    vmudl $v21, $v21, vK1.e6
    vmudl $v22, $v22, vK1.e6
    vmudl $v23, $v23, vK1.e6
    vmudl $v24, $v24, vK1.e6
    vor $v21, $v21, $v29
    vor $v22, $v22, $v30
    vor $v23, $v23, $v31
    vor $v24, $v24, $v16
    vor $v29, vz, $v21.q1
    vor $v30, vz, $v22.q1
    vor $v31, vz, $v23.q1
    vor $v16, vz, $v24.q1
    vmrg $v21, $v29, $v21.q0
    vmrg $v22, $v30, $v22.q0
    vmrg $v23, $v31, $v23.q0
    vmrg $v24, $v16, $v24.q0
    vadd $v29, $v21, vK2.e0
    vadd $v30, $v22, vK2.e0
    vadd $v31, $v23, vK2.e0
    vadd $v16, $v24, vK2.e0
    llv $v25.e0, -124, dst
    llv $v25.e2, -128, dst
    llv $v25.e4, -84, dst
    llv $v25.e6, -88, dst
    llv $v26.e0, -44, dst
    llv $v26.e2, -48, dst
    llv $v26.e4, -4, dst
    llv $v26.e6, -8, dst
    llv $v27.e0, 36, dst
    llv $v27.e2, 32, dst
    llv $v27.e4, 76, dst
    llv $v27.e6, 72, dst
    llv $v28.e0, 116, dst
    llv $v28.e2, 112, dst
    llv $v28.e4, 156, dst
    llv $v28.e6, 152, dst
    vmudl $v29, $v29, vK1.e4
    vmudl $v30, $v30, vK1.e4
    vmudl $v31, $v31, vK1.e4
    vmudl $v16, $v16, vK1.e4
    vand $v29, $v29, vK2.e1
    vand $v30, $v30, vK2.e1
    vand $v31, $v31, vK2.e1
    vand $v16, $v16, vK2.e1
    vmudn $v29, $v29, vat.e0
    vmadn $v21, $v21, vK1.e7
    vmudn $v30, $v30, vat.e0
    vmadn $v22, $v22, vK1.e7
    vmudn $v31, $v31, vat.e0
    vmadn $v23, $v23, vK1.e7
    vmudn $v16, $v16, vat.e0
    vmadn $v24, $v24, vK1.e7
    vand $v29, $v25, vK2.e2       # who came first stays
    vand $v30, $v26, vK2.e2       # who came first stays
    vand $v31, $v27, vK2.e2       # who came first stays
    vand $v16, $v28, vK2.e2       # who came first stays
    vand $v21, $v21, $v17
    vand $v22, $v22, $v18
    vand $v23, $v23, $v19
    vand $v24, $v24, $v20
    vmudl $v29, $v29, vK2.e3
    vmudl $v30, $v30, vK2.e3
    vmudl $v31, $v31, vK2.e3
    vmudl $v16, $v16, vK2.e3
    vmudn $v29, $v29, vK2.e4
    vmudn $v30, $v30, vK2.e4
    vmudn $v31, $v31, vK2.e4
    vmudn $v16, $v16, vK2.e4
    vand $v29, $v29, $v21
    vand $v30, $v30, $v22
    vand $v31, $v31, $v23
    vand $v16, $v16, $v24
    vxor $v21, $v21, $v29
    vxor $v22, $v22, $v30
    vxor $v23, $v23, $v31
    vxor $v24, $v24, $v16
    vor $v25, $v25, $v21
    vor $v26, $v26, $v22
    vor $v27, $v27, $v23
    vor $v28, $v28, $v24
    addiu scol, -1
    addiu pat, 32
    slv $v25.e0, -124, dst
    slv $v25.e2, -128, dst
    slv $v25.e4, -84, dst
    slv $v25.e6, -88, dst
    slv $v26.e0, -44, dst
    slv $v26.e2, -48, dst
    slv $v26.e4, -4, dst
    slv $v26.e6, -8, dst
    slv $v27.e0, 36, dst
    slv $v27.e2, 32, dst
    slv $v27.e4, 76, dst
    slv $v27.e6, 72, dst
    slv $v28.e0, 116, dst
    slv $v28.e2, 112, dst
    slv $v28.e4, 156, dst
    slv $v28.e6, 152, dst
    bnez scol, 1b
    addu dst, t6
    jr ra
    nop
cells_hv:
    vand $v17, vup, $v16.e7
    vand $v18, vup, $v16.e5
    vand $v19, vup, $v16.e3
    vand $v20, vup, $v16.e1
    vand $v21, vlow, $v16.e6
    vand $v22, vlow, $v16.e4
    vand $v23, vlow, $v16.e2
    vand $v24, vlow, $v16.e0
    vor $v17, $v17, $v21
    vor $v18, $v18, $v22
    vor $v19, $v19, $v23
    vor $v20, $v20, $v24
    vne $v16, veven, vz             # (for the vmrg below)
1:
    lpv $v21.e0, 0, pat
    lpv $v22.e0, 8, pat
    lpv $v23.e0, 16, pat
    lpv $v24.e0, 24, pat
    vand $v29, $v21, vK1.e1
    vand $v30, $v22, vK1.e1
    vand $v31, $v23, vK1.e1
    vand $v16, $v24, vK1.e1
    vmudl $v21, $v21, vK1.e6
    vmudl $v22, $v22, vK1.e6
    vmudl $v23, $v23, vK1.e6
    vmudl $v24, $v24, vK1.e6
    vor $v21, $v21, $v29
    vor $v22, $v22, $v30
    vor $v23, $v23, $v31
    vor $v24, $v24, $v16
    vor $v29, vz, $v21.q1
    vor $v30, vz, $v22.q1
    vor $v31, vz, $v23.q1
    vor $v16, vz, $v24.q1
    vmrg $v21, $v29, $v21.q0
    vmrg $v22, $v30, $v22.q0
    vmrg $v23, $v31, $v23.q0
    vmrg $v24, $v16, $v24.q0
    vadd $v29, $v21, vK2.e0
    vadd $v30, $v22, vK2.e0
    vadd $v31, $v23, vK2.e0
    vadd $v16, $v24, vK2.e0
    llv $v25.e0, 156, dst
    llv $v25.e2, 152, dst
    llv $v25.e4, 116, dst
    llv $v25.e6, 112, dst
    llv $v26.e0, 76, dst
    llv $v26.e2, 72, dst
    llv $v26.e4, 36, dst
    llv $v26.e6, 32, dst
    llv $v27.e0, -4, dst
    llv $v27.e2, -8, dst
    llv $v27.e4, -44, dst
    llv $v27.e6, -48, dst
    llv $v28.e0, -84, dst
    llv $v28.e2, -88, dst
    llv $v28.e4, -124, dst
    llv $v28.e6, -128, dst
    vmudl $v29, $v29, vK1.e4
    vmudl $v30, $v30, vK1.e4
    vmudl $v31, $v31, vK1.e4
    vmudl $v16, $v16, vK1.e4
    vand $v29, $v29, vK2.e1
    vand $v30, $v30, vK2.e1
    vand $v31, $v31, vK2.e1
    vand $v16, $v16, vK2.e1
    vmudn $v29, $v29, vat.e0
    vmadn $v21, $v21, vK1.e7
    vmudn $v30, $v30, vat.e0
    vmadn $v22, $v22, vK1.e7
    vmudn $v31, $v31, vat.e0
    vmadn $v23, $v23, vK1.e7
    vmudn $v16, $v16, vat.e0
    vmadn $v24, $v24, vK1.e7
    vand $v29, $v25, vK2.e2       # who came first stays
    vand $v30, $v26, vK2.e2       # who came first stays
    vand $v31, $v27, vK2.e2       # who came first stays
    vand $v16, $v28, vK2.e2       # who came first stays
    vand $v21, $v21, $v17
    vand $v22, $v22, $v18
    vand $v23, $v23, $v19
    vand $v24, $v24, $v20
    vmudl $v29, $v29, vK2.e3
    vmudl $v30, $v30, vK2.e3
    vmudl $v31, $v31, vK2.e3
    vmudl $v16, $v16, vK2.e3
    vmudn $v29, $v29, vK2.e4
    vmudn $v30, $v30, vK2.e4
    vmudn $v31, $v31, vK2.e4
    vmudn $v16, $v16, vK2.e4
    vand $v29, $v29, $v21
    vand $v30, $v30, $v22
    vand $v31, $v31, $v23
    vand $v16, $v16, $v24
    vxor $v21, $v21, $v29
    vxor $v22, $v22, $v30
    vxor $v23, $v23, $v31
    vxor $v24, $v24, $v16
    vor $v25, $v25, $v21
    vor $v26, $v26, $v22
    vor $v27, $v27, $v23
    vor $v28, $v28, $v24
    addiu scol, -1
    addiu pat, 32
    slv $v25.e0, 156, dst
    slv $v25.e2, 152, dst
    slv $v25.e4, 116, dst
    slv $v25.e6, 112, dst
    slv $v26.e0, 76, dst
    slv $v26.e2, 72, dst
    slv $v26.e4, 36, dst
    slv $v26.e6, 32, dst
    slv $v27.e0, -4, dst
    slv $v27.e2, -8, dst
    slv $v27.e4, -44, dst
    slv $v27.e6, -48, dst
    slv $v28.e0, -84, dst
    slv $v28.e2, -88, dst
    slv $v28.e4, -124, dst
    slv $v28.e6, -128, dst
    bnez scol, 1b
    addu dst, t6
    jr ra
    nop

# ---- on to the planes ----
done:
    li t0, SP_SOON-2
    lqv $v16, 0x00, t0
    lqv $v17, 0x10, t0
    lqv $v18, 0x20, t0
    lqv $v19, 0x30, t0
    li t0, VP_SOON-2
    sqv $v16, 0x00, t0
    sqv $v17, 0x10, t0
    sqv $v18, 0x20, t0
    sqv $v19, 0x30, t0
    WAIT_IDLE t0
    lw s0, VP_VDP(zero)
    li t3, 0xFE0-1
    j load
    li t2, 0x1000
    .org 0xFE0
load:                               # as in rsp_plan.S
    mtc0 t2, COP0_DMA_SPADDR
    mtc0 s0, COP0_DMA_RAMADDR
    mtc0 t3, COP0_DMA_READ
9:  mfc0 t0, COP0_DMA_BUSY
    bnez t0, 9b
    nop
    j _start
    nop

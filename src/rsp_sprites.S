############################################################
# Draws the sprites into a layer of their own, and loads rsp_vdp.S, which puts it over the planes.
# One sprite after the other, as they come in the list, 8 lines of it at a time: the pixels of the layer under it are fetched, the
# sprite goes behind what is there already, and they are put back. The next 8 lines' pixels are on their way meanwhile. How many sprites and cells each line has had is kept in tables,
# for what the video chip leaves out when a line is full.
# A pixel is P O CC cccc: priority, opaque, palette, colour; 0 where nothing is.
############################################################
#include <rsp.inc>
#include "vdpr.h"
#include "opt.inc"
    .set noat

    .data
    .org VDATA
    .align 3

    .text
#define vz    $v00
#define vK1   $v01          /* 0xF000, 0x0F00, 0x00F0, 0x000F, 0x1000, 0x0100, 16, 1    (rsp_vdp.S) */
#define vK2   $v02          /* 0x0F0F, 0x0101, 0x4040, 0x0400, 0x00FF, 0x1010, 7, 0xFFFF */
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
#define vat   $v13          /* attributes / 16 */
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
#define patrow a1           /* the patterns of these 8 lines */
#define rectr  a2
#define dst    a3
#define pat    v0
#define scol   v1
#define slo    t8           /* as lfrom and lto, for the sprite */
#define shi    t9
#define rend   t8           /* (after that:) the row after the last one */
#define dstoff t9           /* where in rect the first cell goes */
#define step   t6           /* to the next cell, 8 or -8, */
#define patstep sp          /* and its pattern */
#define way    t7
#define first  AT
#define AT     $1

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

# What the lines of the tables at t1 (first: v16) get of this sprite: vin the lines that take it, v18 so many cells (v19: there not all)
.macro COUNT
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
    vand $v18, $v18, vin
.endm

    .globl _start
_start:
    vxor vz, vz, vz
    li t0, VK1
    lqv vK1, 0x00, t0
    lqv vK2, 0x10, t0
    li t1, 0x1010
    mtc2 t1, vK2.e5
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
    srl t0, 4
    mtc2 t0, vat.e0
    # from which 8 lines of it to which
    subu srow, slo, sy
    bgtz srow, 1f
    sra srow, 3
    li srow, 0
1:  subu rend, shi, sy
    addiu rend, 7
    sra rend, 3
    slt t0, high, rend
    beqz t0, 1f
    sll ytop, srow, 3
    move rend, high
1:  slt t0, srow, rend
    beqz t0, sprite_next
    addu ytop, sy
    li t2, -128
    beq sx, t2, masks
    lw t3, VP_WIDTH(zero)
    slt t2, sx, t3
    beqz t2, unseen
    sll t4, wide, 3
    addu t4, sx                     # the pixel after the last
    blez t4, unseen
    # the patterns, all of them: they are counted down first, then across
    andi t0, attr, 0x7ff
    sll patstep, high, 5
    addiu t2, wide, -1
    li t1, 0
1:  addu t1, patstep
    bnez t2, 1b
    addiu t2, -1
    sll t0, 5
    lw t3, VP_COPY(zero)
    addu t5, t0, t1
    addu t3, t0
    li t2, SP_PATS
    WAIT_FULL t0
    mtc0 t2, COP0_DMA_SPADDR
    mtc0 t3, COP0_DMA_RAMADDR
    lui t0, 1
    subu t5, t0
    bgtz t5, around                 # (over the end of the video memory)
    addiu t1, -1
    mtc0 t1, COP0_DMA_READ
pats_here:
    # who puts the lines together wants to know which 32 pixels may have some
    sra t1, sx, 5
    bgez t1, 1f
    addiu t2, t4, -1
    li t1, 0
1:  srl t2, 5
    li t3, 2
    sllv t3, t3, t2
    li t4, 1
    sllv t4, t4, t1
    subu t3, t4
    addiu t1, ytop, 8
    srl t1, 3
    sll t1, 1
    subu t2, rend, srow
    sll t2, 1
    addu t2, t1
    andi t0, ytop, 7                # (one more if they don't begin with a strip)
    beqz t0, 2f
    nop
    addiu t2, 2
2:  lhu t0, SP_SOON-2(t1)
    addiu t1, 2
    or t0, t3
    bne t1, t2, 2b
    sh t0, SP_SOON-4(t1)
    # where it goes
    sll rectr, ytop, 8              # x SPITCH
    sll t1, ytop, 7
    addu rectr, t1
    addu rectr, layer
    addu rectr, sx
    andi dstoff, sx, 7
    subu rectr, dstoff
    addiu dstoff, 128               # (in reach of all offsets)
    andi t1, attr, 0x800            # mirrored: from the right to the left
    beqz t1, 1f
    li step, 8
    addiu t0, wide, -1
    sll t0, 3
    addu dstoff, t0
    li step, -8
1:  andi t2, attr, 0x1800
    srl t2, 9                       # 4 or 8: which way
    lw way, SP_WAYS(t2)
    sll patrow, srow, 5
    andi t2, attr, 0x1000
    beqz t2, 1f
    addiu patrow, SP_PATS
    subu patrow, high, srow
    sll patrow, 5
    addiu patrow, SP_PATS-32
1:  li first, 1
    li t4, (SPITCH-40)<<20|7<<12|39
    WAIT_FULL t0
    mtc0 rect, COP0_DMA_SPADDR
    mtc0 rectr, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_READ
row:                                # 8 lines
    addiu t1, ytop, SP_DOTS+8
    mtc2 ytop, $v16.e0
#ifdef PLAIN
    OPT_BEGIN count, 0xfffe0000, 0
    COUNT
    vadd vdots, vdots, $v18
    vor vseen, vseen, vin
    vne $v17, vin, vz
    cfc2 t2, COP2_CTRL_VCC
    suv vcnt.e0, SP_CNT-SP_DOTS, t1
    suv vdots.e0, 0, t1
    suv vseen.e0, SP_SEEN-SP_DOTS, t1
    vne $v17, $v19, vz
    cfc2 t3, COP2_CTRL_VCC
    OPT_END count
#else
#include "../rsp/opt/rsp_sprites_count.inc"
#endif
    # The next 8 lines are asked for before these are made. Two copies can be under way, and they run one after the other: when
    # there is room again behind those lines, the ones for now have come.
    addiu srow, 1
    beq srow, rend, 1f
    addiu ytop, 8
    xori t5, rect, SP_RECT^SP_RECT2
    addiu t1, rectr, SPITCH*8
    WAIT_FULL t0
    mtc0 t5, COP0_DMA_SPADDR
    mtc0 t1, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_READ
    beqz first, 2f
    andi t2, 0xff
    b 3f
    nop
1:  beqz first, 3f
    andi t2, 0xff
    WAIT_IDLE t0
3:  WAIT_FULL t0
2:  li first, 0
    beqz t2, row_out
    andi t3, 0xff
    addu dst, rect, dstoff
    move pat, patrow
    vor $v16, vz, vin
    move scol, wide
    bnez t3, few                    # some lines don't take all of it
    vxor vseen, vseen, vseen        # columns before this one
    jalr way
    nop
row_out:
    WAIT_FULL t0
    mtc0 rect, COP0_DMA_SPADDR
    mtc0 rectr, COP0_DMA_RAMADDR
    mtc0 t4, COP0_DMA_WRITE
    xori rect, SP_RECT^SP_RECT2
    addiu rectr, SPITCH*8
    andi t0, attr, 0x1000
    beqz t0, 1f
    addiu patrow, 32
    addiu patrow, -64
1:  bne srow, rend, row
    nop
sprite_next:
    addiu sprp, 8
    bne sprp, spre, sprite
    nop
    b list
    nop
few:                                # line by line there may be fewer
    vlt $v18, vseen, vroom
    vmrg $v16, vin, vz
    vadd vseen, vseen, vR.R_ONE
    sw scol, SP_SAVE(zero)
    jalr way
    li scol, 1
    lw scol, SP_SAVE(zero)
    addiu scol, -1
    bnez scol, few
    nop
    b row_out
    nop
unseen:                             # beside the picture: only counts
    addiu t1, ytop, SP_DOTS+8
    mtc2 ytop, $v16.e0
    COUNT
    vadd vdots, vdots, $v18
    vor vseen, vseen, vin
    b count_out
    suv vseen.e0, SP_SEEN-SP_DOTS, t1
masks:                              # x = 0: ends the lines that had a sprite already, elsewhere it only counts
    addiu t1, ytop, SP_DOTS+8
    mtc2 ytop, $v16.e0
    COUNT
    vne $v17, vseen, vz
    vmrg $v17, vin, vz
    vxor $v19, vin, $v17
    vand $v17, $v17, vR.R_END
    vand $v18, $v18, $v19
    vadd vcnt, vcnt, $v17
    vadd vdots, vdots, $v18
count_out:
    addiu srow, 1
    suv vcnt.e0, SP_CNT-SP_DOTS, t1
    suv vdots.e0, 0, t1
    beq srow, rend, sprite_next
    addiu ytop, 8
    li t2, -128
    beq sx, t2, masks
    nop
    b unseen
    nop
around:                             # t5: so many bytes of them are at the beginning
    subu t1, t5
    mtc0 t1, COP0_DMA_READ
    addiu t1, SP_PATS+1
    lw t3, VP_COPY(zero)
    WAIT_FULL t0
    mtc0 t1, COP0_DMA_SPADDR
    mtc0 t3, COP0_DMA_RAMADDR
    addiu t5, -1
    b pats_here
    mtc0 t5, COP0_DMA_READ

# ---- cells, from pat to dst, scol of them, step pixels to the right each, on the lines of v16 ----
# Two lines of a pattern are 8 bytes of two pixels; so are two lines of 8 pixels in the layer.
.macro TWO m, x, y, z, from, a, b, mirror      # two lines: m where they are, x pixels, y the layer's, z for work
    lpv \x\().e0, \from, pat
    .if \mirror
    vand \z, \x, vK1.e1
    vmudl \x, \x, vK1.e6
    vor \x, \x, \z
    vor \z, vz, \x\().q1
    vmrg \x, \z, \x\().q0           # (VCC: every other lane)
    llv \y\().e0, \a+4, dst
    llv \y\().e2, \a, dst
    llv \y\().e4, \b+4, dst
    llv \y\().e6, \b, dst
    .else
    vand \z, \x, vK1.e0
    vand \x, \x, vK1.e1
    vmudl \z, \z, vK1.e4
    vmadl \x, \x, vK1.e5
    ldv \y\().e0, \a, dst
    ldv \y\().e4, \b, dst
    .endif
    vadd \z, \x, vK2.e0             # colour 0 stays below 16
    vand \z, \z, vK2.e5
    vmudn \z, \z, vat.e0            # the attributes, where there is something
    vmadn \x, \x, vK1.e7
    vand \z, \y, vK2.e2             # who came first stays
    vand \x, \x, \m
    vmudl \z, \z, vK2.e3
    vmudn \z, \z, vK2.e4
    vand \z, \z, \x
    vxor \x, \x, \z
    vor \y, \y, \x
    .if \mirror
    slv \y\().e0, \a+4, dst
    slv \y\().e2, \a, dst
    slv \y\().e4, \b+4, dst
    slv \y\().e6, \b, dst
    .else
    sdv \y\().e0, \a, dst
    sdv \y\().e4, \b, dst
    .endif
.endm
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
#ifdef PLAIN
    OPT_BEGIN cells, 0xffe10600, 0
    TWO $v17, $v21, $v25, $v29, 0, -128, -88, 0
    TWO $v18, $v22, $v26, $v30, 8, -48, -8, 0
    TWO $v19, $v23, $v27, $v31, 16, 32, 72, 0
    TWO $v20, $v24, $v28, $v16, 24, 112, 152, 0
    OPT_END cells
#else
#include "../rsp/opt/rsp_sprites_cells.inc"
#endif
    addiu scol, -1
    addu pat, patstep
    bnez scol, 1b
    addu dst, step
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
#ifdef PLAIN
    OPT_BEGIN cells_v, 0xffe10600, 0
    TWO $v17, $v21, $v25, $v29, 0, 152, 112, 0
    TWO $v18, $v22, $v26, $v30, 8, 72, 32, 0
    TWO $v19, $v23, $v27, $v31, 16, -8, -48, 0
    TWO $v20, $v24, $v28, $v16, 24, -88, -128, 0
    OPT_END cells_v
#else
#include "../rsp/opt/rsp_sprites_cells_v.inc"
#endif
    addiu scol, -1
    addu pat, patstep
    bnez scol, 1b
    addu dst, step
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
    vne $v16, veven, vz
1:
#ifdef PLAIN
    OPT_BEGIN cells_h, 0xffe10600, 0
    TWO $v17, $v21, $v25, $v29, 0, -128, -88, 1
    TWO $v18, $v22, $v26, $v30, 8, -48, -8, 1
    TWO $v19, $v23, $v27, $v31, 16, 32, 72, 1
    TWO $v20, $v24, $v28, $v16, 24, 112, 152, 1
    OPT_END cells_h
#else
#include "../rsp/opt/rsp_sprites_cells_h.inc"
#endif
    addiu scol, -1
    addu pat, patstep
    bnez scol, 1b
    addu dst, step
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
    vne $v16, veven, vz
1:
#ifdef PLAIN
    OPT_BEGIN cells_hv, 0xffe10600, 0
    TWO $v17, $v21, $v25, $v29, 0, 152, 112, 1
    TWO $v18, $v22, $v26, $v30, 8, 72, 32, 1
    TWO $v19, $v23, $v27, $v31, 16, -8, -48, 1
    TWO $v20, $v24, $v28, $v16, 24, -88, -128, 1
    OPT_END cells_hv
#else
#include "../rsp/opt/rsp_sprites_cells_hv.inc"
#endif
    addiu scol, -1
    addu pat, patstep
    bnez scol, 1b
    addu dst, step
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

############################################################
# The FM chip's synthesis on the RSP: six channels of four operators, one lane per channel.
# It does what src/fmref.c does, bit for bit. State and commands: src/fm.h.
#
# Two operators run side by side (S1 with S3, then S2 with S4), so that the table
# lookups of one fill the other's waits.
############################################################
#include <rsp.inc>
#include "fm.h"

#define CMDS    0xD80       /* 32 words from the command list */
#define OUTB    0xE00       /* 32 stereo samples */
#define DACB    0xE80       /* 32 samples: channel 6's DAC and the PSG */

    .data
    .org 0
STATE:      .space FM_STATE_SIZE
# given by the CPU
P_CMD:      .long 0         # RDRAM addresses: commands, output, DAC samples, saved state
P_OUT:      .long 0
P_DAC:      .long 0
P_STATE:    .long 0
#include "../rsp/fm_tables.inc"
    .org CMDS
    .space 128+128+128
    .align 4
K:      .half 0x0800, 0xFFFE, 0x03FE, 0x0400, 0x01FE, 0x1FFE, 2, 0x03FF
KP:     .half 0x1000, 0x0800, 0x0400, 0x0200, 0x2000, 256, 16, 4
KM:     .half 0xFFE0, 0x3FFF, 0x0200, 20, 8, 0x0080, 0x7F00, 0x0100
ONE:    .half 1, 1, 1, 1, 1, 1, 1, 1
LOP:    .half 4, 4, 4, 4, 4, 4, 0, 0
LON:    .half -4, -4, -4, -4, -4, -4, 0, 0
K16:    .half 16, 0x03F0
KEEP:   .long 0, 0, 0
IXBUF:  .space 128
/* the same places as offsets from register zero: DMEM wraps around at 0x1000 */
#define LOP_    (0xF40-0x1000)
#define LON_    (0xF50-0x1000)
#define K16_    (0xF60-0x1000)
#define IX      (0xF70-0x1000)
#define IX2     (0xFB0-0x1000)
#define IXBUF_  0xF70
#define ph0 $v04
#define ph1 $v05
#define ph2 $v06
#define ph3 $v07
#define vKQ m3
#define DUMMY   0xFFC       /* a free word */

    .text
#define vz    $v00
#define vK    $v01
#define vKP   $v02
#define vKM   $v03
#define ph1h  $v04
#define ph1l  $v05
#define ph3h  $v06
#define ph3l  $v07
#define ph2h  $v08
#define ph2l  $v09
#define ph4h  $v10
#define ph4l  $v11
#define o1    $v12
#define o1b   $v13
#define o2    $v14
#define o4    $v15
#define s3v   $v16
#define pa    $v17
#define pb    $v18
#define xa    $v19
#define xb    $v20
#define la_   $v21
#define lb_   $v22
#define ra_   $v23
#define rb_   $v24
#define ta    $v25
#define tb    $v26
#define m0    $v27
#define m1    $v28
#define m2    $v29
#define m3    $v30
#define one   $v31
/* MIX: as long as there are registers the ladder shares them */
#define mx0   $v17
#define mx1   $v18
#define mx2   $v25
#define mx3   $v26
#define mx4   $v27
#define mx5   $v28
#define mx6   $v29

#define cmdp  s0
#define outp  s1
#define dacp  s2
#define left  s3
#define eg3   s4
#define cmdw  s5
#define row     cmdw        /* during a run */
#define changed cmdw
#define r0 t5
#define r1 v0
#define r2 v1
#define r3 a0
#define r4 a1
#define r5 a2
#define r6 a3
#define r7 t0
#define r8 t1
#define r9 t2
#define r10 t3
#define r11 t4
    .set noat

# two operators: phases pa, pb (twice the position in the wave) and levels at e_a, e_b (FM_ENV)
# The table addresses go through DMEM (ix, 64 bytes): mfc2 in a row would stall.
.macro GATHER vr, at, x0, x1, x2, x3, x4, x5
    lhu \x0, (\at+0)(zero)
    lhu \x1, (\at+2)(zero)
    lhu \x2, (\at+4)(zero)
    lhu \x3, (\at+6)(zero)
    lhu \x4, (\at+8)(zero)
    lhu \x5, (\at+10)(zero)
    lsv \vr\().e0, 0, \x0
    lsv \vr\().e1, 0, \x1
    lsv \vr\().e2, 0, \x2
    lsv \vr\().e3, 0, \x3
    lsv \vr\().e4, 0, \x4
    lsv \vr\().e5, 0, \x5
.endm
.macro OPS e_a, e_b, va, vb, ix
    lqv m2, \e_a, zero
    lqv m3, \e_b, zero
    vand xa, pa, vK.e2
    vand xb, pb, vK.e2
    vand pa, pa, vK.e3      # the sign of the half wave
    vand pb, pb, vK.e3
    vor xa, xa, vK.e3
    vor xb, xb, vK.e3
    sqv xa, \ix+0, zero
    sqv xb, \ix+16, zero
    GATHER $v21, \ix+0, v0, v1, a0, a1, a2, a3
    GATHER $v22, \ix+16, t0, t1, t2, t3, t4, t5
    vadd la_, la_, m2
    vadd lb_, lb_, m3
    vlt la_, la_, vK.e5
    vlt lb_, lb_, vK.e5
    vand xa, la_, vK.e4
    vand xb, lb_, vK.e4
    vor xa, xa, vK.e0
    vor xb, xb, vK.e0
    sqv xa, \ix+32, zero
    sqv xb, \ix+48, zero
    GATHER $v19, \ix+32, t6, t7, t8, t9, k0, k1
    GATHER $v20, \ix+48, gp, fp, s6, s7, ra, sp
    # 2 to the power of 15 - (level >> 8), bit by bit
    vand ta, la_, vKP.e0
    vand tb, lb_, vKP.e0
    vand m0, la_, vKP.e1
    vand m1, lb_, vKP.e1
    vand m2, la_, vKP.e2
    vand m3, lb_, vKP.e2
    vne ta, ta, vz
    vmrg ra_, one, vKP.e5
    vne tb, tb, vz
    vmrg rb_, one, vKP.e5
    vne m0, m0, vz
    vmrg m0, one, vKP.e6
    vne m1, m1, vz
    vmrg m1, one, vKP.e6
    vne m2, m2, vz
    vmrg m2, one, vKP.e7
    vne m3, m3, vz
    vmrg m3, one, vKP.e7
    vand ta, la_, vKP.e3
    vand tb, lb_, vKP.e3
    vne ta, ta, vz
    vmrg ta, one, vK.e6
    vne tb, tb, vz
    vmrg tb, one, vK.e6
    vmudn ra_, ra_, m0
    vmudn rb_, rb_, m1
    vmudn m2, m2, ta
    vmudn m3, m3, tb
    vmudn ra_, ra_, m2
    vmudn rb_, rb_, m3
    vmudl xa, xa, ra_
    vmudl xb, xb, rb_
    vsub ta, vz, xa
    vsub tb, vz, xb
    veq pa, pa, vz
    vmrg \va, xa, ta
    veq pb, pb, vz
    vmrg \vb, xb, tb
.endm

# the channels of one sample from o1, s3v, o2, o4: 9 bits each, added with a ceiling
.macro MIX
    vand mx0, o1, vKM.e0
    lqv mx4, FM_C1, zero
    vand mx1, s3v, vKM.e0
    lqv mx5, FM_C3, zero
    vand mx2, o2, vKM.e0
    lqv mx6, FM_C2, zero
    vand mx3, o4, vKM.e0
    vand mx0, mx0, mx4
    vand mx1, mx1, mx5
    vand mx2, mx2, mx6
    vmudn mx3, mx3, vKP.e7
    vmudn mx0, mx0, vKP.e7
    vmudn mx1, mx1, vKP.e7
    vmudn mx2, mx2, vKP.e7
    lsv mx4.e5, 0, dacp
    lqv mx5, FM_DACEN, zero
    vadd mx0, mx0, mx1
    vadd mx0, mx0, mx2
    vadd mx0, mx0, mx3
    vne mx5, mx5, vz
    vmrg mx0, mx4, mx0              # or the DAC's sample
    vmudm mx0, mx0, vKM.e2          # >> 7
    lqv mx1, LOP_, zero
    lqv mx2, LON_, zero
    lqv mx4, FM_PANL, zero
    lqv mx5, FM_PANR, zero
    vlt mx6, mx0, vz
    vmrg mx3, mx2, mx1              # -4 or 4: the DAC's crossover step
    vmrg mx6, one, vz               # 1 where below 0
    vadd mx0, mx0, mx6
    vand mx4, mx4, mx0
    vand mx5, mx5, mx0
    vadd mx4, mx4, mx3
    vadd mx5, mx5, mx3
    vadd mx4, mx4, mx4.q1
    vadd mx5, mx5, mx5.q1
    vadd mx4, mx4, mx4.h2
    vadd mx5, mx5, mx5.h2
    vadd mx4, mx4, mx4.e4
    vadd mx5, mx5, mx5.e4
    vmudn mx4, mx4, vKM.e3
    vmudn mx5, mx5, vKM.e3
    lsv mx1.e0, 2, dacp             # the PSG, in the middle
    vadd mx4, mx4, mx1.e0
    vadd mx5, mx5, mx1.e0
    ssv mx4.e0, 0, outp
    ssv mx5.e0, 2, outp
.endm
.macro TICKG g, vr, lev, tl, env
    li r0, FM_CUR+(8*\g)
    lpv m0, 0, r0
    vmudl m0, m0, vKP.e5
    vadd m0, m0, m3.e0
    sqv m0, IX+(16*\g), zero
    vand ta, vz, vz
    lhu r1, (IX+(16*\g)+0)(zero)
    lhu r2, (IX+(16*\g)+2)(zero)
    lhu r3, (IX+(16*\g)+4)(zero)
    lhu r4, (IX+(16*\g)+6)(zero)
    lhu r5, (IX+(16*\g)+8)(zero)
    lhu r6, (IX+(16*\g)+10)(zero)
    lbv ta.b0, 0, r1                # m << 8
    lbv ta.b2, 0, r2
    lbv ta.b4, 0, r3
    lbv ta.b6, 0, r4
    lbv ta.b8, 0, r5
    lbv ta.b10, 0, r6
    li r0, FM_STATE+(8*\g)
    lpv m1, 0, r0
    li r0, FM_SL+(8*\g)
    lpv m2, 0, r0
    lqv la_, \lev, zero
    lqv pa, \tl, zero
    vnor xa, la_, vz                # ~level
    vmudn lb_, ta, vKM.e4           # m << 11
    vmudl tb, ta, vKM.e5            # m >> 1
    vmudm xa, xa, lb_
    vadd xb, la_, tb                # decay, sustain, release
    vadd xa, xa, la_                # attack
    vge xa, xa, vz
    veq rb_, xa, vz
    vmrg rb_, one, vz               # attack is over
    vmudn tb, xb, vKP.e6
    vand tb, tb, vKM.e6
    veq tb, tb, m2
    vmrg tb, one, vz
    veq ra_, m1, vKM.e7
    vmrg tb, tb, vz                 # decay has reached the sustain level
    vlt ra_, xb, vKQ.e1
    vmrg xb, xb, vK.e7              # from 0x3f0 on it is silent
    veq ra_, m1, vz
    vmrg xa, xa, xb
    vmrg rb_, rb_, tb
    vne ra_, ta, vz
    vmrg la_, xa, la_
    vmrg \vr, rb_, vz
    sqv la_, \lev, zero
    sqv \vr, IX2+(16*\g), zero       # 1 where the state changes
    vadd pa, pa, la_
    vlt pa, pa, vK.e7
    vmudn pa, pa, vKM.e4
    sqv pa, \env, zero
.endm
#include "opt.inc"

    .globl _start
_start:
    j expand
    lw s4, FM_LISTS+12(zero)
expanded:
    # the state comes in
    lw r0, %lo(P_STATE)
    li r1, FM_STATE_SIZE-1
    mtc0 zero, COP0_DMA_SPADDR
    mtc0 r0, COP0_DMA_RAMADDR
    mtc0 r1, COP0_DMA_READ
    vxor vz, vz, vz
    li r2, %lo(K)
    lqv vK, 0x00, r2
    lqv vKP, 0x10, r2
    lqv vKM, 0x20, r2
    lqv one, 0x30, r2
    li cmdp, CMDS+128
    li outp, OUTB
    li dacp, DACB
    jal load_dac
    nop
    jal wait_dma
    nop
    lhu eg3, FM_EGCNT+2(zero)
    li r1, FM_OUT1
    lqv o1, 0x00, r1
    lqv o1b, 0x10, r1
    lqv o2, 0x20, r1

next_cmd:
    andi r0, cmdp, 0x7f
    bnez r0, 1f
    li r1, CMDS+128
    bne cmdp, r1, 1f        # CMDS itself is also a multiple of 128
    lw r2, %lo(P_CMD)
    li cmdp, CMDS
    mtc0 cmdp, COP0_DMA_SPADDR
    mtc0 r2, COP0_DMA_RAMADDR
    li r1, 127
    mtc0 r1, COP0_DMA_READ
    addiu r2, 128
    jal wait_dma
    sw r2, %lo(P_CMD)
1:  lw cmdw, 0(cmdp)
    addiu cmdp, 4
    bltz cmdw, done
    sll r0, cmdw, 1
    bltz r0, run            # FMC_RUN
    sll r0, r0, 1
    bltz r0, reload
    sll r0, r0, 1
    srl r1, cmdw, 16
    bltz r0, 2f
    andi r1, 0xfff
    j next_cmd
    sh cmdw, 0(r1)
2:  j next_cmd
    sb cmdw, 0(r1)
reload:                     # an operator takes the rate of its state
    andi r1, cmdw, 31
    lbu r2, FM_STATE(r1)
    sll r2, 5
    or r2, r1
    lbu r2, FM_RATE(r2)
    j next_cmd
    sb r2, FM_CUR(r1)

# The ladder of a sample and the adding up of the sample before it run together. So the first
# round of a run adds up nothing (into DUMMY), and one MIX is left for the end.
run:
    andi left, cmdw, 0xffff
    beqz left, next_cmd
    nop
    jal envelopes
    nop
    sw outp, %lo(KEEP)(zero)
    sw dacp, %lo(KEEP)+4(zero)
    li outp, DUMMY
sample:
#ifdef PLAIN
    OPT_BEGIN sample, 0x7ffe0ff0, 0xffc0fffe
    MIX
    # S1 hears its own last two results, S3 hears S1 or S2 of the sample before
    vadd m0, o1, o1b
    lqv m1, FM_FB, zero
    lqv ph1h, 0x00, zero
    lqv ph1l, 0x40, zero
    lqv ph3h, 0x10, zero
    lqv ph3l, 0x50, zero
    vmudl pa, ph1h, vKP.e4
    lqv m2, FM_M3_1, zero
    vmudl pb, ph3h, vKP.e4
    lqv m3, FM_M3_2, zero
    vand m2, m2, o1
    lqv ta, 0x0C0, zero     # FM_INC_LO
    vmudm m0, m0, m1
    lqv tb, 0x080, zero     # FM_INC_HI
    vand m3, m3, o2
    lqv ra_, 0x0D0, zero
    vand pa, pa, vK.e1
    lqv rb_, 0x090, zero
    vand pb, pb, vK.e1
    vaddc ph1l, ph1l, ta
    vadd ph1h, ph1h, tb
    vadd pa, pa, m0
    vadd pb, pb, m2
    vaddc ph3l, ph3l, ra_
    vadd ph3h, ph3h, rb_
    vadd pa, pa, m0
    vadd pb, pb, m3
    vand ph1h, ph1h, vKM.e1
    vor o1b, o1, vz
    vand ph3h, ph3h, vKM.e1
    sqv ph1h, 0x00, zero
    sqv ph1l, 0x40, zero
    sqv ph3h, 0x10, zero
    sqv ph3l, 0x50, zero
    OPS 0x180, 0x190, o1, s3v, IX

    # S2 hears S1; S4 hears S1, S2 of the sample before, S3
    lqv ph2h, 0x20, zero
    lqv ph2l, 0x60, zero
    lqv ph4h, 0x30, zero
    lqv ph4l, 0x70, zero
    vmudl pa, ph2h, vKP.e4
    lqv m0, FM_M2_1, zero
    vmudl pb, ph4h, vKP.e4
    lqv m1, FM_M4_1, zero
    lqv m2, FM_M4_2, zero
    lqv m3, FM_M4_3, zero
    vand m0, m0, o1
    lqv ta, 0x0E0, zero
    vand m1, m1, o1
    lqv tb, 0x0A0, zero
    vand m2, m2, o2
    lqv ra_, 0x0F0, zero
    vand m3, m3, s3v
    lqv rb_, 0x0B0, zero
    vand pa, pa, vK.e1
    vand pb, pb, vK.e1
    vaddc ph2l, ph2l, ta
    vadd ph2h, ph2h, tb
    vadd pa, pa, m0
    vadd pb, pb, m1
    vaddc ph4l, ph4l, ra_
    vadd ph4h, ph4h, rb_
    vadd pb, pb, m2
    vand ph2h, ph2h, vKM.e1
    vand ph4h, ph4h, vKM.e1
    vadd pb, pb, m3
    sqv ph2h, 0x20, zero
    sqv ph2l, 0x60, zero
    sqv ph4h, 0x30, zero
    sqv ph4l, 0x70, zero
    OPS 0x1A0, 0x1B0, o2, o4, IX2
    OPT_END sample
#else
#include "../rsp/opt/rsp_fm_sample.inc"
#endif
    addiu eg3, 1
    li v0, 3
    beq eg3, v0, eg_tick
    li v0, DUMMY
ticked:
    beq outp, v0, first
    addiu left, -1
    jal advance
    nop
    bnez left, sample
    nop
last:
    MIX
    la ra, next_cmd
    j advance
    nop
first:                      # its results wait in o1, s3v, o2, o4
    lw outp, %lo(KEEP)(zero)
    bnez left, sample
    lw dacp, %lo(KEEP)+4(zero)
    b last
    nop
advance:
    addiu outp, 4
    li v0, OUTB+128
    beq outp, v0, flush
    addiu dacp, 4
    jr ra
    nop

# ---- output and input blocks of 32 samples ----
flush:
    move sp, ra
    lw r2, %lo(P_OUT)
    li outp, OUTB
    mtc0 outp, COP0_DMA_SPADDR
    mtc0 r2, COP0_DMA_RAMADDR
    li r1, 127
    mtc0 r1, COP0_DMA_WRITE
    addiu r2, 128
    sw r2, %lo(P_OUT)
    move ra, sp
    # falls into load_dac
load_dac:
    mfc0 r1, COP0_DMA_FULL
    bnez r1, load_dac
    lw r2, %lo(P_DAC)
    li dacp, DACB
    mtc0 dacp, COP0_DMA_SPADDR
    mtc0 r2, COP0_DMA_RAMADDR
    li r1, 127
    mtc0 r1, COP0_DMA_READ
    addiu r2, 128
    sw r2, %lo(P_DAC)
wait_dma:
    mfc0 r1, COP0_DMA_BUSY
    bnez r1, wait_dma
    nop
    jr ra
    nop

# ---- levels that go into the lookups: min(level + tl, 0x3ff) * 8 ----
envelopes:
    li r0, FM_LEVEL
    li r1, FM_ENV
    lqv la_, 0x00, r0
    lqv lb_, 0x10, r0
    lqv ra_, 0x20, r0
    lqv rb_, 0x30, r0
    lqv m0, 0x40, r0
    lqv m1, 0x50, r0
    lqv m2, 0x60, r0
    lqv m3, 0x70, r0
    vadd la_, la_, m0
    vadd lb_, lb_, m1
    vadd ra_, ra_, m2
    vadd rb_, rb_, m3
    vlt la_, la_, vK.e7
    vlt lb_, lb_, vK.e7
    vlt ra_, ra_, vK.e7
    vlt rb_, rb_, vK.e7
    vmudn la_, la_, vKM.e4
    vmudn lb_, lb_, vKM.e4
    vmudn ra_, ra_, vKM.e4
    vmudn rb_, rb_, vKM.e4
    sqv la_, 0x00, r1
    sqv lb_, 0x10, r1
    sqv ra_, 0x20, r1
    jr ra
    sqv rb_, 0x30, r1

# ---- the envelope generator's step, every third sample ----
eg_tick:
    lhu r0, FM_EGCNT(zero)
    addiu r0, 1
    andi r0, 0xfff
    bnez r0, 1f
    nop
    li r0, 1
1:  sh r0, FM_EGCNT(zero)
    # which row of rates moves: the number of zeros the counter ends in
    andi r1, r0, 1
    beqz r1, 2f
    li r2, %lo(EGROW)
    andi r1, r0, 3
    xori r1, 3
    beqz r1, 4f
    addiu r2, 64            # ends in 11: row 1
    b 4f
    addiu r2, -64           # ends in 01: row 0
2:  li r2, %lo(EGROW)+64
3:  srl r0, 1
    andi r1, r0, 1
    beqz r1, 3b
    addiu r2, 64
    li r1, %lo(EGROW)+13*64
    sltu r3, r1, r2
    beqz r3, 4f
    nop
    move r2, r1
4:  # all 24 operators at once; r2 is the row
    move row, r2
#ifdef PLAIN
    OPT_BEGIN tick, 0x7ffe0ff0, 0xffc0fffe
    lqv m3, K16_, zero
    mtc2 row, m3.e0
    TICKG 0, $v04, 0x100, 0x140, 0x180
    TICKG 1, $v05, 0x110, 0x150, 0x190
    TICKG 2, $v06, 0x120, 0x160, 0x1A0
    TICKG 3, $v07, 0x130, 0x170, 0x1B0
    vor ph0, ph0, ph1
    vor ph2, ph2, ph3
    vor ph0, ph0, ph2
    vne ph0, ph0, vz
    cfc2 changed, COP2_CTRL_VCC
    OPT_END tick
#else
#include "../rsp/opt/rsp_fm_tick.inc"
#endif
    andi changed, 0x3f
    beqz changed, 9f
    li r1, IXBUF_+64
    li r0, 0
1:  lhu r2, 0(r1)                   # an operator whose state changes
    beqz r2, 3f
    li r6, 2
    lbu r5, FM_STATE(r0)
    bnez r5, 4f
    lbu r5, FM_SL(r0)
    beqz r5, 4f
    nop
    li r6, 1
4:  sb r6, FM_STATE(r0)
    sll r6, 5
    or r6, r0
    lbu r6, FM_RATE(r6)
    sb r6, FM_CUR(r0)
3:  addiu r1, 2
    li r2, 32
    addiu r0, 1
    bne r0, r2, 1b
    nop
9:  li eg3, 0
    j ticked
    li v0, DUMMY

done:
    # the rest of the output, then the state goes home
    sh eg3, FM_EGCNT+2(zero)
    li r1, FM_OUT1
    sqv o1, 0x00, r1
    sqv o1b, 0x10, r1
    sqv o2, 0x20, r1
    jal flush
    nop
    lw r0, %lo(P_STATE)
    li r1, FM_STATE_SIZE-1
    mtc0 zero, COP0_DMA_SPADDR
    mtc0 r0, COP0_DMA_RAMADDR
    mtc0 r1, COP0_DMA_WRITE
    jal wait_dma
    nop
    break
    nop

# ---- before all that: what the DAC and the PSG say in each sample, from the lists of sound.c, to P_DAC ----
# 128 samples at a time, where the state will lie: 0x000 the samples, 0x200 the changes of the PSG's level (two more for the next part)
# s3 where it goes, s4 samples, s5 this part's first one, gp s6 k0 the PSG's list in memory, here, its next word; fp s7 k1 the DAC's;
# t8 the PSG's level, t9 the DAC's value << 16
#define PART_D  0x200
expand:
    lw gp, FM_LISTS+0(zero)
    lw fp, FM_LISTS+4(zero)
    lw t8, FM_LISTS+8(zero)
    lw s3, %lo(P_DAC)
    srl t9, t8, 16
    sll t9, t9, 16
    li s5, 0
    li t0, PART_D
    li t1, PART_D+264
1:  addiu t0, 4
    bne t0, t1, 1b
    sw zero, -4(t0)
    jal next_edge
    li s6, CMDS+128
    jal next_word
    li s7, DACB+128
part:
    srl t0, k0, 16              # the changes in this part
    subu t0, t0, s5
    slti t1, t0, 130
    beqz t1, 2f
    sll t0, t0, 1
    lhu t1, PART_D(t0)
    addu t1, t1, k0
    jal next_edge
    sh t1, PART_D(t0)
    j part
    nop
2:  li a0, PART_D
    li a1, 0
    li a2, 512
    srl a3, k1, 16
    subu a3, a3, s5
    sll a3, a3, 2
    # the part before has to be out
3:  mfc0 t1, COP0_DMA_BUSY
    bnez t1, 3b
    nop
one_sample:
    bne a1, a3, 4f
    lhu t2, 0(a0)
    jal next_word
    sll t9, k1, 16
    srl a3, k1, 16
    subu a3, a3, s5
    sll a3, a3, 2
4:  addu t8, t8, t2
    andi t3, t8, 0xffff
    or t3, t3, t9
    sw t3, 0(a1)
    addiu a1, 4
    bne a1, a2, one_sample
    addiu a0, 2
    mtc0 zero, COP0_DMA_SPADDR
    mtc0 s3, COP0_DMA_RAMADDR
    li t1, 511
    mtc0 t1, COP0_DMA_WRITE
    addiu s3, 512
    lw t2, PART_D+256(zero)
    li t0, PART_D
    li t1, PART_D+264
5:  addiu t0, 4
    bne t0, t1, 5b
    sw zero, -4(t0)
    sw t2, PART_D(zero)
    addiu s5, 128
    slt t0, s5, s4
    bnez t0, part
    nop
6:  mfc0 t1, COP0_DMA_BUSY
    bnez t1, 6b
    nop
    j expanded
    nop
.macro NEXT word, here, ram, buf
    li t1, \buf+128
    bne \here, t1, 1f
    nop
    li \here, \buf
    mtc0 \here, COP0_DMA_SPADDR
    mtc0 \ram, COP0_DMA_RAMADDR
    li t1, 127
    mtc0 t1, COP0_DMA_READ
    addiu \ram, 128
2:  mfc0 t1, COP0_DMA_BUSY
    bnez t1, 2b
    nop
1:  lw \word, 0(\here)
    jr ra
    addiu \here, 4
.endm
next_edge:                      # (t1 is used)
    NEXT k0, s6, gp, CMDS
next_word:
    NEXT k1, s7, fp, DACB

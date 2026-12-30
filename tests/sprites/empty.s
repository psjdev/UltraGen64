| empty.bin: a game that waits while an interrupt which does nothing comes on every line. A turn of its loop is longer than a line:
| it shuts interrupts out, takes the Z80's bus, asks the controllers, and lets all go. Where the beam is after 30 more turns
| makes the next picture's colour.
| (built and checked as waits.s)
    .org 0
    .long 0xfffe00, start
    .rept 26
    .long bad
    .endr
    .long empty, bad, vint
    .org 0x100
    .ascii "SEGA GENESIS    "
    .org 0x1f0
    .ascii "JUE             "
bad: bra bad
empty: rte
vint: addq.w #1,0xff0010
    rte
start: move.w #0x2700,%sr
    lea 0xc00004,%a5
    lea 0xc00000,%a6
    lea regs,%a0
    move.w #0x8000,%d0
1:  move.b (%a0)+,%d0
    move.w %d0,(%a5)
    add.w #0x100,%d0
    cmp.w #0x9300,%d0
    bne 1b
    move.w #0x100,0xa11200
    move.b #0x40,0xa10009
    moveq #0,%d0
    move.l %d0,0xff0010
    move.l %d0,0xff0014
    move.w #0x2000,%sr
loop: move.w 0xff0010.l,%d7
2:  bsr turn
    cmp.w 0xff0010.l,%d7
    beq 2b
    moveq #29,%d6
3:  bsr turn
    dbf %d6,3b
    move.l #0xc0000000,(%a5)
    move.w 0xc00008.l,%d0
    and.w #0xeee,%d0
    move.w %d0,(%a6)
    bra loop
turn: movem.l %d0-%d2,-(%sp)
    move.w #0x2700,%sr
    move.w #0x100,0xa11100
1:  btst #0,0xa11100
    bne 1b
    lea 0xa10003,%a1
    move.b #0,(%a1)
    nop
    nop
    move.b (%a1),%d1
    move.b #0x40,(%a1)
    nop
    nop
    move.b (%a1),%d2
    move.w #0,0xa11100
    move.w #0x2000,%sr
    lsl.b #2,%d1
    and.b #0xc0,%d1
    and.b #0x3f,%d2
    or.b %d2,%d1
    not.b %d1
    move.b %d1,0xff0014
    moveq #20,%d0
1:  dbf %d0,1b
    movem.l (%sp)+,%d0-%d2
    rts
regs: .byte 0x14,0x74,0x30,0x2c,7,0x78,0,0,0,0,0,0,0x81,0x3f,0,2,1,0,0

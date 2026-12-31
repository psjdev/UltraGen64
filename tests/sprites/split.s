| split.bin: a game that waits for a mark which its frame interrupt sets in memory. The work before the wait takes two clocks more on every
| frame, so the interrupt also comes between the test and its branch. Then the wait is over with the next test. Where the beam is
| after the wait makes the color.
| (built and checked as waits.s)
    .org 0
    .long 0xfffe00, start
    .rept 26
    .long bad
    .endr
    .long bad, bad, vint
    .org 0x100
    .ascii "SEGA GENESIS    "
    .org 0x1f0
    .ascii "JUE             "
start: move.w #0x2700,%sr
    lea 0xfffe00,%sp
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
    move.l %d0,0xff0014
    move.w #0x2000,%sr
    moveq #0,%d6
loop: addq.w #1,%d6
    move.w %d6,%d0
    and.w #31,%d0
    lsl.l %d0,%d1                   | 8 clocks and 2 for each place
2:  btst #7,0xff0014
    beq 2b
    bclr #7,0xff0014
    move.w 0xc00008.l,%d0           | later by a frame's part if the wait went on
    move.l #0xc0000000,(%a5)
    lsr.w #4,%d0
    and.w #0xeee,%d0
    move.w %d0,(%a6)
    bra loop
bad: bra bad
vint: bset #7,0xff0014
    rte
regs: .byte 0x14,0x74,0x30,0x2c,7,0x78,0,0,0,0,0,0,0x81,0x3f,0,2,1,0,0

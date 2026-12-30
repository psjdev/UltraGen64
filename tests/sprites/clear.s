| clear.bin: a game that clears the video memory and the colours, many times over, and writes where nothing can be written, while
| the picture is drawn and an interrupt that it has shut out comes on every line. Where the beam is after that, and how many
| interrupts it takes from there to the end of the picture, makes the next picture's colours. Each picture begins a bit later and
| clears another length.
| (built and checked as waits.s)
    .org 0
    .long 0xfffe00, start
    .rept 26
    .long bad
    .endr
    .long line, bad, vint
    .org 0x100
    .ascii "SEGA GENESIS    "
    .org 0x1f0
    .ascii "JUE             "
bad: bra bad
line: addq.w #1,0xff0014
    rte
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
    moveq #0,%d5
loop: move.w 0xff0010.l,%d7
2:  cmp.w 0xff0010.l,%d7
    beq 2b
    move.w 0xff0014.l,%d4
    move.w #0,0xff0014.l
    addq.w #1,%d5
    move.w %d5,%d0
    and.w #63,%d0
    mulu #37,%d0
1:  dbf %d0,1b
    move.w #0x2700,%sr
    move.l #0x40000001,(%a5)
    move.w %d5,%d0
    and.w #15,%d0
    mulu #90,%d0
    moveq #0,%d1
1:  move.w %d1,(%a6)
    dbf %d0,1b
    move.l #0xc0000000,(%a5)
    move.w #500,%d0
1:  move.w #0,0xc00000.l
    dbf %d0,1b
    move.w #200,%d0
1:  move.l %d1,(%a6)
    dbf %d0,1b
    move.l #0x00000000,(%a5)
    move.w #300,%d0
1:  move.w %d1,(%a6)
    dbf %d0,1b
    move.w 0xc00008.l,%d0
    move.l #0xc0000000,(%a5)
    and.w #0xeee,%d0
    move.w %d0,(%a6)
    and.w #0xee,%d4
    move.w %d4,(%a6)
    move.w #0x2000,%sr
    bra loop
regs: .byte 0x14,0x74,0x30,0x2c,7,0x78,0,0,0,0,0,0,0x81,0x3f,0,2,1,0,0

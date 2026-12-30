| zero.bin: a game that calls address 0 on every picture, right from the start. What lies there, its vectors, does nothing as code and
| returns. (Young Indiana Jones Chronicles does it with a pointer that is empty.) How often it came back makes the picture's colour.
| (built and checked as waits.s)
    .org 0
    .long 0, start, 0x4e754e75       | ori.b #0,%d0 twice, rts
    .rept 25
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
    move.l %d0,0xff0010
    move.l %d0,0xff0014
    move.w #0x2000,%sr
    sub.l %a4,%a4
loop: jsr (%a4)
    addq.w #1,%d6
    move.w 0xff0010.l,%d7
2:  cmp.w 0xff0010.l,%d7
    beq 2b
    move.l #0xc0000000,(%a5)
    move.w %d6,%d0
    add.w %d0,%d0
    and.w #0xeee,%d0
    move.w %d0,(%a6)
    bra loop
bad: bra bad
vint: addq.w #1,0xff0010
    rte
regs: .byte 0x14,0x74,0x30,0x2c,7,0x78,0,0,0,0,0,0,0x81,0x3f,0,2,1,0,0

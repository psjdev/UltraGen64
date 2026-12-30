| marks.bin: two sprites, on each other in every second group of 8 pictures. The mark of that (bit 5 of the video chip's status)
| is asked for in both ways that games have, after ordinary reads with the same instruction words, and colours the picture
| green or red.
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
bad: bra bad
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
    move.w #0x8f02,(%a5)
    | tile 1 all colour 1
    move.l #0x40200000,(%a5)
    moveq #7,%d1
2:  move.l #0x11111111,(%a6)
    dbf %d1,2b
    move.l #0xc0000000,(%a5)
    move.w #0,(%a6)
    move.w #0xeee,(%a6)
    | an ordinary read of each kind first
    move.w 0xff0010.l,%d0
    move.b 0xff0011.l,%d0
    btst #5,0xff0011.l
    move.w #0x2000,%sr
loop: move.w 0xff0010.l,%d7
3:  cmp.w 0xff0010.l,%d7
    beq 3b
    | two sprites, on each other in every second group of 8 pictures
    move.l #0x70000003,(%a5)
    move.w #200,(%a6)
    move.w #1,(%a6)
    move.w #1,(%a6)
    move.w #200,(%a6)
    move.w #203,(%a6)
    move.w #0,(%a6)
    move.w #1,(%a6)
    move.w #202,%d0
    btst #3,%d7
    beq 4f
    move.w #260,%d0
4:  move.w %d0,(%a6)
    | wait until line 150, then ask
5:  move.b 0xc00008.l,%d0
    cmp.b #150,%d0
    bne 5b
    move.l #0xc0000000,(%a5)
    move.w %d7,%d3
    and.w #3,%d3
    beq 6f
    move.w 0xc00004.l,%d0
    btst #5,%d0
    bne hit
    bra none
6:  btst #5,0xc00005.l
    bne hit
none: move.w #0x00e,(%a6)
    bra loop
hit: move.w #0x0e0,(%a6)
    bra loop
regs: .byte 4,0x74,0x30,0x2c,7,0x78,0,0,0,0,255,0,0x81,0x3f,0,2,1,0,0

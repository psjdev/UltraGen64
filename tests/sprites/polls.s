| polls.bin: loops that ask before or behind each word for the video chip whether its queue is full, one a picture, with many words
| while the picture is drawn. The picture changes its colour where they are over, to one made of the beam's place there.
| (m68k-linux-gnu-as -m68000, ld -Ttext 0, objcopy -O binary, 1 KB)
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
    lea 0xc00005,%a4
    lea 0xc00000,%a6
    lea regs,%a0
    move.w #0x8000,%d0
1:  move.b (%a0)+,%d0
    move.w %d0,(%a5)
    add.w #0x100,%d0
    cmp.w #0x9300,%d0
    bne 1b
    move.w #0,0xff0010
    moveq #0,%d5
    move.w #0x2000,%sr
loop: move.w 0xff0010.l,%d7
2:  cmp.w 0xff0010.l,%d7
    beq 2b
    move.l #0xc0000000,(%a5)
    move.w #0,(%a6)
    addq.w #1,%d5
    move.w %d5,%d0
    and.w #7,%d0
    add.w %d0,%d0
    add.w %d0,%d0
    lea ways,%a0
    move.l (%a0,%d0.w),%a0
    | from line 20 on
3:  move.b 0xc00008.l,%d0
    cmp.b #20,%d0
    bne 3b
    move.l #0x40000002,(%a5)
    lea 0x100,%a3
    move.w %d5,%d1
    lsr.w #3,%d1
    move.w #400,%d6
    .rept 6                 | (the chip takes one word when its time has come: from here on both know the clock)
    move.w #0,(%a6)
    .endr
    jsr (%a0)
    move.l #0xc0000000,(%a5)
    move.w 0xc00008.l,%d0
    lsl.w #1,%d0
    and.w #0xeee,%d0
    move.w %d0,(%a6)
    bra loop
    | the status behind the word, as Mortal Kombat II has it
w0: move.w %d1,(%a6)
1:  move.w 4(%a6),%d0
    btst #8,%d0
    bne.s 1b
    dbf %d6,w0
    rts
    | before it
w1: btst #0,(%a5)
    bne.s w1
    move.w (%a3)+,(%a6)
    dbf %d6,w1
    rts
w2: btst #0,0xc00004.l
    bne.s w2
    move.w %d1,0xc00000.l
    dbf %d6,w2
    rts
    | two words at a time
w3: move.l (%a3)+,(%a6)
1:  btst #0,(%a5)
    bne.s 1b
    dbf %d6,w3
    rts
w4: move.w (%a5),%d0
    andi.w #0x100,%d0
    bne.s w4
    move.l %d1,(%a6)
    dbf %d6,w4
    rts
    | colours
w5: move.l #0xc0200000,(%a5)
2:  move.w #0,(%a6)
1:  move.w (%a5),%d0
    btst #8,%d0
    bne.s 1b
    dbf %d6,2b
    rts
    | several between two looks
w6: move.w (%a3)+,(%a6)
    move.w %d1,(%a6)
1:  btst #0,(%a5)
    bne.s 1b
    dbf %d6,w6
    rts
    | into the lower border
w7: move.w #6000,%d6
    bra w0
    .align 2
ways: .long w0, w1, w2, w3, w4, w5, w6, w7
regs: .byte 4,0x74,0x30,0x2c,7,0x78,0,0,0,0,255,0,0x81,0x3f,0,2,1,0,0

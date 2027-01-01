| waits.bin: the ways in which games wait for the video chip, one a picture: 20 horizontal blanks or 12 fills, the status read as
| a word, as a byte, by an address register, and into a second register first. The picture changes its colour where they are over, so one line more shows.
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
    and.w #15,%d0
    add.w %d0,%d0
    add.w %d0,%d0
    lea ways,%a0
    move.l (%a0,%d0.w),%a0
    | from line 20 on
3:  move.b 0xc00008.l,%d0
    cmp.b #20,%d0
    bne 3b
    moveq #19,%d6
    jsr (%a0)
    move.l #0xc0000000,(%a5)
    move.b 0xc00008.l,%d0
    and.w #0x77,%d0
    add.w %d0,%d0
    or.w #0x800,%d0
    move.w %d0,(%a6)
    bra loop
    | horizontal blanks
w0: btst #2,0xc00005.l
    beq w0
1:  btst #2,0xc00005.l
    bne 1b
    dbf %d6,w0
    rts
w1: btst #2,(%a4)
    beq w1
1:  btst #2,(%a4)
    bne 1b
    dbf %d6,w1
    rts
w2: move.w (%a5),%d0
    btst #2,%d0
    beq w2
1:  move.w (%a5),%d0
    btst #2,%d0
    bne 1b
    dbf %d6,w2
    rts
    | fills of 40 bytes
fill: move.w #0x8f01,(%a5)
    move.w #0x9328,(%a5)
    move.w #0x9400,(%a5)
    move.w #0x9780,(%a5)
    move.l #0x60000080,(%a5)
    move.w #0,(%a6)
    rts
w3: moveq #11,%d6
2:  bsr fill
1:  btst #1,0xc00005.l
    bne 1b
    dbf %d6,2b
    rts
w4: moveq #11,%d6
2:  bsr fill
1:  move.b 0xc00005.l,%d0
    btst #1,%d0
    bne 1b
    dbf %d6,2b
    rts
w5: moveq #11,%d6
2:  bsr fill
1:  move.w (%a5),%d0
    btst #1,%d0
    bne 1b
    dbf %d6,2b
    rts
w6: moveq #11,%d6
2:  bsr fill
1:  btst #1,1(%a5)
    bne 1b
    dbf %d6,2b
    rts
    | the picture's end, and then a few lines
w7: btst #3,0xc00005.l
    beq w7
    bra w0
    | as compilers write it: out of the picture's end and into the next one, or a horizontal blank
w8: moveq #8,%d0
    and.w 0xc00004.l,%d0
    moveq #0,%d1
    move.w %d0,%d1
    tst.l %d1
    bne w8
1:  moveq #8,%d0
    and.w 0xc00004.l,%d0
    moveq #0,%d1
    move.w %d0,%d1
    tst.l %d1
    beq 1b
    bra w0
w9: moveq #4,%d0
    and.w (%a5),%d0
    moveq #0,%d1
    move.w %d0,%d1
    tst.l %d1
    beq w9
1:  moveq #4,%d0
    and.w (%a5),%d0
    tst.w %d0
    bne 1b
    dbf %d6,w9
    rts
    | the same with a jump into the middle of it, so that there is code for a part of it first
w10: moveq #0,%d0
    moveq #30,%d3
2:  bsr 3f
    dbf %d3,2b
    bra w8
3:  moveq #0,%d2
    jmp 4f
1:  moveq #4,%d0
    and.w 0xc00004.l,%d0
4:  moveq #0,%d1
    move.w %d0,%d1
    tst.l %d1
    beq 1b
    rts
    .align 2
ways: .long w0, w1, w2, w3, w4, w5, w6, w7, w8, w9, w10, w8, w9, w10, w1, w5
regs: .byte 4,0x74,0x30,0x2c,7,0x78,0,0,0,0,255,0,0x81,0x3f,0,2,1,0,0

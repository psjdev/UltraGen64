| The start of a cartridge of 5 MB: each piece of 512 KB holds its number, and code that gives it (tests/banks.py puts them there).
| Every piece is shown in each window that can change, read and run. Green: all as it should be; red: faults, counted at ff0002.
    .org 0
    .long 0x00fffe00, start
    .rept 62
    .long isr
    .endr
    .ascii "SEGA MEGA DRIVE (C)TEST 2026.DEC"
    .org 0x120
    .ascii "BANK TEST                                       BANK TEST                                       GM 00000000-00"
    .org 0x1a0
    .long 0, 0x4fffff, 0xff0000, 0xffffff
    .org 0x1f0
    .ascii "JUE             "
    .org 0x200
isr: rte
start: move.w #0x2700,%sr
    move.b 0xa10001,%d0
    andi.b #15,%d0
    beq 1f
    move.l #0x53454741,0xa14000
1:  lea 0xc00004,%a6
    lea 0xc00000,%a5
    move.w #0x8004,(%a6)
    move.w #0x8144,(%a6)
    move.w #0x8230,(%a6)
    move.w #0x8407,(%a6)
    move.w #0x857c,(%a6)
    move.w #0x8700,(%a6)
    move.w #0x8b00,(%a6)
    move.w #0x8c81,(%a6)
    move.w #0x8d3f,(%a6)
    move.w #0x8f02,(%a6)
    move.w #0x9001,(%a6)
    lea 0xff0000,%a0          | results
    moveq #0,%d6              | faults
    moveq #0,%d7              | rounds
round: moveq #1,%d5           | window
win: moveq #0,%d4             | piece
piece: lea 0xa130f1,%a1
    move.w %d5,%d0
    add.w %d0,%d0
    move.b %d4,(%a1,%d0.w)
    move.l %d5,%d1
    swap %d1
    lsl.l #3,%d1              | window << 19
    move.l %d1,%a2
    adda.l #0x7ff00,%a2
    moveq #0,%d3
    move.w (%a2),%d3          | its number
    move.w %d3,(%a0)
    cmp.w %d4,%d3
    beq 2f
    addq.w #1,%d6
2:  moveq #-1,%d2
    jsr 4(%a2)                | code there gives it too
    cmp.w %d4,%d2
    beq 3f
    addq.w #1,%d6
3:  move.w %d6,2(%a0)
    addq.w #1,4(%a0)
    addq.w #1,%d4
    cmpi.w #10,%d4
    bne piece
    move.b %d5,%d0            | back to its own piece
    move.w %d5,%d1
    add.w %d1,%d1
    move.b %d0,(%a1,%d1.w)
    addq.w #1,%d5
    cmpi.w #8,%d5
    bne win
    addq.w #1,%d7
    move.w %d7,6(%a0)
    move.l #0xc0000000,(%a6)  | green: no fault, red: faults
    move.w #0x00e0,%d0
    tst.w %d6
    beq 4f
    move.w #0x000e,%d0
4:  move.w %d0,(%a5)
5:  move.w (%a6),%d0
    btst #3,%d0
    beq 5b
6:  move.w (%a6),%d0
    btst #3,%d0
    bne 6b
    bra round

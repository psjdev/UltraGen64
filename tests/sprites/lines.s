    .text
    .long 0x01000000, start
    .rept 26
    .long start
    .endr
    .long hint, start, vint, start
    .rept 32
    .long start
    .endr
    .ascii "SEGA MEGA DRIVE (C)TEST 2026.DECSPR "
    .org 0x1f0
    .ascii "JUE             "
start: move.w #0x2700, %sr
    move.b 0xa10001, %d0
    andi.b #15, %d0
    beq.s 1f
    move.l #0x53454741, 0xa14000
1:  lea 0xc00000, %a0
    lea 0xc00004, %a1
    tst.w (%a1)
    lea regs(%pc), %a2
    moveq #18, %d0
2:  move.w (%a2)+, (%a1)
    dbf %d0, 2b
    move.l #0x40000000, (%a1)
    move.w #0x7fff, %d0
3:  move.w #0, (%a0)
    dbf %d0, 3b
    move.l #0x40000010, (%a1)
    moveq #39, %d0
8:  move.w #0, (%a0)
    dbf %d0, 8b
    move.l #0xc0000000, (%a1)
    moveq #15, %d0
    lea pal(%pc), %a2
4:  move.w (%a2)+, (%a0)
    dbf %d0, 4b
    move.l #0x40400000, (%a1)   | patterns from 2 (or 1, double): line n has colour n & 7 + 1, left half + 8 every 8 lines
    moveq #0, %d1
5:  move.w %d1, %d2
    andi.w #7, %d2
    addq.w #1, %d2
    mulu #0x1111, %d2
    move.w %d2, %d3
    btst #3, %d1
    beq.s 6f
    addi.w #0x7777, %d3
6:  move.w %d3, (%a0)
    move.w %d2, (%a0)
    addq.w #1, %d1
    cmpi.w #256, %d1
    bne.s 5b
    move.l #0x60000003, (%a1)   | plane B at e000: pattern 2
    move.w #2047, %d0
7:  move.w #2, (%a0)
    dbf %d0, 7b
    move.w #0x8174, (%a1)
main: stop #0x2000
    bra.s main
hint: addq.w #1, %d6
    cmpi.w #2, %d6
    bne.s 9f
    move.w (%a1), 0xff0002
9:
    cmpi.w #40, %d6
    bne.s 1f
    move.w #0x8134, (%a1)
    rte
1:  cmpi.w #50, %d6
    bne.s 2f
    move.w #0x8174, (%a1)
    rte
2:  cmpi.w #100, %d6
    bne.s 3f
    move.l #0x7c080002, (%a1)   | sprite 1: other y, sprite 2: other x, sprite 3: other pattern
    move.w #Y0+104*YM, (%a0)
    move.l #0x7c160002, (%a1)
    move.w #128+72, (%a0)
    move.l #0x7c1c0002, (%a1)
    move.w #10, (%a0)
3:  rte
vint: moveq #0, %d6
    move.w (%a1), %d5
    move.w %d5, 0xff0000
    move.l #0x7c000002, (%a1)
    lea spr(%pc), %a2
    moveq #27, %d0
1:  move.w (%a2)+, (%a0)
    dbf %d0, 1b
    rte
    .ifdef TALL
    .set YM, 2
    .set Y0, 256
    .set M, 0x8c87
    .else
    .set YM, 1
    .set Y0, 128
    .set M, 0x8c81
    .endif
spr:.word Y0+30*YM,0x0301,2,128+16
    .word Y0+90*YM,0x0302,2,128+32
    .word Y0+90*YM,0x0303,2,128+48
    .word Y0+90*YM,0x0304,2,128+96
    .word Y0+150*YM+1,0x0305,2,128+16
    .word Y0+150*YM+3,0x0306,0x1002,128+32
    .word Y0-20*YM+1,0x0300,2,128+32
regs: .word 0x8014,0x8134,0x8230,0x8300,0x8407,0x855e,0x8600,0x8700,0x8800,0x8900,0x8a00,0x8b00,M,0x8d3f,0x8e00,0x8f02,0x9001,0x9100,0x9200
pal: .word 0x222,0x00e,0x0e0,0xe00,0x0ee,0xe0e,0xee0,0x888,0xeee,0x006,0x060,0x600,0x066,0x606,0x660,0x444

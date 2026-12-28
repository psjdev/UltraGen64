| Writes to VRAM without a pause, to see in which places of a line the video chip takes one. REG12: 0x8c00 or 0x8c81
    .text
    .long 0x01000000, start
    .rept 26
    .long start
    .endr
    .long int, start, int, start
    .rept 32
    .long start
    .endr
    .ascii "SEGA MEGA DRIVE (C)TEST 2026.DECSLOTS"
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
    moveq #0, %d0
    move.w #0x2500, %sr
main:
    .rept 64
    move.l %d0, (%a0)
    .endr
    bra main
int: rte
regs: .word 0x8004,0x8174,0x8230,0x8300,0x8407,0x857c,0x8600,0x8700,0x8800,0x8900,0x8a03,0x8b00,REG12,0x8d3f,0x8e00,0x8f02,0x9001,0x9100,0x9200

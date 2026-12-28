| Clock readings: the beam's place and the status at the start of both interrupts and after 0 to 111 NOPs.
| Results from ff1000 on (line interrupts: place, status, place after k NOPs) and ff2000 (frame interrupts).
    .text
    .long 0x01000000, start
    .rept 26
    .long start
    .endr
    .long hint, start, vint, start
    .rept 32
    .long start
    .endr
    .ascii "SEGA MEGA DRIVE (C)TEST 2026.DECPROBE"
    .org 0x1f0
    .ascii "JUE             "
start: move.w #0x2700, %sr
    move.b 0xa10001, %d0
    andi.b #15, %d0
    beq.s 1f
    move.l #0x53454741, 0xa14000
1:  lea 0xc00000, %a0
    lea 0xc00004, %a1
    lea 0xff2000, %a4
    tst.w (%a1)
    moveq #0, %d7
    lea regs(%pc), %a2
    moveq #17, %d0
2:  move.w (%a2)+, (%a1)
    dbf %d0, 2b
main: stop #0x2000
    bra.s main
regs: .word 0x8014,0x8174,0x8230,0x8300,0x8407,0x857c,0x8600,0x8700,0x8800,0x8900,0x8a01,0x8b00,0x8c81,0x8d3f,0x8e00,0x8f02,0x9001,0x9100
hint: move.w 4(%a1), (%a3)+
    lea nops(%pc), %a2
    suba.w %d6, %a2
    addq.w #2, %d6
    jmp (%a2)
    .rept 130
    nop
    .endr
nops: move.w (%a1), (%a3)+
    move.w 4(%a1), (%a3)+
    rte
vint: move.w 4(%a1), (%a4)+
    lea 0xff1000, %a3
    moveq #0, %d6
    lea vn(%pc), %a2
    suba.w %d7, %a2
    addq.w #4, %d7
    jmp (%a2)
    .rept 70
    nop
    .endr
vn: .rept 24
    move.w (%a1), (%a4)+
    .endr
    move.w 4(%a1), (%a4)+
    rte

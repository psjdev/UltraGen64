| Start-up of the test game: vectors, header, interrupts.
    .section .boot, "ax"
    .long 0x01000000, start
    .rept 26
    .long crash
    .endr
    .long hint, crash, vint, crash          | levels 4 to 7
    .rept 32
    .long crash
    .endr
    .ascii "SEGA MEGA DRIVE "
    .ascii "(C)TEST 2026.DEC"
    .ascii "GENBENCH60 - SPEED AND PICTURE TEST             "
    .ascii "GENBENCH60 - SPEED AND PICTURE TEST             "
    .ascii "GM 00000000-00"
    .word 0
    .ascii "J               "
    .long 0, _rom_end - 1, 0xff0000, 0xffffff
    .ascii "RA"
    .byte 0xf8, 0x20
    .long 0x200001, 0x203fff
    .ascii "            "
    .ascii "                                        "
    .ascii "JUE             "
    .text
    .globl start
start:
    move.w #0x2700, %sr
    move.b 0xa10001, %d0
    andi.b #15, %d0
    beq.s 1f
    move.l #0x53454741, 0xa14000            | "SEGA" for the lock of later consoles
1:  lea 0xff0000, %a0
    move.w #0x3fff, %d1
2:  clr.l (%a0)+
    dbf %d1, 2b
    lea 0x1000000, %sp
    lea _data_rom, %a0
    lea _data, %a1
    move.w #_data_len, %d1
    bra.s 4f
3:  move.b (%a0)+, (%a1)+
4:  dbf %d1, 3b
    jsr main
crash:
    move.l #0xc0000000, 0xc00004            | red screen
    move.w #0x000e, 0xc00000
    bra.s crash
vint:
    addq.w #1, vints
    rte
| every line: colour 0 and the scroll of plane B from a list
hint:
    move.l #0xc0000000, 0xc00004        | the colour first: it has to be there when the line begins
    move.w hnext, 0xc00000
    move.l %a0, -(%sp)
    move.l hlist, %a0
    move.l #0x40020010, 0xc00004
    move.w (%a0)+, 0xc00000
    move.w (%a0)+, hnext
    move.l %a0, hlist
    move.l (%sp)+, %a0
    rte
    .globl __mulsi3
__mulsi3:
    move.w 4(%sp), %d0
    mulu.w 10(%sp), %d0
    move.w 6(%sp), %d1
    mulu.w 8(%sp), %d1
    add.w %d1, %d0
    swap %d0
    clr.w %d0
    move.w 6(%sp), %d1
    mulu.w 10(%sp), %d1
    add.l %d1, %d0
    rts
    .section .rodata
    .globl z80_code, z80_code_end
z80_code: .incbin "build/drv.bin"
z80_code_end:
    .macro BIN name
    .globl \name
    .balign 2
\name: .incbin "build/\name\().bin"
    .endm
    BIN font
    BIN fg
    BIN bg
    BIN bgmap
    BIN spr
    BIN cube
    BIN pals
    BIN level
    BIN sine
    .section .song, "a"
    .globl song
song: .incbin "build/song.bin"

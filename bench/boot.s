| Start-up of the test game: vectors, header, interrupts.
    .section .boot, "ax"
    .long 0x01000000, start
| exceptions: a page that says which and where (tools.s). The highest byte means nothing to a 68000, but it keeps UltraGen64 from
| following these addresses before the tools are opened (see HIDDEN in the Makefile)
    .macro CRASH from, to
    .set n, \from
    .rept \to + 1 - \from
    .long exceptions + 4 * n + 0x1000000
    .set n, n + 1
    .endr
    .endm
    CRASH 2, 27
    .long hintram, exceptions + 4 * 29 + 0x1000000, vint, exceptions + 4 * 31 + 0x1000000       | levels 4 to 7; the line interrupt goes through a jump in RAM, so that a part can bring its own
    CRASH 32, 63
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
| the chase: the picture row for the next line, then the 15 colours of the line after that, out of a list of
| (row, lines to leave alone after it; where the colours go; where they are)
hint2:
    subq.w #1, hskip
    bpl.s 1f
    movem.l %d0/%a0-%a2, -(%sp)
    lea 0xc00004, %a2
    move.l #0x40020010, (%a2)
    move.l hlist, %a0
    move.w (%a0)+, -4(%a2)
    move.w (%a0)+, hskip
    move.l (%a0)+, (%a2)
    move.l (%a0)+, %a1
    move.l %a0, hlist
    lea -4(%a2), %a0
    move.l (%a1)+, (%a0)
    move.l (%a1)+, (%a0)
    move.l (%a1)+, (%a0)
    move.l (%a1)+, (%a0)
    move.l (%a1)+, (%a0)
    move.l (%a1)+, (%a0)
    move.l (%a1)+, (%a0)
    move.w (%a1)+, (%a0)
    movem.l (%sp)+, %d0/%a0-%a2
1:  rte
    .globl hint, hint2, __mulsi3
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
    BIN bgmap
    BIN spr
    BIN shipmap
    BIN logo
    BIN logomap
    BIN blk
    BIN look
    BIN coinrow
    BIN level
    BIN road
    BIN roadmap
    BIN roadz
    BIN roadspr
    BIN spheres
    BIN hallmap
    BIN pillar
    BIN pillarmap
    BIN period
    BIN city
    BIN citymap
    BIN chasemap
    BIN chasez
    BIN floor
    BIN groundmap
    BIN shoredir
    BIN pictile
    BIN pals
    BIN fade
    BIN skies
    BIN sine
    BIN fine
    BIN arc
| what is sent to the picture chip while the game runs: a transfer can't cross a multiple of 128 KB
    .section .b, "a"
    BIN large
    BIN hall
    BIN ship
    .section .c, "a"
    BIN hero
    BIN boss
    BIN fire
    .section .song, "a"
    .globl song
song: .incbin "build/song.bin"
    .section .d, "a"
    BIN rock
    BIN chase
    BIN above
    BIN lv
    BIN bg
    BIN picture

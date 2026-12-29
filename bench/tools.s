| What the tools need in assembly: the way in, the exceptions, line interrupts of their own. None of it runs in the tour.
| A nop stands before each function, as in the tools' C code: see HIDDEN in the Makefile.
    .section .text
    .globl tools, leave_, hud_, control_, exceptions, hits, hcount, hplace, hsome, some, left, z80_count, z80_count_end, z80_irq, z80_irq_end, z80_rom, z80_rom_end, tone_code, tone_code_end
| from the title, by START. The tour's variables give way to the tools' own
tools:
    move.w #0x2700, %sr
    lea 0x1000000, %sp
    lea _tools_bss, %a0
    move.w #_tools_words - 1, %d0
1:  clr.w (%a0)+
    dbf %d0, 1b
leave_:                                     | out of whatever runs, back to the menu's loop
    move.w #0x2700, %sr
    lea 0x1000000, %sp
    jmp tools_main

| what the tests call: all registers stay as they are
    nop
hud_:
    movem.l %d0-%d1/%a0-%a1, -(%sp)
    jsr hud
    bra.s 1f
    nop
control_:
    movem.l %d0-%d1/%a0-%a1, -(%sp)
    jsr control
1:  movem.l (%sp)+, %d0-%d1/%a0-%a1
    rts

| every exception comes here through a table of calls, so that the return address tells its number
exceptions:
    .rept 64
    bsr.w exception
    .endr
    nop
exception:
    move.w #0x2700, %sr
    tst.w out + 118                         | the tools are running: is it one that the self-check asked for?
    beq.s 1f
    tst.l trap_to
    beq.s 1f
    move.l (%sp), %d0
    andi.l #0xffffff, %d0
    sub.l #exceptions + 4, %d0
    lsr.l #2, %d0
    move.w %d0, trap_got
    move.l trap_to, %a0
    clr.l trap_to
    move.l trap_sp, %sp
    jmp (%a0)
1:  movem.l %d0-%d7/%a0-%a7, crash_regs     | it stays on the screen, with all that is known
    move.l (%sp)+, %d0
    andi.l #0xffffff, %d0
    sub.l #exceptions + 4, %d0
    lsr.l #2, %d0
    move.l %sp, %d1
    lea _tools_end + 0x400, %sp             | the old stack stays as it was, to be shown
    move.l %d1, -(%sp)
    move.l %d0, -(%sp)
    jsr crashed
2:  bra.s 2b

| line interrupts: counted, the place of the first one, and a colour and a scroll for as many lines as wanted
    nop
hcount:
    addq.w #1, hits
    rte
    nop
hplace:
    tst.w hits
    bne.s 1f
    move.b 0xc00008, hits + 1
1:  rte
    nop
hsome:
    move.l #0xc0000000, 0xc00004
    move.w hnext, 0xc00000
    move.l %a0, -(%sp)
    move.l hlist, %a0
    move.l #0x40020010, 0xc00004
    move.w (%a0)+, 0xc00000
    move.w (%a0)+, hnext
    move.l %a0, hlist
    move.l (%sp)+, %a0
    subq.w #1, left
    bne.s 1f
    move.w #0x8004, 0xc00004                | enough for this picture
1:  rte

    .section .rodata
| the sound processor: how often it gets round in a picture, how many interrupts it gets
z80_count:
    .byte 0xf3, 0x21, 0, 0                  | di; ld hl, 0
    .byte 0x23, 0x22, 0, 0x10, 0x18, 0xfa   | inc hl; ld (0x1000), hl; jr -6
z80_count_end:
z80_irq:
    .byte 0xf3, 0xed, 0x56, 0x31, 0, 0x18   | di; im 1; ld sp, 0x1800
    .byte 0x21, 0, 0, 0x22, 0, 0x10         | ld hl, 0; ld (0x1000), hl
    .byte 0xfb, 0x18, 0xfe                  | ei; jr itself
    .org z80_irq + 0x38
    .byte 0x23, 0x22, 0, 0x10, 0xfb, 0xed, 0x4d     | inc hl; ld (0x1000), hl; ei; reti
z80_irq_end:
z80_rom: .incbin "build/rom.bin"
z80_rom_end:
tone_code: .incbin "build/tone.bin"
tone_code_end:

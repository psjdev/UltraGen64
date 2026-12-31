| The assembly parts of the slowdown scenes (slow.c). A nop stands before each function: see HIDDEN in the Makefile.
    .section .text
    .globl run_, hwork, fill_, waitloop_, race_, asks_, buses_, own_, own_end, chip_, copies_
| run_(table, how many, record): calls routine after routine; what they leave in d0 to d3 goes on to the next
    nop
run_:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l 48(%sp), %a2
    move.l 52(%sp), %d7
    move.l 56(%sp), %a0
    movem.w 120(%a0), %d0-%d3
    subq.w #1, %d7
1:  move.l (%a2)+, %a1
    jsr (%a1)
    dbf %d7, 1b
    movem.w %d0-%d3, 120(%a0)
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

| IRQ EVERY LINE: the interrupt writes a colour, a vertical scroll value for each plane and a register
    nop
hwork:
    movem.l %d0/%a0-%a1, -(%sp)
    lea 0xc00004, %a1
    move.l hlist, %a0
    move.l #0xc0000000, (%a1)
    move.w (%a0)+, -4(%a1)
    move.l #0x40000010, (%a1)
    move.w (%a0)+, %d0
    move.w %d0, -4(%a1)
    neg.w %d0
    move.w %d0, -4(%a1)
    move.w #0x8700, (%a1)
    move.l %a0, hlist
    movem.l (%sp)+, %d0/%a0-%a1
    rte

| LONG FILL and STREAMING: fill_(command, from, words) writes word by word, also while the frame is being drawn
    nop
fill_:
    move.l 4(%sp), 0xc00004
    move.l 8(%sp), %a0
    move.l 12(%sp), %d0
    lea 0xc00000, %a1
    subq.w #1, %d0
1:  move.w (%a0)+, (%a1)
    dbf %d0, 1b
    rts

| IDLE LOOP: a loop with a call in it, until the interrupt at the end of the frame has counted a word up
    nop
waitloop_:
    move.w vints, %d1
1:  bsr.s 2f
    cmp.w %d0, %d1
    beq.s 1b
    rts
    nop
2:  move.w vints, %d0
    rts

| WRITE PER LINE: race_(list, lines) waits for each line, then writes a colour and both vertical scroll values, changed or not
    nop
race_:
    movem.l %d2-%d4/%a2, -(%sp)
    move.l 20(%sp), %a0
    move.l 24(%sp), %d2
    lea 0xc00004, %a1
    lea 0xc00008, %a2
1:  cmpi.b #18, (%a2)                       | from line 18 on (while the blank lasts it shows more, or less)
    bne.s 1b
    moveq #18, %d3
2:  move.b (%a2), %d4
    cmp.b %d3, %d4
    beq.s 2b
    move.b %d4, %d3
    move.l #0xc0000000, (%a1)
    move.w (%a0)+, -4(%a1)
    move.l #0x40000010, (%a1)
    move.l (%a0)+, -4(%a1)
    subq.w #1, %d2
    bne.s 2b
    movem.l (%sp)+, %d2-%d4/%a2
    rts

| STATUS READS: asks_(record, lines) waits for the end of each line by reading the video chip's status, with a little work in between
    nop
asks_:
    movem.l %d2-%d3/%a2, -(%sp)
    move.l 16(%sp), %a0
    move.l 20(%sp), %d1
    lea 0xc00005, %a1
    moveq #0, %d0
    subq.w #1, %d1
1:  btst #2, (%a1)
    beq.s 1b
    move.w %d1, %d2
    andi.w #0x3e, %d2
    add.w (%a0,%d2.w), %d0
    rol.w #3, %d0
    add.w %d0, (%a0,%d2.w)
2:  btst #2, (%a1)
    bne.s 2b
    dbf %d1, 1b
    movem.l (%sp)+, %d2-%d3/%a2
    rts

| Z80 BUS: buses_(list, how many) takes the Z80's bus, writes one byte and gives it back
    nop
buses_:
    move.l 4(%sp), %a0
    move.l 8(%sp), %d1
    move.l %d2, -(%sp)
    lea 0xa11100, %a1
    subq.w #1, %d1
1:  move.w #0x100, (%a1)
2:  btst #0, (%a1)
    bne.s 2b
    move.b (%a0)+, 0xa01f10
    move.b 0xa01f11, %d0
    move.w #0, (%a1)
    moveq #14, %d2
3:  dbf %d2, 3b
    dbf %d1, 1b
    move.l (%sp)+, %d2
    rts

| SELF-MODIFYING: a line interrupt that is copied to RAM. It adds to the two addresses in its own instructions
    nop
own_:
    move.l #0xc0000000, 0xc00004
    move.w 0xffff8000.w, 0xc00000           | (these are put in by s_own)
    move.l #0x40020010, 0xc00004
    move.w 0xffff8000.w, 0xc00000
    addq.w #2, 0xff0000
    addq.w #2, 0xff0000
    rte
    nop
own_end:

| FM BUSY FLAG: chip_(list, how many) writes register and value, each after waiting until the chip isn't busy
    nop
chip_:
    move.l 4(%sp), %a0
    move.l 8(%sp), %d1
    lea 0xa04000, %a1
    subq.w #1, %d1
1:  tst.b (%a1)
    bmi.s 1b
    move.b (%a0)+, (%a1)
2:  tst.b (%a1)
    bmi.s 2b
    move.b (%a0)+, 1(%a1)
    dbf %d1, 1b
    rts

| UNROLLED CODE: copies_(code, a0, a1, a2, a3) jumps into the middle of one of the unrolled copies from slowcode.py
    nop
copies_:
    movem.l %a2-%a3, -(%sp)
    move.l 16(%sp), %a0
    move.l 20(%sp), %a1
    move.l 24(%sp), %a2
    move.l 28(%sp), %a3
    move.l 12(%sp), -(%sp)
    move.l (%sp)+, %d0
    pea 1f
    move.l %d0, -(%sp)
    rts
    nop
1:  movem.l (%sp)+, %a2-%a3
    rts
    .section .rodata
    .globl z80_mix, z80_mix_end
z80_mix: .incbin "build/mix.bin"
z80_mix_end:

#!/usr/bin/env python3
"""Makes beam.s: changes of the video chip at 28 places along a line, to see where each takes effect.
Each kind has three frames: the old value, the new value, and lines that change from one to the other."""
import sys
def vw(a, v): return f'C 0x{(0x4000 | a & 0x3fff) << 16 | a >> 14:08x},0x{v:04x}'
def cr(i, v): return f'C 0x{0xc0000000 | i * 2 << 16:08x},0x{v:04x}'
def vs(i, v): return f'C 0x{0x40000010 | i * 2 << 16:08x},0x{v:04x}'
def rg(r, v): return f'R 0x{0x8000 | r << 8 | v:04x}'
kinds = [ ('vsram', vs(0, 0), vs(0, 21)), ('hscroll', vw(0xfc00, 0), vw(0xfc00, 13)), ('cram0', cr(0, 0x222), cr(0, 0x0e0)), ('cram3', cr(3, 0x222), cr(3, 0xeee)),
    ('reg7', rg(7, 0), rg(7, 5)), ('reg2', rg(2, 0x30), rg(2, 0x28)), ('reg1', rg(1, 0x74), rg(1, 0x34)), ('reg12', rg(12, 0x81), rg(12, 0x89)), ('reg11', rg(11, 0), rg(11, 4)), ('reg0', rg(0, 0x14), rg(0, 0x34)) ]
o = open(sys.argv[1], 'w'); p = lambda *a: print(*a, file=o)
p('''    .text
    .long 0x01000000, start
    .rept 26
    .long start
    .endr
    .long hint, start, vint, start
    .rept 32
    .long start
    .endr
    .ascii "SEGA MEGA DRIVE (C)TEST 2026.DECBEAM"
    .org 0x1f0
    .ascii "JUE             "
    .macro C cmd, val
    move.l #\\cmd, (%a1)
    move.w #\\val, (%a0)
    .endm
    .macro R val
    move.w #\\val, (%a1)
    .endm
start: move.w #0x2700, %sr
    move.b 0xa10001, %d0
    andi.b #15, %d0
    beq.s 1f
    move.l #0x53454741, 0xa14000
1:  lea 0xc00000, %a0
    lea 0xc00004, %a1
    lea 0xff0100, %a3
    tst.w (%a1)
    moveq #0, %d7               | frame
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
    move.l #0x40200000, (%a1)   | tiles 1 to 64, noise
    move.w #1023, %d0
    move.l #0x12345678, %d1
5:  move.l %d1, %d2
    lsl.l #5, %d2
    eor.l %d2, %d1
    move.l %d1, %d2
    lsr.l #8, %d2
    lsr.l #5, %d2
    eor.l %d2, %d1
    move.l %d1, %d2
    andi.l #0x77777777, %d2
    move.w %d2, (%a0)
    dbf %d0, 5b
    move.l #0x60000002, (%a1)   | two maps: a000 and c000
    move.w #2047, %d0
6:  move.w %d0, %d1
    andi.w #63, %d1
    addq.w #1, %d1
    move.w %d1, (%a0)
    dbf %d0, 6b
    move.l #0x40000003, (%a1)
    move.w #2047, %d0
7:  move.w %d0, %d1
    mulu #7, %d1
    andi.w #63, %d1
    addq.w #1, %d1
    move.w %d1, (%a0)
    dbf %d0, 7b
    move.w #0x8174, (%a1)
main: stop #0x2000
    bra.s main
hint: not.w %d4
    beq.s old
    jmp (%a4)                   | the change, after so many NOPs
old: jmp (%a5)
regs: .word 0x8004,0x8134,0x8230,0x8300,0x8407,0x857c,0x8600,0x8700,0x8800,0x8900,0x8a03,0x8b00,0x8c81,0x8d3f,0x8e00,0x8f02,0x9001,0x9100,0x9200
pal: .word 0x222,0x00e,0x0e0,0x222,0x0ee,0xe0e,0xee0,0x888,0,0,0,0,0,0,0,0
vint: moveq #0, %d4
    lea 0xff2000, %a6
    cmpi.w #2, %d7
    bne.w 1f
    lea 0xff1000, %a6           | the status just after the interrupt, and the beam's place
    .rept 60
    move.w (%a1), (%a6)+
    .endr
    .rept 60
    move.w 4(%a1), (%a6)+
    .endr
1:  addq.w #1, %d7
    move.w %d7, %d0
    lsl.w #2, %d0
    lea frames(%pc), %a2
    move.l -4(%a2,%d0.w), %a2
''' + ''.join(f'    {a}\n' for n, a, b in kinds[:-1]) + '''    R 0x8004
    jmp (%a2)
    .balign 4''')
names = []; p('frames:')
for n, a, b in kinds:
    for k in 'oont': p(f'    .long f_{n}_{k}')
p('    .rept 40\n    .long f_end\n    .endr\nf_end: rte')
for n, a, b in kinds:
    p(f'''f_{n}_o: R 0x8004
    {a}
    rte
f_{n}_n: {b}
    rte
f_{n}_t: {a}
    lea t_{n}(%pc), %a4
    lea r_{n}(%pc), %a5
    lea 0xff0f00, %a6
    clr.w (%a6)
    R 0x8014
    rte
r_{n}: {a}
    rte
t_{n}: move.w 0xff0f00, %d0
    addi.w #10, 0xff0f00
    lea n_{n}(%pc), %a6
    suba.w %d0, %a6
    jmp (%a6)
    .rept 150
    nop
    .endr
n_{n}: {b}
    rte''')

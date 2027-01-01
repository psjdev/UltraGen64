#!/usr/bin/env python3
"""rounds.py OUT.bin: a cartridge for tests/n64.sh that keeps the 68000 busy in 4 x 60 short routines, which call each other. The color of
the picture is what they have computed, so it shows when one goes wrong. While it runs, t_md.c moves recompiled code together and clears it a part
at a time: jumps that are left over from either end in a crash or in another color."""
import random, sys
R = random.Random(1); d = bytearray(b'\x4e\x71' * 0x10000); w = lambda a, *v: d.__setitem__(slice(a, a + 2 * len(v)), b''.join(x.to_bytes(2, 'big') for x in v))
SHARED, SCENES, EACH = 16, 4, 60
at = lambda k: 0x1000 + k * 0x80
def jsr(k): return [0x4eb9, 0, at(k)]
def op():
    x, y = R.randrange(6), R.randrange(6); m = 0x8000 | R.randrange(64) * 2
    return R.choice([[0xd080 | y << 9 | x], [0xb180 | x << 9 | y], [0xe158 | R.randrange(8) << 9 | x], [0x640 | x, R.randrange(65536)], [0x4680 | x], [0x4840 | x], [0x31c0 | x, m], [0xd078 | x << 9, m]])
for k in range(SHARED + SCENES * EACH):
    c = []
    while len(c) < 24:
        c += op()
        if R.random() < .2: c += [0x6002 | R.randrange(2, 16) << 8, 0x5280 | R.randrange(6)]      # a branch over one
        if k >= SHARED and R.random() < .1: c += jsr(R.randrange(SHARED))
    w(at(k), *c, 0x4e75)
w(0, 0xff, 0xfe00, 0, 0x200)
for v in range(8, 256, 4): w(v, 0, 0x180)
w(0x180, 0x4e73); w(0x78, 0, 0x190); w(0x190, 0x2abc, 0xc000, 0, 0x3c80, 0x4e73)        # each frame: move.l #$c0000000,(a5); move.w d0,(a6)
w(0x100, *(int.from_bytes(b'SEGA GENESIS    '[i:i + 2], 'big') for i in range(0, 16, 2)))
c = [0x4bf9, 0xc0, 4, 0x4df9, 0xc0, 0] + [x for r in (0x8004, 0x8164, 0x8700, 0x8c81, 0x8f02) for x in (0x3abc, r)] + [0x7000 | r << 9 | r * 9 + 1 for r in range(6)] + [0x46fc, 0x2000]; begin = len(c)
for s in range(SCENES):
    c += [0x3c3c, 150]; loop = len(c)                                                       # some ten frames of it
    for k in range(EACH): c += jsr(SHARED + s * EACH + k)
    c += [0x51ce, (loop - len(c) - 1) * 2 & 0xffff]
w(0x200, *c, 0x6000, (begin - len(c) - 1) * 2 & 0xffff); assert 0x200 + len(c) * 2 + 4 < 0x1000
open(sys.argv[1], 'wb').write(d)

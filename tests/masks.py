#!/usr/bin/env python3
"""masks.py OUT.bin [SEED]: a cartridge for tests/n64.sh whose program shuts line interrupts out and lets them in again at random places, and
changes meanwhile how often they come. Each one adds the time at which it came to a sum, which is the color of the picture."""
import random, sys
R = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 1); d = bytearray(b'\x4e\x71' * 0x10000); w = lambda a, *v: d.__setitem__(slice(a, a + 2 * len(v)), b''.join(x.to_bytes(2, 'big') for x in v))
def op():
    x, y = R.randrange(6), R.randrange(6); m = 0x8000 | R.randrange(64) * 2
    return R.choice([[0xd080 | y << 9 | x], [0xb180 | x << 9 | y], [0xe158 | R.randrange(8) << 9 | x], [0x640 | x, R.randrange(65536)], [0x31c0 | x, m], [0xd078 | x << 9, m], [0xc0c0 | x << 9 | y]])
def work(n):
    c = []
    for k in range(n): c += op()
    if R.random() < .4: c += [0x3c3c, R.randrange(R.choice([6, 60, 400]))] + [0xd081] * R.randrange(1, 4); c += [0x51ce, -2 * R.randrange(1, 2) & 0xffff]      # a loop: dbf d6, to itself
    return c
reg = lambda r, v: [0x3abc, 0x8000 | r << 8 | v]
def shut(): return R.choice([[0x46fc, 0x2700], [0x46fc, 0x2400 | R.randrange(3) << 8], [0x007c, 0x0700]])      # move or ori to the status register
def let_in(): return R.choice([[0x46fc, 0x2300], [0x46fc, 0x2000], [0x027c, 0xf8ff], [0x4e72, 0x2300], [0x4e72, 0x2000]])      # or andi, or stop, which waits for one
def change(): return R.choice([reg(10, R.randrange(4)), reg(10, R.choice([0, 7, 30, 100, 255])), reg(0, 4) + work(3) + reg(0, 0x14), reg(0, 0x14), reg(1, 0x44) + work(2) + reg(1, 0x64)])
w(0, 0xff, 0xfe00, 0, 0x200)
for v in range(8, 256, 4): w(v, 0, 0x180)
w(0x180, 0x4e73); w(0x78, 0, 0x190); w(0x190, 0x2abc, 0xc000, 0, 0x3c87, 0x4e73)        # each frame: move.l #$c0000000,(a5); move.w d7,(a6)
w(0x70, 0, 0x1a0); w(0x1a0, 0xde6d, 4, 0xe75f, 0x4e73)                                 # each line interrupt: add.w 4(a5),d7 (where the picture is); rol.w #3,d7
w(0x100, *(int.from_bytes(b'SEGA GENESIS    '[i:i + 2], 'big') for i in range(0, 16, 2)))
c = [0x4bf9, 0xc0, 4, 0x4df9, 0xc0, 0] + [x for r in (0x8014, 0x8164, 0x8700, 0x8a02, 0x8c81, 0x8f02) for x in (0x3abc, r)] + [0x7000 | r << 9 | r * 9 + 1 for r in range(8)]; begin = len(c)
while len(c) < 0xf000:
    c += shut() + work(R.randrange(40))
    if R.random() < .3: c += change() + work(R.randrange(20))
    c += let_in() + work(R.randrange(30))
    if R.random() < .1: c += change()
w(0x200, *c, 0x4ef9, 0, 0x200 + begin * 2); assert len(d) == 0x20000
open(sys.argv[1], 'wb').write(d)

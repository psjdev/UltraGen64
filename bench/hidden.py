"""hidden.py GAME.bin MAP: does anything in the game look like the address of a tools' function that stands behind the end of another
one? UltraGen64 (hunt_step in src/jit.c) would then translate the tools before the tour, in the room that the tour needs. It is a
function without the nop before it, or a number that happens to look like an address: then the Makefile tries another place."""
import re, sys
d = open(sys.argv[1], 'rb').read(); m = open(sys.argv[2]).read()
lo, hi = (int(re.search(r'0x([0-9a-f]+) +' + n + r' = \.', m)[1], 16) for n in ('_tools_code', '_tools_code_end'))
w = lambda p: d[p] << 8 | d[p + 1]
for at in range(0x200, len(d) - 4, 2):
    p = w(at) << 16 | w(at + 2)
    if p & 1 or not lo <= p < hi: continue
    a, b = w(p - 2), w(p - 4)
    if a in (0x4e75, 0x4e73) or a >> 8 == 0x60 or a & 0xfff8 == 0x4ed0 or b in (0x6000, 0x4efa, 0x4ef8) or w(p - 6) == 0x4ef9:
        sys.exit(f'{at:x} looks like an address of the tools: {p:x}')

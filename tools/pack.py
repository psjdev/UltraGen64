#!/usr/bin/env python3
"""pack.py EMU.z64 GAME.bin OUT.z64 [RECORDING]: put a game behind the emulator, 2 MB in, where a flash cart's menu loads it.
With a recording (src/replay.h) the emulator plays that with the game, from power-on, and says at its end whether it was the same."""
import hashlib, sys
e, g = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
if len(g) % 16384 == 512 and g[8:10] == b'\xaa\xbb':       # a dump of a Super Magic Drive: 16 KB pieces, the odd bytes first
    g = b''.join(bytes(b for p in zip(g[i + 8192:i + 16384], g[i:i + 8192]) for b in p) for i in range(512, len(g), 16384))
far = b''
if len(sys.argv) > 4:
    r = open(sys.argv[4], 'rb').read()
    if hashlib.sha256(g).digest() != r[32:64]: sys.exit("The recording was made with another file of the game.")
    if len(e) > 0x100000: sys.exit("The emulator is too long for a recording.")
    if len(r) > 0xf0000: far, r = r, r[:12] + (0x800000).to_bytes(4, 'big') + r[16:64]       # more than about 2 hours: behind the game (from v0.2.9)
    e = e.ljust(0x100000, b'\0') + r
o = (e.ljust(0x200000, b'\0') + g).ljust(0x600000, b'\0')
open(sys.argv[3], 'wb').write(o.ljust(0x800000, b'\0') + far if far else o)

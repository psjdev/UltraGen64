#!/usr/bin/env python3
"""pack.py EMU.z64 GAME.bin OUT.z64: put a game behind the emulator, 2 MB in, where a flash cart's menu loads it."""
import sys
e, g = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
if len(g) % 16384 == 512 and g[8:10] == b'\xaa\xbb':       # a dump of a Super Magic Drive: 16 KB pieces, the odd bytes first
    g = b''.join(bytes(b for p in zip(g[i + 8192:i + 16384], g[i:i + 8192]) for b in p) for i in range(512, len(g), 16384))
open(sys.argv[3], 'wb').write((e.ljust(0x200000, b'\0') + g).ljust(0x600000, b'\0'))

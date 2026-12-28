#!/usr/bin/env python3
"""pack.py EMU.z64 GAME.bin OUT.z64: put a game behind the emulator, 2 MB in, where a flash cart's menu loads it."""
import sys
e, g = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
open(sys.argv[3], 'wb').write((e.ljust(0x200000, b'\0') + g).ljust(0x600000, b'\0'))

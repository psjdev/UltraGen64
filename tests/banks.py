#!/usr/bin/env python3
"""banks.py OUT.bin: the cartridge of 5 MB for tests/n64.sh, from tests/sprites/banks.bin (see banks.s there)."""
import os, sys
d = bytearray(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sprites', 'banks.bin'), 'rb').read().ljust(0x500000, b'\0'))
for k in range(10):
    o = k * 0x80000 + 0x7ff00; d[o:o + 2] = k.to_bytes(2, 'big'); d[o + 4:o + 10] = bytes([0x34, 0x3c, 0, k, 0x4e, 0x75])     # move.w #k,d2; rts
open(sys.argv[1], 'wb').write(d)

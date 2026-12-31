#!/usr/bin/env python3
"""recording.py GAME.bin BUTTONS OUT: a recording (src/replay.h) from the first controller's buttons, a byte for every picture since
power-on. Then REPLAY=OUT CHECK=1 host GAME.bin 0 /dev/null (tests/host.c) adds the check at the end."""
import hashlib, struct, sys
g, b = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
open(sys.argv[3], 'wb').write(struct.pack('>4sI4sII12x', b'PLAY', len(b), g[0x18c:0x190], 0, 0) + hashlib.sha256(g).digest() + bytes(x for c in b for x in (0, c)))

#!/usr/bin/env python3
"""slots.py: reads `objdump -d` and names each branch or jump that lies in the delay slot of another. What the processor does then isn't
defined; ares goes on as one would expect, other emulators don't."""
import re, sys
was = name = ''; bad = 0
for l in sys.stdin:
    if m := re.match(r'[0-9a-f]+ <(.*)>:', l): name, was = m[1], ''; continue
    if not (m := re.match(r'\s*([0-9a-f]+):\s+[0-9a-f]{8}\s+(\S+)', l)): continue
    now = re.match(r'(b(?!reak)\w*|j|jr|jal|jalr|eret)$', m[2])
    if was and now: print(f'{m[1]} in {name}: {m[2]} in the delay slot of {was}'); bad = 1
    was = m[2] if now and m[2] != 'eret' else ''
sys.exit(bad)

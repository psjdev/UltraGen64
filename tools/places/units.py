#!/usr/bin/env python3
"""units.py MAP: the functions that src/hot.txt can move (every section .text.X or .text.X.*): name, address, size.
A name that lies in several places is marked with "!": it stays where it is."""
import re
import sys

text = open(sys.argv[1]).read().split('Linker script and memory map')[1]
groups = {}
for m in re.finditer(r'^ \.text\.(\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) \S+', text, re.M):
    at, size = int(m[2], 16) & 0xffffffff, int(m[3], 16)
    if size and at:
        groups.setdefault(m[1].split('.')[0], []).append((at, at + size, m[1]))
for name, parts in groups.items():
    parts.sort()
    if all(b[0] - a[1] < 16 for a, b in zip(parts, parts[1:])):
        print(name, '%x' % parts[0][0], parts[-1][1] - parts[0][0])
    else:
        for at, end, part in parts:
            print('!' + part, '%x' % at, end - at)

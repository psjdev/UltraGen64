#!/usr/bin/env python3
"""layout.py PLACES UNITS [MIN_VISITS] > src/hot.txt: turns the places that search.cpp found into an order for the linker.
Functions with at least MIN_VISITS (8000) get their place, row after row of 16 KB; all the others fill the gaps in between,
those that ran at all not where translated code goes (from jit_hot_end on)."""
import sys

CACHE = 16384
START = 0x480                   # where the first function lies, behind the start-up code
TOGETHER = ('jit_entry', 'jit_regs', 'z80_entry', 'jit_cold'), ('jit_slow', 'jit_bytes')      # short branches lead from one to the other
APART = 'vblank', 'jit_hot_end', 'main'

unit = {}
for line in open(sys.argv[2]):
    name, at, size = line.split()
    unit[name] = int(at, 16) & 0x1fffffff, int(size)
least = int(sys.argv[3]) if len(sys.argv) > 3 else 8000
fixed, others = [], []
for line in open(sys.argv[1]):
    name, place, phase, _, visits = line.split()[:5]
    if name not in unit:
        continue
    size = unit[name][1]
    if int(visits) >= least and name not in APART:
        fixed.append((name, (int(place) * 32 + int(phase)) % CACHE, int(size)))
    elif name in unit and name not in APART:
        others.append(name)
fixed.append(('jit_hot_end', unit['jit_hot_end'][0] % CACHE, 8))        # translated code goes behind this place

rows, at = [], START            # name or None for a gap, size
seen = set()
while fixed:
    def gap(u):
        return (u[1] - at) % CACHE
    near = [u for u in fixed if u[0] in seen]
    best = min(near or fixed, key=lambda u: (gap(u), -u[2]))
    fixed.remove(best)
    seen.update(*(g for g in TOGETHER if best[0] in g))
    if gap(best):
        rows.append((None, at, gap(best)))
    at += gap(best)
    rows.append((best[0], at, best[2]))
    at += best[2]

known = {r[0] for r in rows} | set(others) | set(APART)
filler = sorted([(unit[n][1], n) for n in unit if n[0] != '!' and n not in known] + [(unit[n][1], n) for n in others], reverse=True)
used = set()
ran = set(others)
HOT = unit['jit_hot_end'][0] % CACHE
filler.sort(key=lambda u: (u[1] not in ran, -u[0]))
for name, at, size in rows:
    if name:
        print(name)
        continue
    end = at + size
    for length, f in filler:
        start = at + (unit[f][0] - at) % 16
        if f in ran and (start + length - 1) % CACHE >= HOT:
            continue
        if f not in used and start + length <= end - 32:     # (the 32: so that a few more bytes don't move all that follows)
            print(f)
            used.add(f)
            at = start + length
    print('@%d%s' % (end % CACHE, '!' if size > CACHE - 0x400 else ''))      # (!: to the next 16 KB, however near it is)
for length, f in filler:
    if f in others and f not in used:
        print(f)

#!/usr/bin/env python3
"""Tables of the FM chip, for C (fm_tables.h) and for the RSP (fm_tables.inc). usage: fm_tables.py OUTDIR"""
import math, sys
ls = [round(-math.log2(math.sin((i + .5) * math.pi / 512)) * 256) for i in range(256)]
logsin = [ls[i] if i < 256 else ls[511 - i] for i in range(512)]
ex = [round((2 ** (i / 256) - 1) * 1024) for i in range(256)]
exp = [((ex[i ^ 255] | 0x400) << 2) for i in range(256)]
hi = [[0,0,0,0], [1,0,0,0], [1,0,1,0], [1,1,1,0]]
def m(rate, cnt):
    k, p = rate >> 2, rate & 3
    if rate == 0: return 0          # a rate register of 0 never moves
    if rate < 48:
        s = 11 - k
        if cnt & ((1 << s) - 1): return 0
        q = cnt >> s & 7
        inc = q & 1 or (q == 4 and p & 1) or (q & 3 == 2 and p >> 1)
        return 2 if inc else 0
    return 1 << min(4, hi[p][cnt & 3] + k - 11)
rows = [[m(r, c) for r in range(64)] for c in [1, 3] + [1 << t for t in range(1, 12)] + [0]]
d = sys.argv[1]
def carr(t, n, a, dim=''): return 'static const %s %s[%s] = {%s};\n' % (t, n, dim, ','.join(map(str, a)))
with open(d + '/fm_tables.h', 'w') as f:
    # the loudest that never wraps on the RSP: six full voices are 6 * 260 * 20 = 31200, and the tone generator is added with a limit
    f.write('// made by tools/fm_tables.py\n#define FM_GAIN 20\n' + carr('u16', 'fm_logsin', logsin, 512) + carr('u16', 'fm_exp', exp, 256))
    f.write('static const u8 fm_egrow[14][64] = {%s};\n' % ','.join('{%s}' % ','.join(map(str, r)) for r in rows))
with open(d + '/fm_tables.inc', 'w') as f:
    def dump(n, kind, a):
        f.write(n + ':\n')
        for i in range(0, len(a), 16): f.write('    .%s %s\n' % (kind, ', '.join(map(str, a[i:i+16]))))
    dump('LOGSIN', 'half', [x * 2 for x in logsin]); dump('EXP', 'half', [x * 2 for x in exp]); dump('EGROW', 'byte', [x for r in rows for x in r])

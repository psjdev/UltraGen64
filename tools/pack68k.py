#!/usr/bin/env python3
"""Pack SingleStepTests/680x0 JSON into one binary for the PC and N64 tests.
usage: pack68k.py OUT PERFILE FILES...
Cases that end in an address error are left out (the emulator doesn't model them)."""
import gzip, json, os, struct, sys
from multiprocessing import Pool
R = ['d%d' % i for i in range(8)] + ['a%d' % i for i in range(7)]
def state(s):
    sup = s['sr'] >> 13 & 1
    sp, other = (s['ssp'], s['usp']) if sup else (s['usp'], s['ssp'])
    ram = dict(map(tuple, s['ram']))
    return [s[r] for r in R] + [sp, other, s['sr'], s['pc']], ram
def one(a):
    path, per = a
    out = []; name = os.path.basename(path)[:-8]
    for t in json.load(gzip.open(path)):
        i, f = t['initial'], t['final']
        ri, mi = state(i); rf, mf = state(f)
        for k, w in enumerate(i['prefetch']):
            mi[i['pc'] + 2*k] = w >> 8; mi[i['pc'] + 2*k + 1] = w & 255
        # words fetched later are in the bus log
        ok = i['pc'] % 2 == 0
        for tr in t['transactions']:
            if tr[0] in ('re', 'we'): ok = False
        # all vectors lead to 0x1400: an address error took more than 48 cycles
        if f['pc'] == 0x1400 and t['length'] >= 48: ok = False
        op = i['prefetch'][0]
        # known faults of this test set: the last bit out of a right shift longer than the operand
        # (it is the sign), and CHK's undefined N
        if name.startswith('ASR') and op & 0x20 and (op >> 6 & 3) != 3 and (i['d%d' % (op >> 9 & 7)] & 63) >= (8 << (op >> 6 & 3)): ok = False
        if name == 'CHK': ok = False
        if not ok: continue
        # keep to addresses a machine with 24 lines has
        mi = {k & 0xffffff: v for k, v in mi.items()}; mf = {k & 0xffffff: v for k, v in mf.items()}
        mm = {k: v for k, v in mf.items()}
        for k, v in mi.items(): mm.setdefault(k, v)
        b = struct.pack('>19I', *ri) + struct.pack('>19I', *rf) + struct.pack('>HHH', t['length'], len(mi), len(mm))
        for d in (mi, mm):
            for k, v in sorted(d.items()): b += struct.pack('>I', k << 8 | v)
        b += b'\0' * (-len(b) % 4)
        out.append(b)
        if len(out) >= per: break
    return name, out
if __name__ == '__main__':
    out, per, files = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
    with Pool(4) as p: res = p.map(one, [(f, per) for f in files], chunksize=2)
    with open(out, 'wb') as o:
        o.write(struct.pack('>I', len(res)))
        for name, cases in res:
            body = b''.join(cases)
            o.write(name.encode().ljust(16, b'\0')[:16] + struct.pack('>II', len(cases), len(body)) + body)
    print(sum(len(c) for _, c in res), 'cases')

#!/usr/bin/env python3
"""Pack SingleStepTests/z80 into text for t_z80. usage: packz80.py OUT PERFILE DIR"""
import json, os, sys
from multiprocessing import Pool
K = 'pc sp a f b c d e h l i r ix iy af_ bc_ de_ hl_ iff1 iff2 im'.split()
def one(a):
    p, n = a; o = []
    for t in json.load(open(p))[:n]:
        i, f = t['initial'], t['final']; pin = t.get('ports', [])
        q = [t['name'].replace(' ', '_')] + [i[k] for k in K] + [f[k] for k in K] + [len(t['cycles']), len(i['ram'])] + [x for r in i['ram'] for x in r] + [len(f['ram'])] + [x for r in f['ram'] for x in r]
        q += [pin[0][1] if pin and pin[0][2] == 'r' else -1]
        o.append(' '.join(map(str, q)))
    return o
if __name__ == '__main__':
    d = sys.argv[3]; fs = [(os.path.join(d, x), int(sys.argv[2])) for x in sorted(os.listdir(d)) if x.endswith('.json')]
    with Pool(4) as p, open(sys.argv[1], 'w') as o:
        for r in p.imap(one, fs, chunksize=16): o.write('\n'.join(r) + '\n')

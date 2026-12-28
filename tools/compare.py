#!/usr/bin/env python3
"""Run ROMs in this emulator (PC build) and in Genesis Plus GX, and compare pictures.
usage: compare.py OUTDIR FRAMES ROM[=input script]...   needs /tmp/host, /tmp/gpgx, CORE"""
import subprocess, sys, os, glob, shutil
import numpy as np
from multiprocessing import Pool
def ppm(p):
    b = open(p, 'rb').read(); h = b[:20].split(None, 4); w, hh = int(h[1]), int(h[2]); return np.frombuffer(b, np.uint8, w*hh*3, len(b) - w*hh*3).reshape(hh, w, 3)
def one(a):
    out, frames, spec = a; rom, _, inp = spec.partition('='); n = os.path.basename(rom)[:-4]; d = f'{out}/{n}'; shutil.rmtree(d, True); os.makedirs(d)
    for exe, k in (('/tmp/gpgx', 'g'), (os.environ.get('HOST', '/tmp/host'), 'h')):
        try: subprocess.run([exe, rom, str(frames), f'{d}/{k}', '1'] + ([inp] if inp else []), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=100)
        except subprocess.TimeoutExpired: return n, 'timeout', []
    res = []
    for t in range(frames // 10, frames - 5, frames // 10):
        g = ppm(f'{d}/g_{t:05d}.ppm'); best = (2, 0)
        for o in range(-5, 6):
            p = f'{d}/h_{t+o:05d}.ppm'
            if not os.path.exists(p): continue
            h = ppm(p)
            if h.shape != g.shape: e = 1.5
            else: e = float((np.abs(g.astype(np.int16) - h).max(2) > 40).mean())
            if e < best[0]: best = (e, o)
        res.append(best)
        import PIL.Image as I
        h = ppm(f'{d}/h_{t+best[1]:05d}.ppm'); H = max(g.shape[0], h.shape[0]); im = I.new('RGB', (650, H)); im.paste(I.fromarray(g), (0, 0)); im.paste(I.fromarray(h), (330, 0)); im.save(f'{d}/cmp_{t:05d}.png')
    for f in glob.glob(f'{d}/*.ppm'): os.remove(f)
    return n, '', res
if __name__ == '__main__':
    with Pool(4) as p:
        for n, m, r in p.imap(one, [(sys.argv[1], int(sys.argv[2]), s) for s in sys.argv[3:]]):
            print(f'{n:34s} {m} ' + ' '.join(f'{e*100:.1f}%({o:+d})' for e, o in r), flush=True)

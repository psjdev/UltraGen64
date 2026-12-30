"""Two recordings of the same play: what an ear could tell apart. Used by report.py.
Levels in third-octave bands, 40 ms long, a hundred times a second, in dB. Phases are left out on purpose: nobody hears them,
and a note that begins 60 microseconds later has quite another wave."""
import numpy as np
EDGES = 50 * 2 ** (np.arange(27) / 3)               # 50 Hz to 20 kHz
MID = np.sqrt(EDGES[1:] * EDGES[:-1])

def bands(x, rate, times=None):
    """dB of each band at each moment (or centred on these seconds)"""
    n = int(rate * .04); size = 4096; w = np.hanning(n); x = np.concatenate([np.zeros(n), x, np.zeros(2 * n)])
    if times is None: times = np.arange(int((len(x) - 3 * n) / rate * 100)) / 100
    at = np.clip((np.asarray(times) * rate).astype(int) + n - n // 2, 0, len(x) - n); out = np.empty((26, len(at)), np.float32)
    e = np.minimum(EDGES * size / rate + .5, size // 2 + .999); k0 = e.astype(int); part = e - k0        # bins that lie across an edge count in part, so that the rate of a recording makes no difference
    for a in range(0, len(at), 500):
        P = np.abs(np.fft.rfft(np.stack([x[k:k + n] for k in at[a:a + 500]]) * w, size, axis=1)) ** 2 / (w.sum() ** 2 / 4) / 1.5 / (size / n)
        c = np.concatenate([np.zeros((len(P), 1)), np.cumsum(P, 1)], 1); c = c[:, k0] + part * (c[:, k0 + 1] - c[:, k0])
        out[:, a:a + 500] = 10 * np.log10(np.diff(c, axis=1).T + 1e-1)
    return out

def loud(B): return (B > B.max(0) - 40) & (B.max(0) > 20)      # what counts: within 40 dB of the loudest at that moment

def difference(A, B):
    """b against a in dB, nan where neither is loud enough to matter"""
    n = min(A.shape[1], B.shape[1]); A, B = A[:, :n], B[:, :n]; return np.where(loud(A) | loud(B), B - A, np.nan)

def tell(name, D):
    v = D[np.isfinite(D)]
    if not len(v): return f'{name}: silent'
    return f'{name}: level {np.mean(v):+.2f} dB, usual difference {np.median(abs(v)):.2f} dB, 95% within {np.percentile(abs(v), 95):.1f} dB, over 6 dB {100 * np.mean(abs(v) > 6):.2f}%'

def by_band(D): return ' '.join('%d:%+.1f' % (MID[i], np.nanmean(D[i])) for i in range(26) if np.isfinite(D[i]).sum() > 50)

def align(a, ra, b, rb, first=6, step=.25, window=1.5, slack=.05):
    """moments of b that belong to a's hundredths of a second. Two emulators don't start together and drift, so the place is looked
    for again every quarter of a second, near the last one. Gives bands of a and of b at those moments, and the offset in seconds."""
    A = bands(a - a.mean(), ra); fine = 400; B = bands(b - b.mean(), rb, np.arange(int(len(b) / rb * fine)) / fine); n = A.shape[1]; at, off = [], []; last = None
    W = int(window * 100)
    for s in range(0, n - W, int(step * 100)):
        X = A[:, s:s + W]; m = loud(X)
        if m.any(0).mean() < .3: continue
        reach = first if last is None else slack; mid = 0 if last is None else last; best = None
        for o in np.arange(round((mid - reach) * fine), round((mid + reach) * fine) + 1):
            i = s * fine // 100 + np.arange(W) * fine // 100 + o
            if i[0] < 0 or i[-1] >= B.shape[1]: continue
            e = np.minimum(abs(B[:, i] - X), 20)[m].mean()
            if best is None or e < best[0]: best = (e, o / fine)
        if best: last = best[1]; at.append((s + W / 2) / 100); off.append(last)
    t = np.arange(n) / 100; o = np.interp(t, at, off) if at else np.zeros(n)
    i = np.clip(((t + o) * fine).round().astype(int), 0, B.shape[1] - 1); return A, B[:, i], o

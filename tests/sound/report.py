#!/usr/bin/env python3
"""report.py DIR LINES [PICTURE.png]: what tests/sound.sh recorded, in numbers and as a picture (that needs matplotlib)."""
import os, sys
from compare import *
T, L = sys.argv[1], int(sys.argv[2]); FM = 53267.0 if L == 262 else 52781.0; N64 = 53204.2 if L == 262 else 52800.2     # samples a second
six = lambda n: np.fromfile(f'{T}/{n}.chips', '<f4').reshape(-1, 6).astype(float)      # chips FM left, right, PSG; ours the same
raw = lambda n: np.fromfile(f'{T}/{n}.wav.raw', '<i2').reshape(-1, 2).mean(1)
gx = six('gx'); chips = gx[:, :2].mean(1) + gx[:, 2]; rows = []
def same(a, b): return bands(a - a.mean(), FM), bands(b - b.mean(), FM)
def row(name, A, B): D = difference(A, B); D[:, :50] = np.nan; print(tell(name, D)); rows.append((name, A, B, D)); return D      # (the first half second is the start of the recording itself)
row('chips, FM', *same(gx[:, 0] + gx[:, 1], gx[:, 3] + gx[:, 4])); row('chips, PSG', *same(gx[:, 2], gx[:, 5]))
A, B, o = align(chips, FM, raw('pc'), FM); row('PC build', A, B)
if os.path.exists(f'{T}/n64.f32') and os.path.getsize(f'{T}/n64.f32') > 1e6:
    n = np.fromfile(f'{T}/n64.f32', '<f4'); n = n[:len(n) // 2 * 2].reshape(-1, 2).mean(1) * 32768.0; A, B, o = align(chips, FM, n, N64); row('N64', A, B)
name, A, B, D = rows[-1]; print(f'{name} by frequency, dB:', by_band(D))
bad = [(np.nanmean(abs(D[:, i:i + 100])), i // 100) for i in range(0, D.shape[1] - 99, 100) if np.isfinite(D[:, i:i + 100]).sum() > 100]
print(f'{name}, seconds that differ most:', ', '.join('%d (%.1f dB)' % (s, d) for d, s in sorted(bad, reverse=True)[:6]))
if len(sys.argv) > 3:
    import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
    n = min(A.shape[1], B.shape[1]); f, ax = plt.subplots(4, 1, figsize=(12, 11), layout='constrained'); top = max(A.max(), B.max())
    show = lambda a, M, t, **k: (a.set_title(t, loc='left'), a.set_yticks([1, 7, 13, 19, 25], ['70 Hz', '280 Hz', '1.1 kHz', '4.5 kHz', '18 kHz']), a.set_ylabel('frequency'), f.colorbar(a.imshow(M, aspect='auto', origin='lower', extent=[0, n / 100, -.5, 25.5], **k), ax=a, label='dB'))
    show(ax[0], A[:, :n] - top, 'Genesis chips', vmin=-60, vmax=0, cmap='magma'); show(ax[1], B[:, :n] - top, f'UltraGen64, {name}', vmin=-60, vmax=0, cmap='magma')
    show(ax[2], np.ma.masked_invalid(D), 'Difference (UltraGen64 minus Genesis; white: none, grey: too quiet to hear)', vmin=-12, vmax=12, cmap=plt.matplotlib.colormaps['RdBu_r'].with_extremes(bad='0.85')); ax[2].set_xlabel('seconds')
    p = lambda M: [10 * np.log10(np.mean(10 ** (M[i, :n] / 10))) for i in range(26)]; a, b = p(A), p(B); m = max(a)
    ax[3].semilogx(MID, np.array(a) - m, color='0.45', lw=5, alpha=.5, label='Genesis chips'); ax[3].semilogx(MID, np.array(b) - m, color='#b2182b', lw=1.5, label='UltraGen64'); ax[3].set_title('Average loudness by frequency', loc='left')
    ax[3].set_xticks([100, 1000, 10000], ['100 Hz', '1 kHz', '10 kHz']); ax[3].set_ylabel('dB'); ax[3].legend(frameon=False); ax[3].grid(alpha=.3); f.savefig(sys.argv[3], dpi=130)

#!/usr/bin/env python3
"""What the meter in the timing emulator measured, as a table.
usage: meter.py show [-f FROM] [-t TO] ON.tsv [OFF.tsv]    averages and the worst picture, from picture FROM to TO; with
                                                           -b N the numbers printed are N higher (what meter.sh -w keeps
                                                           begins that much later)
       meter.py line [-f FROM] [-t TO] ON.tsv [OFF.tsv]    the most important of it in a line
       meter.py parts ON.tsv [OFF.tsv]                     GENBENCH60, a line for each of its parts
       meter.py functions NM.txt PROF [N]                  by function: time, cache misses, cycles lost to other chips
       meter.py halves SCRIPT PICTURE DIR                  a script for n64-run in two: DIR/a up to that picture, where it
                                                           saves the state DIR/st, and DIR/b, which goes on from there"""
import bisect, collections, re, signal, sys

PICTURE = 1567040                       # processor cycles between two pictures of an NTSC console
CHIPS = ['cpu', 'rsp', 'rdp', 'vi', 'pi', 'si', 'ai', 'refresh']
NAMES = dict(cpu='processor', rsp='RSP', rdp='RDP', vi='video output', pi='cartridge', si='controllers', ai='sound output',
             refresh='refresh', row='reopened rows')
JOBS = dict(copy='copying to the picture', texture='loading pixels', palette='loading colours', fill='filling',
            **{'1cycle': '1-cycle', '2cycle': '2-cycle'}, sync='syncs', setup='setting up', commands='waiting for commands',
            finish='last writes')
STALLS = dict(code='code', data='data', uncached='uncached reads', register='chip registers', writebuffer='a full write buffer')

def whole(rows): return [r for r in rows if abs(r[1] - PICTURE) < 8000]    # cut where the screen is turned on; interlaced ones differ

def load(path):
    """The pictures, the ROM's own lines (with the number of pictures before each) and the changes of the open row."""
    head, rows, text, changes = [], [], [], []
    for l in open(path, errors='replace'):
        l = l.rstrip('\n')
        if l == '# state loaded': rows, text = [], []
        elif l.startswith('#row '): _, b, a, c, n = l.split(); changes.append((int(b), a, c, int(n)))
        elif l.startswith('#'): text.append((len(rows), l[2:]))
        elif l.startswith('picture'): head = l.split('\t')
        else: rows.append([int(x) for x in l.split('\t')])
    return head, rows, text, changes

class Sum:
    """Averages and maxima in % of a picture."""
    def __init__(self, head, rows):
        rows = whole(rows)
        if not rows: sys.exit('no whole picture there')
        self.c = dict(zip(head, zip(*rows))); self.n = len(rows); self.first, self.last = rows[0][0], rows[-1][0]
        self.c['cpu_busy'] = [a - b for a, b in zip(self.c['length'], self.c['cpu_idle'])]; self.knows_idle = any(self.c['cpu_idle'])
    def avg(self, *names): return sum(sum(self.c[n]) for n in names) / self.n / PICTURE * 100
    def top(self, *names): return max(map(sum, zip(*(self.c[n] for n in names)))) / PICTURE * 100
stall = ['cpu_stall_' + s for s in STALLS]
def by(chip): return [f'{chip}_by_{o}' for o in CHIPS if o != chip] + [f'{chip}_by_row']
def cut(got, first, last): return Sum(got[0], [r for r in got[1][1:] if r[0] >= first and (last is None or r[0] < last)])

def halves(path, at, to):
    number = lambda x: int(x, 8 if re.fullmatch('0[0-7]+', x) else 0)
    first, then, buttons = [], None, 'input'
    for l in (open(path, errors='replace').read().splitlines() if path else []):
        w = l.split('#')[0].split()
        if not w: continue
        if w[0] in ('until', 'load-state', 'stop') and then is None: sys.exit(2)     # nobody knows when that is
        if then is not None: then.append(l); continue
        if w[0] == 'input': buttons = l
        if w[0] == 'wait':
            n = number(w[1])
            if n >= at: first.append(f'wait {at}'); then = [buttons] + [f'wait {n - at}'] * (n > at); continue
            at -= n
        first.append(l)
    if then is None: first.append(f'wait {at}'); then = [buttons]
    open(f'{to}/a', 'w').write('\n'.join(first + [f'save-state {to}/st', 'wait 1', 'stop']) + '\n')
    open(f'{to}/b', 'w').write('\n'.join([f'load-state {to}/st'] + then) + '\n')

def loop():
    """From the disassembly of main(): the loop around jit_ahead() and wait_ticks(), as N64_IDLE wants it."""
    at = {m[2]: int(m[1], 16) for m in re.finditer(r'^\s*([0-9a-f]+):.*\bjal\s.*<(jit_ahead|wait_ticks)>', sys.stdin.read(), re.M)}
    if len(at) == 2 and 0 < at['wait_ticks'] - at['jit_ahead'] < 64: print(f'{(at["jit_ahead"] & 0xffffffff) - 12:x}-{(at["wait_ticks"] & 0xffffffff) + 16:x},', end='')

def show(paths, first, last, base=0):
    got = [load(p) for p in paths]; on = cut(got[0], first, last); off = cut(got[1], first, last) if len(got) > 1 else None
    print(f'{on.n} pictures ({on.first + base} to {on.last + base}). Everything in % of a picture\'s time ({PICTURE} processor cycles).')
    print(f'{"":36}average  worst' + ('  unshared  sharing costs' if off else ''))
    def row(name, *cols, deep=0):
        print(f'{"  " * deep + name:36}{on.avg(*cols):7.1f}{on.top(*cols):7.1f}' + (f'{off.avg(*cols):10.1f}{on.avg(*cols) - off.avg(*cols):15.1f}' if off else ''))
    if on.knows_idle: row('processor busy', 'cpu_busy')
    row('  stands still for memory or chips' if on.knows_idle else 'processor stands still (waiting loops too)', *stall)
    for n, name in STALLS.items():
        if on.avg('cpu_stall_' + n) >= 0.05: row('for ' + name, 'cpu_stall_' + n, deep=2)
    row('RSP busy', 'rsp_busy'); row('moves data', 'rsp_dma', deep=1)
    row('RDP busy', 'rdp_busy')
    for j, name in JOBS.items():
        if on.avg('rdp_' + j) >= 0.05: row(name, 'rdp_' + j, deep=1)
    row('memory in use', *('bus_' + c for c in CHIPS))
    for c in CHIPS:
        if on.avg('bus_' + c) >= 0.05: row(NAMES[c], 'bus_' + c, deep=1)
    print('\nWaits for the memory, by who had it. The RSP goes on while its transfers wait, so not all of it is lost there.')
    print(f'{"":36}' + ''.join(f'{x:>17}' for x in ('processor', 'RSP\'s transfers', 'RDP')))
    for o in CHIPS + ['row']:
        v = [on.avg(f'{c}_by_{o}') if c != o else None for c in ('cpu', 'rsp', 'rdp')]
        if any(x and x >= 0.05 for x in v): print(f'  {NAMES[o]:34}' + ''.join(f'{"-" if x is None else f"{x:.1f}":>17}' for x in v))
    for name, f in ('together', on.avg), ('in the worst picture', on.top): print(f'  {name:34}' + ''.join(f'{f(*by(c)):17.1f}' for c in ('cpu', 'rsp', 'rdp')))
    if not sum(on.c['rdp_lists']): print('\nThe RDP got nothing to draw. Does the ROM stand still, or draw with the processor?')
    print(f'\nRDP still busy when its next list came: {sum(on.c["rdp_late"])} of {sum(on.c["rdp_lists"])}')
    print('Memory rows changed a picture, by bank: ' + ' '.join(f'{sum(on.c[f"rows_{b}"]) / on.n:.0f}' for b in range(8)))
    ch = got[0][3]; total = sum(n for *_, n in ch); ch = sorted((x for x in ch if x[1] != x[2]), key=lambda x: -x[3])[:6]
    if ch: print('Most often between two chips, in the whole run: ' + ', '.join(f'bank {b} {NAMES[a]} to {NAMES[c]} {100 * n / total:.0f}%' for b, a, c, n in ch))
    for k, (_, rows, text, _) in enumerate(got):
        t = [x for at, x in text if re.match(r'part|frame', x) and at and on.first <= rows[at - 1][0] <= on.last][-2:]
        if t: print(('\nThe ROM says' if not k else 'and unshared') + ':\n  ' + '\n  '.join(x[:230] for x in t))

HEAD = f'{"":4}{"processor busy":>20}{"RSP busy":>20}{"RDP busy":>20}'; HEAD2 = f'{"":4}' + f'{"average":>13}{"worst":>7}' * 3
def short(on, off):
    """Sharing costs the processor what it waits; the others work on meanwhile, so for them it is how much longer they take."""
    known = lambda c: c != 'cpu_busy' or on.knows_idle
    f = lambda c: f'{on.avg(c):13.1f}{on.top(c):7.1f}' if known(c) else f'{"?":>13}{"?":>7}'
    text = ''.join(f(c) for c in ('cpu_busy', 'rsp_busy', 'rdp_busy'))
    if not off: return text
    return text + (f'{on.avg(*by("cpu")):20.1f}' if on.knows_idle else f'{"?":>20}') + ''.join(f'{on.avg(c) - off.avg(c):7.1f}' for c in ('rsp_busy', 'rdp_busy'))

def table(rows, off, width=4):
    print(f'{"":{width}}' + HEAD[4:] + (f'{"sharing costs":>34}' if off else '')); print(f'{"":{width}}' + HEAD2[4:] + (f'{"processor":>20}{"RSP":>7}{"RDP":>7}' if off else ''))
    for name, a, b in rows: print(f'{name:<{width}}' + short(a, b))

def parts(paths):
    """A part's own line comes when it ends; its first 20 pictures build it up. The title is in part 1."""
    def split(path):
        head, rows, text, _ = load(path); got = {}
        for at, l in text:
            m = re.match(r'part (\d+): (\d+) frames', l); n = m and int(m[2])
            if n and n > 30 and int(m[1]) not in got: got[int(m[1])] = Sum(head, rows[max(0, at - n) + 20:at])
        return got
    on, off = split(paths[0]), split(paths[1]) if len(paths) > 1 else {}
    table([(n, s, off.get(n)) for n, s in on.items()], off)

def functions(nm, prof, n):
    s = [x.split() for x in open(nm)]; s = sorted((int(a[0], 16) & 0xffffffff, a[-1]) for a in s if len(a) >= 3 and a[-2] in 'tTwW'); k = [a for a, _ in s]; end = s[-1][0] + 4096
    name = lambda a: '(translated code)' if a > end else s[bisect.bisect(k, a) - 1][1] if a >= k[0] else '(vectors)'
    c = collections.defaultdict(lambda: [0] * 5)
    for suffix, at in (('', 0), ('.m', 1), ('.lost', 3)):
        for l in open(prof + suffix):
            a, *v = l.split()
            for i, x in enumerate(v): c[name(int(a, 16))][at + i] += int(x)
    t = [sum(v[i] for v in c.values()) for i in range(5)]
    print(f'{"time %":>7}{"code misses":>13}{"data misses":>13}{"lost to other chips %":>23}{"stands still %":>16}')
    for f, v in [('all', t)] + sorted(c.items(), key=lambda x: -x[1][0])[:n]:
        print(f'{100 * v[0] / t[0]:7.1f}{v[1]:13}{v[2]:13}{100 * v[3] / t[0]:23.2f}{100 * v[4] / t[0]:16.1f}  {f}')

if __name__ == '__main__':
    signal.signal(signal.SIGPIPE, signal.SIG_DFL)       # quiet in "| head"
    a = sys.argv[1:]; first, last, base = 0, None, 0
    if not a: sys.exit(__doc__)
    what = a.pop(0)
    while a and a[0] in ('-f', '-t', '-b'):         # -b: that many pictures went before
        o, n = a.pop(0), int(a.pop(0))
        if o == '-f': first = n
        elif o == '-t': last = n
        else: base = n
    if what == 'show': show(a, first, last, base)
    elif what == 'line': table([('', cut(load(a[0]), first, last), cut(load(a[1]), first, last) if len(a) > 1 else None)], len(a) > 1)
    elif what == 'parts': parts(a)
    elif what == 'functions': functions(a[0], a[1], int(a[2]) if len(a) > 2 else 28)
    elif what == 'loop': loop()
    elif what == 'halves': halves(a[0], int(a[1]), a[2])
    else: sys.exit(__doc__)

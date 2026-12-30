#!/usr/bin/env python3
"""release.py: from a version of main to a release on GitHub. CONTRIBUTING.md, "Making a release", has the whole way.

  release.py rom v0.2.5                    build that version's ROMs into build/v0.2.5 and write their sums into releases/v0.2.5.json
  release.py record v0.2.5 TABLE GAMES     add the result of the games played: TABLE has a row for each file in the folder GAMES
  release.py check OUT                     what GitHub does: build the version that has no tag yet again, refuse it if anything doesn't
                                           fit, and put the release's files into OUT and its text into OUT.md

TABLE is separated by tabs. Its first line names the columns, in any order: file; n64 (full, drops, fails or none); n64_note, which says
why for none; genprof.z64, the SHA-256 of the ROM that the game was played with in ares, or its first 16 digits or more; ultragen64.z64,
the same for the ROM that it was started with in ares for some seconds. Only rows with none leave these empty. A column gopher64 may name
the ultragen64.z64 that a game was played with in gopher64 too, and is empty for the others. Further columns are left alone.
"""
import datetime, hashlib, json, os, pathlib, re, shutil, subprocess, sys, tempfile
TOP = pathlib.Path(__file__).resolve().parent.parent
RELEASES = TOP / 'releases'
ROMS = ['ultragen64.z64', 'genprof.z64']     # the emulator, and the same with a log, which plays the library
GAME = 'genbench60-n64.z64'                  # the test game in the emulator
MANY, LIBRARY = 100, 900                     # so many games are played at least, and for a big version (v1.0.0, v2.0.0)
BEFORE = 'v0.2.4', 'fe4811d'                 # the last version that was handed out before releases were made on GitHub, and its commit
RESULTS = {'full': 'no picture lost, no gap in the sound', 'drops': 'pictures lost or gaps in the sound',
           'fails': "stops, or doesn't start", 'none': 'not played'}

def tell(kind, what):
    """a line that GitHub also shows on the page of the run"""
    if os.environ.get('GITHUB_ACTIONS'): print(f'::{kind}::' + what.replace('%', '%25').replace('\n', '%0A'), flush=True)
    else: print(what, flush=True)
def refuse(why): tell('error', f'NO RELEASE: {why}'); sys.exit(1)
def git(*a, **k): return subprocess.run(['git', *a], cwd=TOP, capture_output=True, text=True, **k).stdout.strip()
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()
def compiler():
    """with its place, because that is in the ROM too"""
    at = os.environ.get('N64_INST', '/opt/libdragon')
    try: return subprocess.run([f'{at}/bin/mips64-elf-gcc', '--version'], capture_output=True, text=True).stdout.split('\n')[0] + f' in {at}'
    except OSError: refuse(f'no compiler in {at}, see N64_INST in README.md')

def number(v):
    """v0.3.0-beta.2 as something that sorts: the parts after the hyphen come before the version without them"""
    m = re.fullmatch(r'v(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-([a-z]+)\.([1-9]\d*))?', v)
    if not m or len(v) > 24: refuse(f'{v!r} is no version; they look like v0.2.5 or v0.3.0-beta.1')
    return (*map(int, m.group(1, 2, 3)), m[4] is None, m[4] or '', int(m[5] or 0))

def tags(): return sorted((t for t in git('tag', check=True).split('\n') if re.match(r'v\d', t)), key=number)
def last(final=False):
    """the last release and its place in the history; with final, the last one that wasn't a pre-release"""
    old = [t for t in tags() if not final or '-' not in t]
    return (old[-1], old[-1]) if old else BEFORE
def is_next(v):
    if number(v) <= number(last()[0]): refuse(f'{v} is not above {last()[0]}, the last release')

def build(v, to):
    """the ROMs from the files as they are committed, so that nothing else that lies around gets in"""
    with tempfile.TemporaryDirectory() as t:
        tree = subprocess.run(['git', 'archive', 'HEAD'], cwd=TOP, check=True, capture_output=True).stdout
        subprocess.run(['tar', 'x', '-C', t], input=tree, check=True)
        r = subprocess.run(['make', f'-j{os.cpu_count()}', f'RELEASE={v}', *ROMS], cwd=t, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if r.returncode: refuse(f'the build fails\n{r.stdout[-3000:]}')
        to.mkdir(parents=True, exist_ok=True)
        for f in ROMS: shutil.copy(f'{t}/{f}', to / f)
        subprocess.run([sys.executable, f'{t}/tools/pack.py', to / ROMS[0], f'{t}/bench/bench.bin', to / GAME], check=True)
    return {f: sha(to / f) for f in [*ROMS, GAME]}

def rom(v):
    if git('remote') and subprocess.run(['git', 'fetch', '-q', '--tags', 'origin'], cwd=TOP).returncode: refuse('GitHub does not say which versions are out')
    is_next(v)
    if git('status', '--porcelain', '--', '.', ':!releases', check=True): refuse('there are changes that are not committed')
    to = TOP / 'build' / v; sums = build(v, to)
    RELEASES.mkdir(exist_ok=True)
    save(v, {'commit': git('rev-parse', 'HEAD', check=True), 'compiler': compiler(), 'roms': sums})
    for f, s in sums.items(): print(s, to / f)
    print(f'Now play {least(v)} games or more with these, and write releases/{v}.md.')

def save(v, d): (RELEASES / f'{v}.json').write_text(json.dumps(d, indent=2) + '\n')
def load(v):
    try: return json.loads((RELEASES / f'{v}.json').read_text())
    except (FileNotFoundError, json.JSONDecodeError) as e: refuse(f'releases/{v}.json, which "release.py rom {v}" writes: {e}')

def record(v, table, games):
    number(v); d = load(v)
    lines = [[c.strip() for c in l.split('\t')] for l in open(table, encoding='utf-8-sig', errors='replace').read().split('\n') if l.strip()] or [[]]
    head, rows = lines[0], [dict.fromkeys(lines[0], '') | dict(zip(lines[0], l)) for l in lines[1:]]
    if missing := {'file', 'n64', 'n64_note', *ROMS} - set(head): refuse(f'the table has no column {", ".join(sorted(missing))}')
    files = [r['file'] for r in rows]; there = {f for f in os.listdir(games) if not f.startswith('.')}; bad = []
    bad += [f'{f}: more than one row' for f in sorted({f for f in files if files.count(f) > 1})]
    bad += [f'{f}: no row' for f in sorted(there - set(files))] + [f'{f}: not in {games}' for f in sorted(set(files) - there)]
    for r in rows:
        if r['n64'] not in RESULTS: bad.append(f'{r["file"]}: the result is {r["n64"]!r}')
        elif r['n64'] == 'none':
            if not r['n64_note']: bad.append(f'{r["file"]}: not played, and no note says why')
        elif other := [f for f in ROMS if len(r[f]) < 16 or not d['roms'][f].startswith(r[f].lower())]:
            bad.append(f'{r["file"]}: played with another {other[0]} ({r[other[0]] or "no sum"})')
        elif (g := r.get('gopher64')) and (len(g) < 16 or not d['roms'][ROMS[0]].startswith(g.lower())): bad.append(f'{r["file"]}: another ROM in gopher64 ({g})')
    if bad: refuse(f'the run is not complete, {len(bad)} faults\n' + '\n'.join(bad[:20]))
    d['library'] = {'date': datetime.date.today().isoformat(), 'table': sha(pathlib.Path(table)), **{k: sum(r['n64'] == k for r in rows) for k in RESULTS},
                    'why none': sorted({r['n64_note'] for r in rows if r['n64'] == 'none'}), 'gopher64': sum(bool(r.get('gopher64')) for r in rows)}
    complete(v, d['library']); save(v, d); print(json.dumps(d['library'], indent=2))

def least(v): major, minor, patch = number(v)[:3]; return LIBRARY if major and not minor and not patch else MANY
def played(l): return sum(l[k] for k in RESULTS if k != 'none')
def complete(v, l):
    if played(l) < least(v): refuse(f'only {played(l)} games were played, {v} needs at least {least(v)}')

def text(v, d):
    l = d['library']; old, since = last('-' not in v); site = f'https://github.com/{os.environ.get("GITHUB_REPOSITORY", "psjdev/UltraGen64")}'
    also = f'{l["gopher64"]} of the games were played in gopher64 too. ' if l['gopher64'] else ''
    out = [(RELEASES / f'{v}.md').read_text().strip(), '', '## The games played with this version', '',
           f'{played(l)} of the {played(l) + l["none"]} games of the test library were played with exactly this build, by a robot in ares, an emulator of the N64, not on a real console. '
           f'{also}The run was finished on {l["date"]}.', '',
           '| Result | Games |', '|---|---:|', *(f'| {RESULTS[k]}{": " + ", ".join(l["why none"]) if k == "none" else ""} | {l[k]} |' for k in RESULTS if l[k])]
    out += ['', f'## All changes since {old}', '', git('log', '--no-merges', '--format=- %s', f'{since}..HEAD', '--', '.', ':!releases', check=True), '',
            f'[Compare the files]({site}/compare/{since}...{v})']
    return '\n'.join(out) + '\n'

def changed(since):
    r = subprocess.run(['git', 'diff', '--stat', since, 'HEAD', '--', 'src', 'rsp', 'bench/bench.bin', 'Makefile', 'tools/order.sh', 'tools/pack.py'],
                       cwd=TOP, capture_output=True, text=True)
    return f'(commit {since!r} is not here)' if r.returncode else r.stdout or 'nothing in the emulator'

def check(out):
    names = {p.stem for p in RELEASES.glob('v*.*') if p.suffix in ('.json', '.md')}
    new = sorted(names - set(tags()), key=number)
    if len(new) > 1: refuse(f'more than one version without a tag: {", ".join(new)}')
    if new:
        v = new[0]; is_next(v); d = load(v); out = pathlib.Path(out).resolve()
        now = build(v, out)
        if other := [f for f in now if now[f] != d.get('roms', {}).get(f)]:
            refuse(f'{", ".join(other)}: not the ROM that the games were played with\n'
                   f'Compiler then: {d.get("compiler")}\nCompiler now:  {compiler()}\nChanged since:\n{changed(d.get("commit", ""))}')
        tell('notice', f'{v}: the ROMs are the same as those built for the run, bit for bit')
        if 'library' not in d: refuse(f'no games have been played with {v} yet; "release.py record" adds the result')
        complete(v, d['library'])
        notes = RELEASES / f'{v}.md'
        if not notes.exists() or not notes.read_text().strip(): refuse(f'releases/{v}.md, the notes, is missing')
        (out / 'genprof.z64').unlink()
        shutil.copy(TOP / 'bench/bench.bin', out / 'genbench60.bin'); shutil.copy(TOP / 'tools/pack.py', out / 'pack.py')
        (out / 'SHA256SUMS').write_text(''.join(f'{sha(p)}  {p.name}\n' for p in sorted(out.iterdir()) if p.name != 'SHA256SUMS'))
        pathlib.Path(f'{out}.md').write_text(text(v, d))
        print(f'{v} is ready')
    else: print('Every version in releases/ has its tag, nothing to do')
    if o := os.environ.get('GITHUB_OUTPUT'): open(o, 'a').write(f'version={new[0] if new else ""}\n')

if __name__ == '__main__':
    todo = {('rom', 1): rom, ('record', 3): record, ('check', 1): check}.get((sys.argv[1] if len(sys.argv) > 1 else '', len(sys.argv) - 2))
    if not todo: sys.exit(__doc__)
    todo(*sys.argv[2:])

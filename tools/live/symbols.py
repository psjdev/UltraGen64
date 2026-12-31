#!/usr/bin/env python3
"""symbols.py NM ELF MAP: the emulator's functions and variables for the page, as JSON: [address, bytes, name, group, source file]
Groups: 0 the rest, 3 the translators, 4 picture and video chip, 5 sound (1 and 2 are translated code, which has no names)."""
import bisect, json, os, re, subprocess, sys
GROUP = {**dict.fromkeys(['jit.c', 'z80jit.c', 'svpjit.c'], 3), **dict.fromkeys(['vdp.c', 'draw.c', 'rcp.c', 'mid.c', 'lines.c', 'fast.c', 'bulk.c', 'vdp_queue.S', 'rsp_cols.S', 'rsp_plan.S', 'rsp_sprites.S', 'rsp_gather.S', 'rsp_vdp.S', 'rsp_colors.S'], 4), **dict.fromkeys(['sound.c', 'rsp_fm.S'], 5)}
found, names, pieces = {}, {}, []      # pieces: which file each stretch of memory comes from, by the linker's map
for m in re.finditer(r'^ \.\S+\s+0x(80\w{6})\s+0x(\w+) (\S+)$', open(sys.argv[3]).read(), re.M):
    if int(m[2], 16): pieces.append((int(m[1], 16) - 0x80000000, int(m[2], 16), os.path.basename(m[3])))
pieces.sort()
def comes_from(a):
    k = bisect.bisect(pieces, (a, 1 << 30)) - 1
    if k < 0 or a >= pieces[k][0] + pieces[k][1]: return ''
    o = pieces[k][2]; o = o[o.find('(') + 1:].rstrip(')')[:-2]; return source.get(o, o + '.c')
source = {os.path.splitext(f)[0]: f for f in os.listdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../src')) if f.endswith(('.c', '.S'))}
for l in subprocess.run([sys.argv[1], '-nSl', sys.argv[2]], capture_output=True, text=True, check=True).stdout.splitlines():
    l, _, place = l.partition('\t'); f = l.split()
    if len(f) == 3: f.insert(1, '0')
    if len(f) != 4 or not 0x80000000 <= int(f[0], 16) & 0xffffffff < 0x80800000: continue
    a, size, kind, name = (int(f[0], 16) & 0xffffffff) - 0x80000000, int(f[1], 16), f[2].lower(), f[3]; file = place.rsplit(':', 1)[0].rsplit('/', 1)[-1]
    file = file or comes_from(a)
    if kind not in 'tdbrvw' or name.startswith(('__', '.L', '$')) and not size: continue
    if kind != 't' and (name not in names or f[2].isupper()): names[name] = a       # (a place can have two names)
    old = found.get((a, kind == 't'))
    if not old or size > old[1] or size == old[1] and name.endswith('_end') < old[2].endswith('_end'): found[a, kind == 't'] = [a, size, name, 4 if name == 'fr' else GROUP.get(file, 0), file]      # (fr: the picture as noted for drawing)
code = sorted(v for (_, t), v in found.items() if t); data = sorted(v for (_, t), v in found.items() if not t)
code = [[0, 0x188, 'interrupt vectors', 0, '']] + [f for f in code if f[0] >= 0x400]
for f, g in zip(code, code[1:] + [[code[-1][0] + (code[-1][1] or 64)]]): f[1] = min(f[1], g[0] - f[0]) if f[1] else g[0] - f[0]       # assembly has no sizes
data = [[a, z or min(256, b[0] - a), n, *r] for (a, z, n, *r), b in zip(data, data[1:] + [[1 << 31]])]
json.dump({'code': [f for f in code if f[1] >= 4], 'data': [d for d in data if d[1]], 'names': names}, sys.stdout, separators=(',', ':'))

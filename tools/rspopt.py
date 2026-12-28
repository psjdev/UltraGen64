#!/usr/bin/env python3
"""rspopt.py UCODE.S SECONDS [NAME...]: schedules the regions between OPT_BEGIN name / OPT_END name of a ucode.
The result goes to rsp/opt/UCODE_NAME.inc, which the source takes instead of the plain code unless built with -DPLAIN."""
import sys, subprocess, os, re
src, secs, only = sys.argv[1], sys.argv[2], sys.argv[3:]; N = '/opt/libdragon'; T = N + '/bin/mips64-elf-'; base = os.path.basename(src)[:-2]
subprocess.check_call([T+'gcc', '-march=mips1', '-mabi=32', '-DPLAIN', '-I'+N+'/mips64-elf/include', '-Isrc', '-L'+N+'/mips64-elf/lib', '-nostartfiles', '-Wl,-Trsp.ld', '-o', '/tmp/opt.elf', src])
sym = dict((l.split()[2], int(l.split()[0], 16)) for l in subprocess.check_output([T+'nm', '/tmp/opt.elf'], text=True).splitlines() if len(l.split()) == 3)
subprocess.check_call([T+'objcopy', '-O', 'binary', '-j', '.text', '/tmp/opt.elf', '/tmp/opt.bin']); text = open('/tmp/opt.bin', 'rb').read(); t0 = sym['_start'] & 0xfff
os.makedirs('rsp/opt', exist_ok=True)
for n in sorted(s[6:-6] for s in sym if s.startswith('__opt_') and s.endswith('_begin')):
    if only and n not in only: continue
    a, b = (sym[f'__opt_{n}_{e}'] & 0xfff for e in ('begin', 'end')); open('/tmp/optr.bin', 'wb').write(text[a:b])
    subprocess.check_call(['/tmp/rspopt', '/tmp/optr.bin', '/tmp/opto.bin', secs, '4', hex(sym.get(f'__opt_{n}_vpool', 0) & 0xffffffff), hex(sym.get(f'__opt_{n}_spool', 0) & 0xffffffff)]); o = open('/tmp/opto.bin', 'rb').read()
    w = ['0x' + o[i:i+4].hex() for i in range(0, len(o), 4)]; while_nop = [x for x in w if x != '0x00000000'] 
    open(f'rsp/opt/{base}_{n}.inc', 'w').write('# made by tools/rspopt.py from ' + src + '\n' + ''.join('    .word ' + ', '.join(while_nop[i:i+8]) + '\n' for i in range(0, len(while_nop), 8)))

#!/usr/bin/env python3
"""page.py BUILD EMU.z64 SYMBOLS.json BENCH.bin OUT.html: the page as one file that needs no server"""
import base64, gzip, os, sys
build, emu, symbols, bench, out = sys.argv[1:]; web = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'web'); read = lambda *p: open(os.path.join(*p), 'rb').read()
page = read(web, 'index.html').decode(); worker = b'\n'.join([read(build, 'live.js'), read(web, 'dis.js'), read(web, 'worker.js')])
data = {'worker': worker, 'wasm': read(build, 'live.wasm'), 'rom': read(emu), 'symbols': read(symbols), 'bench': read(bench)}
pack = ''.join('<script type="text/plain" id="d-%s">%s</script>\n' % (k, base64.b64encode(gzip.compress(v, 9, mtime=0)).decode()) for k, v in data.items())
page = page.replace('<link rel="stylesheet" href="page.css">', '<style>\n%s</style>' % read(web, 'page.css').decode()).replace('<script src="page.js"></script>', pack + '<script>\n%s</script>' % read(web, 'page.js').decode())
open(out, 'w').write(page); print(out, len(page))

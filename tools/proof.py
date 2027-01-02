#!/usr/bin/env python3
"""proof.py PROOF.json GAME.bin OUT.z64 [EMU.z64]: make the ROM that plays a whole game by itself (proofs/README.md)
Downloads the emulator that PROOF names, unless EMU is given, checks the emulator, the recording and your game file by their SHA-256, and
puts the three together. If ARES is set (tools/emu.sh), the play also runs there, in about the time the game takes, and its last line is shown."""
import gzip, hashlib, json, os, subprocess, sys, tempfile, urllib.request
if len(sys.argv) < 4: sys.exit(__doc__)
at, here = os.path.dirname(os.path.abspath(sys.argv[1])), os.path.dirname(os.path.abspath(__file__))
p = json.load(open(sys.argv[1])); game, out = sys.argv[2:4]; e = p['emulator']
def check(what, data, want):
    if hashlib.sha256(data).hexdigest() != want: sys.exit(f"{what} is another file than the one in the proof (SHA-256 {want}).")
    print(f"{what}: the right file")
play = gzip.open(os.path.join(at, p['recording']['file'])).read()
check('Game', open(game, 'rb').read(), p['game']['sha256'])
check('Recording', play, p['recording']['sha256'])
emu = open(sys.argv[4], 'rb').read() if len(sys.argv) > 4 else urllib.request.urlopen(e['url']).read()
check('Emulator ' + e['version'], emu, e['sha256'])
with tempfile.NamedTemporaryFile(suffix='.z64') as t, tempfile.NamedTemporaryFile(suffix='.play') as r:
    t.write(emu); t.flush(); r.write(play); r.flush(); subprocess.run([sys.executable, here + '/pack.py', t.name, game, out, r.name], check=True)
print(f"{out} is ready. It plays {p['recording']['frames']} frames, about {p['recording']['frames'] / p['recording'].get('frames_per_second', 59.92) / 60:.0f} minutes.")
if os.environ.get('ARES'):
    r = subprocess.run([here + '/emu.sh', out, '14400', '59'], capture_output=True).stdout.decode('latin1')
    end = [l for l in r.splitlines() if l.startswith('replay: end')]; print(end[-1] if end else 'It did not come to the end.')
    sys.exit(not end or 'Same as recorded' not in end[-1])

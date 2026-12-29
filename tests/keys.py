# keys.py "S w40 D3 S h..." : prints the input script that tests/host.c takes (frame:buttons in hex, ...).
# S start, A B C, U D L R; a number behind it: so often. wN waits N pictures, hRN holds right for N pictures.
import sys
BIT = dict(S=0x80, A=0x40, C=0x20, B=0x10, R=8, L=4, D=2, U=1); t = 0; out = []
def press(k, n):
    global t
    out.append(f'{t}:{BIT[k]:x}'); out.append(f'{t + n}:0'); t += n + 4
for w in sys.argv[1].split():
    if w[0] == 'w': t += int(w[1:])
    elif w[0] == 'h': press(w[1], int(w[2:]))
    else:
        for _ in range(int(w[1:] or 1)): press(w[0], 4)
print(','.join(out))

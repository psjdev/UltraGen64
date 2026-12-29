#!/bin/bash
# n64.sh: the N64 build plays the first 100 pictures of the test game in ares; they and their sound must be the same as the
# PC build's (tests/golden/genbench60.txt). So must those of tests/sprites/marks.bin. Then random 68000 programs, translated and interpreted (t_jit1 to 3).
# Needs libdragon, Xvfb and ares (see tools/emu.sh).
cd "$(dirname "$0")/.." && T=$(mktemp -d) && trap 'rm -r "$T"' EXIT || exit 1; bad=0
tools/mk.sh t_md.z64 t_jit1.z64 t_jit2.z64 t_jit3.z64 || exit 1
python3 tools/pack.py t_md.z64 bench/bench.bin $T/md.z64; python3 tools/pack.py t_md.z64 tests/sprites/marks.bin $T/marks.z64
${CC:-gcc} -O2 -w tests/host.c src/{m68k,z80,vdp,md,wait,cart,sound,fmref,render_ref}.c -lm -o $T/host && COLOURS=1 HASH=1 $T/host tests/sprites/marks.bin 100 $T/x 100000 > $T/marks.pc || exit 1
tools/emu.sh $T/md.z64 150 51 > $T/md & for k in 1 2 3; do tools/emu.sh t_jit$k.z64 150 5$((k + 1)) > $T/j$k & done; wait; tools/emu.sh $T/marks.z64 60 51 > $T/marks
d=$(paste -d' ' <(grep -a '^F ' $T/md | cut -d' ' -f1-4) <(head -100 tests/golden/genbench60.txt) | awk '$1 == "F" && $3 == $7 && $4 == $8 { n++ } END { print n + 0 }')
echo "$d of 100 pictures the same"; [ "$d" = 100 ] || bad=1
d=$(paste -d' ' <(grep -a '^F ' $T/marks | tr -d '\r' | cut -d' ' -f1-4,6) $T/marks.pc | awk '$1 == "F" && $3 == $8 && $4 == $9 && $5 == $10 { n++ } END { print n + 0 }')
echo "$d of 100 pictures with the sprites' marks the same"; [ "$d" = 100 ] || bad=1
for k in 1 2 3; do tail -n 2 $T/j$k; grep -qa ", 0 wrong" $T/j$k || bad=1; done
exit $bad

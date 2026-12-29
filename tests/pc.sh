#!/bin/bash
# pc.sh [update]: builds the emulator for the PC and plays the test game, a picture and its sound at a time. Every one must
# be what it was before (tests/golden/genbench60.txt). A change that is meant to show or sound different makes the list again
# with "update", and says why.
cd "$(dirname "$0")/.." && T=$(mktemp -d) && trap 'rm -r "$T"' EXIT || exit 1
${CC:-gcc} -O2 -w tests/host.c src/{m68k,z80,vdp,md,wait,cart,sound,fmref,render_ref}.c -lm -o $T/host || exit 1
${CC:-gcc} -O2 -w tests/marks.c src/{m68k,z80,vdp,md,wait,cart,sound,fmref,render_ref}.c -lm -o $T/marks && $T/marks || exit 1
HASH=1 $T/host bench/bench.bin 5200 $T/x 100000 > $T/now & HASH=1 WAITS=1 $T/host bench/bench.bin 5200 $T/y 100000 > $T/waits; wait
if [ "$1" = update ]; then cp $T/now tests/golden/genbench60.txt; echo "list made again"; exit; fi
cmp -s $T/now $T/waits || { echo "not the same with waiting loops left out (src/wait.c)"; exit 1; }
cmp -s $T/now tests/golden/genbench60.txt && { echo "$(grep -c ^F $T/now) pictures and their sound are the same"; exit; }
paste -d' ' $T/now tests/golden/genbench60.txt | awk '/^F/ && ($3 != $7 || $4 != $8) { n++; if (n <= 10) print "picture " $2 ":" ($3 != $7 ? " looks" : "") ($4 != $8 ? " sounds" : "") " different" } END { print n + 0 " pictures differ" }'
exit 1

#!/bin/bash
# pc.sh [update]: builds the emulator for the PC and plays the test game, a picture and its sound at a time: the tour, then the
# tools behind START and the slowdown scenes. Every one must be what it was before (tests/golden/genbench60.txt, tools.txt and slowdowns.txt). A change that is meant
# to show or sound different makes the lists again with "update", and says why.
cd "$(dirname "$0")/.." && T=$(mktemp -d) && trap 'rm -r "$T"' EXIT || exit 1
${CC:-gcc} -O2 -w tests/host.c src/{m68k,z80,vdp,mid,md,wait,cart,copies,svp,sound,fmref,render_ref}.c -lm -o $T/host || exit 1
${CC:-gcc} -O2 -w tests/fm_limits.c src/fmref.c -lm -o $T/fm && $T/fm || exit 1
${CC:-gcc} -O2 -w tests/detune.c src/{sound,fmref}.c -lm -o $T/detune && $T/detune || exit 1
${CC:-gcc} -O2 -w tests/marks.c src/{m68k,z80,vdp,mid,md,wait,cart,copies,svp,sound,fmref,render_ref}.c -lm -o $T/marks && $T/marks || exit 1
play() { HASH=1 $T/host bench/bench.bin $2 $T/$1 100000 ${3:+"$3"} || echo "$1: stopped"; }        # play NAME PICTURES KEYS
# the tools: the self-check with all 17 tests; then sound and sync, the sliders, and some tests stopped and moved on by single pictures
CHECK=$(python3 tests/keys.py "w60 S w40 D S w300 S") || exit 1
ROUND=$(python3 tests/keys.py "w60 S w40 D4 S w70 R w70 R3 w70 R U4 w70 C w20 A w40 U S w40 R10 D R D hR40 D R9 D R12 D R4 U2 C w200 A w40 R D4 S w40 S w20 B3 hB40 w20 C w60 S A w30 D3 S w60 S B3 S w10 A w30 D S w60 S B3 A w30 D S w60 S B2 S w30 S A w30 U14 L S w60 hR80 C hR40 w20 S w60 D5 S w100 S w80 D S w60 A w30 D S w100 A w30 S w420 S w30 S w60 A w40") || exit 1
# all 12 slowdown scenes in a row, then the third one alone, stopped, moved on by single pictures and begun anew
SLOW=$(python3 tests/keys.py "w60 S w60 D6 w10 S w30 S w3300 D3 S w350 S B3 w10 S w20 C w30 A w30 A w30 U S w60") || exit 1
play tour 5200 > $T/now & WAITS=1 play waits 5200 > $T/waits & play check 5800 "$CHECK" > $T/check & play round 3700 "$ROUND" > $T/round; wait
play slow 4240 "$SLOW" > $T/slow & WAITS=1 play slow_waits 4240 "$SLOW" > $T/slow_waits; wait; cat $T/check $T/round > $T/tools
grep -h stopped $T/now $T/waits $T/tools $T/slow $T/slow_waits && exit 1
if [ "$1" = update ]; then cp $T/now tests/golden/genbench60.txt; cp $T/tools tests/golden/tools.txt; cp $T/slow tests/golden/slowdowns.txt; echo "lists made again"; exit; fi
cmp -s $T/now $T/waits && cmp -s $T/slow $T/slow_waits || { echo "not the same with waiting loops left out (src/wait.c)"; exit 1; }
bad=0
for l in "now genbench60" "tools tools" "slow slowdowns"; do set -- $l
    cmp -s $T/$1 tests/golden/$2.txt && { echo "$2: $(grep -c ^F $T/$1) pictures and their sound are the same"; continue; }; bad=1
    paste -d' ' $T/$1 tests/golden/$2.txt | awk '/^F/ && ($3 != $7 || $4 != $8) { n++; if (n <= 10) print "picture " $2 ":" ($3 != $7 ? " looks" : "") ($4 != $8 ? " sounds" : "") " different" } END { print "'$2': " n + 0 " pictures differ" }'
done
exit $bad

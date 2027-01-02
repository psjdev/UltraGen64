#!/bin/bash
# n64.sh: the N64 build plays the first 100 pictures of the test game in ares; they and their sound must be the same as the
# PC build's (tests/golden/genbench60.txt). So must those of marks.bin, waits.bin, polls.bin, empty.bin, zero.bin, split.bin and clear.bin in tests/sprites, and those of a cartridge of 5 MB (banks.py) and of one with much recompiled code (rounds.py) and of one that shuts line interrupts out and lets them in again at random places (masks.py). Then random 68000 programs,
# translated and interpreted (t_jit1 to 3; t_jit4: with the interpreter for new code, cold.S). Needs the RDK, Xvfb and ares (see tools/emu.sh).
cd "$(dirname "$0")/.." && T=$(mktemp -d) && trap 'rm -r "$T"' EXIT || exit 1; bad=0
tools/mk.sh t_md.z64 t_jit1.z64 t_jit2.z64 t_jit3.z64 t_jit4.z64 t_zwait.z64 || exit 1
${N64_INST:-/opt/rdk}/bin/mips64-elf-objdump -d build/t_md.elf | python3 tests/slots.py || bad=1
python3 tools/pack.py t_md.z64 bench/bench.bin $T/md.z64; mkdir $T/c; cp tests/sprites/*.bin $T/c; python3 tests/banks.py $T/c/banks.bin; python3 tests/rounds.py $T/c/rounds.bin; python3 tests/masks.py $T/c/masks.bin 4; for g in marks waits polls empty zero split clear banks rounds masks; do python3 tools/pack.py t_md.z64 $T/c/$g.bin $T/$g.z64; done
${CC:-gcc} -O2 -w tests/host.c src/{m68k,z80,vdp,mid,md,wait,cart,copies,svp,sound,fmref,render_ref}.c -lm -o $T/host || exit 1
for g in marks waits polls empty zero split clear banks rounds masks; do COLOURS=1 HASH=1 $T/host $T/c/$g.bin 100 $T/x 100000 > $T/$g.pc || exit 1; done
tools/emu.sh $T/md.z64 150 51 > $T/md & for k in 1 2 3 4; do tools/emu.sh t_jit$k.z64 150 5$((k + 1)) > $T/j$k & done; wait; tools/emu.sh t_zwait.z64 150 51 > $T/zw; for g in marks waits polls empty zero split clear banks rounds masks; do tools/emu.sh $T/$g.z64 60 51 > $T/$g; done
d=$(paste -d' ' <(grep -a '^F ' $T/md | cut -d' ' -f1-4) <(head -100 tests/golden/genbench60.txt) | awk '$1 == "F" && $3 == $7 && $4 == $8 { n++ } END { print n + 0 }')
echo "$d of 100 pictures the same"; [ "$d" = 100 ] || bad=1
for l in "marks with the sprites' marks" "waits with the ways to wait for the video chip" "polls with loops that ask for room in the queue" "empty with line interrupts that do nothing" "zero with calls of address 0" "split with an interrupt at every place of a waiting loop" "clear with line interrupts shut out" "banks with a cartridge of 5 MB" "rounds with recompiled code that is moved and cleared all the time" "masks with line interrupts shut out and let in"; do g=${l%% *}
    d=$(paste -d' ' <(grep -a '^F ' $T/$g | tr -d '\r' | cut -d' ' -f1-4,6) $T/$g.pc | awk '$1 == "F" && $3 == $8 && $4 == $9 && $5 == $10 { n++ } END { print n + 0 }')
    echo "$d of 100 pictures ${l#* } the same"; [ "$d" = 100 ] || bad=1
done
for k in 1 2 3 4; do tail -n 2 $T/j$k; grep -qa ", 0 wrong" $T/j$k || bad=1; done
tail -n 2 $T/zw; grep -qa ", 0 wrong" $T/zw || bad=1      # loops of the Z80 that wait
exit $bad

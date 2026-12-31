#!/bin/bash
# replay.sh GAME.bin RECORDING [SECONDS]: plays a recording (src/replay.h) in the PC build and in the N64 build in ares, and says whether both
# end as it was recorded. EMU=file.z64: that emulator, a released one for example, instead of the one built here. ares needs about as long
# as the play is. Games that keep measured times in their memory, as the test game does, come out different.
cd "$(dirname "$0")/.." && T=$(mktemp -d) && trap 'rm -r "$T"' EXIT || exit 1; [ -f "$2" ] || { echo "usage: replay.sh GAME.bin RECORDING [SECONDS]"; exit 1; }
${CC:-gcc} -O2 -w tests/host.c src/{m68k,z80,vdp,mid,md,wait,cart,copies,sound,fmref,render_ref}.c -lm -o $T/host || exit 1
[ "$EMU" ] || tools/mk.sh ultragen64.z64 || exit 1; python3 tools/pack.py "${EMU:-ultragen64.z64}" "$1" $T/g.z64 "$2" || exit 1
REPLAY=$2 $T/host "$1" 0 $T/p 100000000 > $T/pc & tools/emu.sh $T/g.z64 ${3:-7200} 58 | tr -d '\r\003' | grep -a "^replay" > $T/n64; wait; bad=0
grep "^replay" $T/pc | cmp -s - <(grep "^replay: [0-9]" $T/n64) && echo "The two builds had the same memory all the way" || { bad=1; echo "WRONG: not the same play, first here:"; diff <(grep "^replay" $T/pc) <(grep "^replay: [0-9]" $T/n64) | head -4; }
grep "^replay: end" $T/n64 || echo "WRONG: ares didn't come to the end"; grep -q "end.*Same as recorded" $T/n64 || bad=1; exit $bad

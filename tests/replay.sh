#!/bin/bash
# replay.sh GAME.bin RECORDING [SECONDS]: plays a recording (src/replay.h) in the PC build and in the N64 build in ares, and says whether both
# go as it was recorded. EMU=file.z64: that emulator, a released one for example, instead of the one built here. ares needs about as long
# as the play is. Games that keep measured times in their memory, as the test game does, come out different.
cd "$(dirname "$0")/.." && T=$(mktemp -d) && trap 'rm -r "$T"' EXIT || exit 1; [ -f "$2" ] || { echo "usage: replay.sh GAME.bin RECORDING [SECONDS]"; exit 1; }
${CC:-gcc} -O2 -w tests/host.c $(ls src/{m68k,z80,vdp,mid,md,wait,cart,copies,sound,fmref,render_ref}.c) -lm -o $T/host || exit 1
[ "$EMU" ] || tools/mk.sh ultragen64.z64 || exit 1; python3 tools/pack.py "${EMU:-ultragen64.z64}" "$1" $T/g.z64 "$2" || exit 1
REPLAY=$2 $T/host "$1" 0 $T/p 100000000 > $T/pc & tools/emu.sh $T/g.z64 ${3:-7200} 58 | tr -d '\r\003' | grep -a "^replay" > $T/n64; wait
grep "^replay: end" $T/pc | sed 's/replay: end/PC build/'; grep "^replay: end" $T/n64 | sed 's/replay: end/N64 build/' | grep . || echo "WRONG: ares didn't come to the end"
grep -q "end.* same as" $T/pc && grep -q "end.* Same as" $T/n64

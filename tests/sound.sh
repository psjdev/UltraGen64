#!/bin/bash
# sound.sh GAME.bin [PICTURES [PICTURE.png]]: does it sound like a Genesis? Plays a game (3,600 pictures) with the same buttons in Genesis Plus GX
# and here, and compares what comes out as an ear would, by loudness and frequencies (tests/sound/compare.py):
#   chips      the sound commands of Genesis Plus GX, given to Nuked-OPN2 and Nuked-PSG, which follow the chips clock by clock, and to
#              our synthesis. Nothing else differs, so what is left here is ours.
#   PC build   our whole emulator with its interpreters against those chips: the timing of the music program too
#   N64        the same of a recording made in ares, with the RSP, the lengths of the pictures and gaps. Needs genprof.z64 and ares
#              with tools/ares.patch (see tools/emu.sh), and is left out without them.
# The emulators are fetched into $SOUND_EXT (~/.cache/ultragen64-sound) and built there; nothing of them is in this repository.
cd "$(dirname "$0")/.." || exit 1; [ -f "$1" ] || { sed -n 's/^# //p' "$0" | head -3; exit 1; }
G=$(realpath "$1"); N=$((${2:-3600} / 60 * 60)); P=$3; X=${SOUND_EXT:-$HOME/.cache/ultragen64-sound}; T=$(mktemp -d); trap 'rm -r "$T"' EXIT; mkdir -p "$X"; X=$(realpath "$X")
get() { [ -f "$X/$2.done" ] || { rm -rf "${X:?}/$2"; git init -q "$X/$2" && git -C "$X/$2" fetch -q --depth 1 "https://github.com/$1/$2" $3 && git -C "$X/$2" checkout -q FETCH_HEAD && touch "$X/$2.done"; } || { echo "can't fetch $1/$2"; exit 1; }; }
get nukeykt Nuked-OPN2 335747d78cb0abbc3b55b004e62dad9763140115; get nukeykt Nuked-PSG d15a168c676f4669e23660be9225b34ad7c1764e; get ekeeke Genesis-Plus-GX 6f6d34f43e4bb691588361f99f0733b78424c698
C=$X/Genesis-Plus-GX; export CORE=$C/genesis_plus_gx_libretro.so
if [ ! -f "$CORE" ]; then       # a line at the head of four functions notes each sound write, as tests/sound/log.c does here
    S=$C/core/sound; sed -i 's/\r$//' $S/sound.c $S/psg.c; cp tests/sound/note.h $S/
    sed -i -e '/^static void YM\(2612\|3438\)_Reset(/{n;s/{/{ note(cycles, 7, 0);/}' -e '/^static void YM\(2612\|3438\)_Write(/{n;s/{/{ note(cycles, a, v);/}' -e '/^int sound_update(/{n;s/{/{ note(0, -1, 0);/}' \
        -e 's/^#include "shared.h"/&\n#define NOTE_HERE\n#include "note.h"/' $S/sound.c
    sed -i -e 's/^#include "shared.h"/&\n#include "note.h"/' -e '/^void psg_write(/{n;s/{/{ note(clocks, 4, data);/}' $S/psg.c
    make -C $C -f Makefile.libretro -j4 > $X/build.log 2>&1 || { tail $X/build.log; rm -f "$CORE"; exit 1; }
fi
M=$(echo src/{m68k,z80,vdp,mid,md,wait,cart,copies,svp,sound,fmref,render_ref}.c); CC=${CC:-gcc}
$CC -O2 -w tests/host.c tests/sound/log.c $M -lm -Wl,--wrap=fm_write,--wrap=fm_reset,--wrap=psg_write,--wrap=snd_frame_next -o $T/host & A=$!
$CC -O2 -w -I$X/Nuked-OPN2 -I$X/Nuked-PSG tests/sound/replay.c src/sound.c src/fmref.c $X/Nuked-OPN2/ym3438.c $X/Nuked-PSG/ympsg.c -lm -o $T/replay & B=$!
$CC -O2 -w -I$C/libretro/libretro-common/include tests/gpgx_run.c -ldl -o $T/gx & wait $A && wait $B && wait $! || exit 1
export ROBOT=1; SNDLOG=$T/gx.log $T/gx "$G" $N $T/gx 1000000 > /dev/null & SNDLINES=$T/lines SNDLOG=$T/pc.log $T/host "$G" $N $T/pc 1000000 > /dev/null &
[ -f ~/.ultragen64 ] && . ~/.ultragen64
if [ -f genprof.z64 ] && command -v ${ARES:-ares} > /dev/null; then
    python3 tools/pack.py genprof.z64 "$G" $T/g.z64
    ( N64_WAV=$T/n64.f32 N64_SLEEP=1 LIBGL_ALWAYS_SOFTWARE=1 tools/emu.sh $T/g.z64 $((N / 40 + 60)) ${DISP:-61} $N > $T/n64.log ) &
else echo "no genprof.z64 or no ares: without the N64 build"; fi
wait; L=$(cat $T/lines) || exit 1
$T/replay $T/gx.log $L $T/gx.chips & $T/replay $T/pc.log $L $T/pc.chips & wait
tr -d '\r\003' < $T/n64.log 2> /dev/null | awk '/^frame/ { for (i = 1; i < NF; i++) { if ($i == "repeated") r += $(i + 1); if ($i == "gaps") g += $(i + 1) } n = $2 } END { if (n) print "N64 build in ares: " n + 0 " pictures, " r + 0 " lost, " g + 0 " gaps in the sound" }'
[ -n "$KEEP" ] && mkdir -p "$KEEP" && cp $T/*.f32 $T/*.raw $T/*.chips $T/*.log "$KEEP" 2> /dev/null
python3 tests/sound/report.py $T $L $P

#!/bin/bash
# meter.sh GAME.bin|ROM.z64 [-f FROM] [-n PICTURES] [-s SCRIPT] [-w OUT] [-1]
# Plays a ROM in the emulator that knows the RDP's and the memory's time (build.sh), up to FROM as on a console, and from there
# twice: once as on a console and once with a memory of its own for each chip. Prints how busy the chips are and what sharing
# the memory costs.
#   -f, -n   from this picture of the TV on (1500), so many (300)
#   -s       buttons, a script for n64-run; without one a GAME.bin plays by itself, as in tools/prof.sh
#   -w       keep the measurements, OUT.on.tsv and OUT.off.tsv, and measure by function: OUT.prof, .prof.m, .prof.lost.
#            Their pictures count from 60 before FROM on.
#            OUT.ppm is the last picture: did the game play, or did it show a menu or wait in a pause?
#   -1       only as on a console
[ -f ~/.ultragen64 ] && . ~/.ultragen64
M=$(cd "$(dirname "$0")" && pwd); H=$(cd "$M/../.." && pwd); R=$1; N=300; F=1500; O=; S=; ONE=; nm=
case $R in ''|-*) sed -n '2,/^\[/s/^# \?//p' "$0"; exit 1;; esac; shift
while getopts n:f:s:w:1 o; do case $o in n) N=$OPTARG;; f) F=$OPTARG;; s) S=$OPTARG;; w) O=$OPTARG;; 1) ONE=1;; *) exit 1;; esac; done
[ -f "$R" ] || { echo "no ROM $R"; exit 1; }; [ -z "$S" ] || [ -f "$S" ] || { echo "no script $S"; exit 1; }
[ -x "$N64_RUN" ] || { echo "no emulator; run tools/meter/build.sh"; exit 1; }
T=$(mktemp -d /tmp/meter.XXXXXX); trap 'rm -rf "$T"' EXIT; B=genprof; [ "$S" ] && B=ultragen64
case $R in
    *.z64) cp "$R" "$T/r.z64";;
    *) [ "$NOBUILD" ] || "$H/tools/mk.sh" $B.z64 || exit 1; python3 "$H/tools/pack.py" "$H/$B.z64" "$R" "$T/r.z64" > /dev/null || exit 1;;
esac
# The time in which our own ROMs wait for the next picture is not work; with +, neither is what the function calls.
for b in ultragen64 genprof; do
    [ -f "$H/$b.z64" ] && [ -f "$H/build/$b.elf" ] && cmp -sn $(stat -c %s "$H/$b.z64") "$H/$b.z64" "$T/r.z64" || continue
    nm=$T/nm; "${N64_INST:-/opt/libdragon}/bin/mips64-elf-nm" -nS "$H/build/$b.elf" > "$nm"
    export N64_IDLE=$(while read -r a n _ s; do
        case $s in jit_ahead) p=+;; wait_ticks|rcp_wait_draw|md_vblank|rcp_running|enable_interrupts|disable_interrupts) p=;; *) continue;; esac
        printf '%x-%x%s,' $((0x${a: -8})) $((0x${a: -8} + 0x$n)) $p; done < "$nm"
        "${N64_INST:-/opt/libdragon}/bin/mips64-elf-objdump" -d --disassemble=main "$H/build/$b.elf" | python3 "$M/meter.py" loop)
done
[ "$nm" ] || echo "Not the ultragen64.z64 or genprof.z64 that lies here: its waiting loops count as work, and there is no table by function."
if [ "$S" ]; then "$N64_RUN" "$T/r.z64" --script "$S" --frames 1 > "$T/a.out" 2> "$T/a.err"; grep "script" "$T/a.err" && exit 1; fi
# Both start from the same state: a game that starts twice takes other turns. (The script's clock starts with the second picture.)
L=$F; P=0; D=0; if [ $F -gt 60 ]; then
    python3 "$M/meter.py" halves "$S" $((F - 61)) "$T"; e=$?
    if [ $e = 0 ]; then
        L=60; P=$((F - 60)); D=1; cp "$T/r.z64" "$T/a.z64"; S=$T/b
        env -u N64_IDLE "$N64_RUN" "$T/a.z64" --script "$T/a" > "$T/a.out" 2> "$T/a.err"; [ -f "$T/st" ] || { tail -n 3 "$T/a.err"; exit 1; }
    elif [ $e = 2 ]; then echo "The script waits for something, stops or loads a state before picture $F, so both runs start from the beginning and may take other turns."
    else exit 1; fi
fi
run() {                                 # NAME [variables]
    local k=$1; shift; local a=(--frames $((L + N + 1))); [ "$S" ] && a+=(--script "$S"); [ "$O" ] && [ $k = on ] && a+=(--dump-frame $((L + N - 1 + D)) "$O.ppm")
    cp "$T/r.z64" "$T/$k.z64"; env N64_METER="$T/$k.tsv" "$@" "$N64_RUN" "$T/$k.z64" "${a[@]}" > "$T/$k.out" 2> "$T/$k.err" || tail -n 3 "$T/$k.err"
}
if [ "$O" ]; then run on N64_PROF="$O.prof" N64_PROF_FROM=$L N64_PROF_TO=$((L + N)); else run on; fi &
[ "$ONE" ] || run off N64_SHARING=off &
wait
[ -f "$T/on.tsv" ] || exit 1; t=("$T/on.tsv"); [ "$ONE" ] || t+=("$T/off.tsv")
if [ "$O" ]; then for k in "${t[@]}"; do cp "$k" "$O.${k##*/}"; done; fi
python3 "$M/meter.py" show -f $L -t $((L + N)) -b $P "${t[@]}" || exit 1
if [ "$O" ] && [ "$nm" ]; then echo; python3 "$M/meter.py" functions "$nm" "$O.prof"; fi

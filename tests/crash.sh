#!/bin/bash
# crash.sh [NUMBER...]: the emulator crashes in every way of src/crashtest.c (or those named) while the test game runs in ares; the
# screen after a crash (src/crash.c) must say in the log what and where. SHOTS=folder keeps the pictures. Needs what n64.sh needs.
cd "$(dirname "$0")/.." && T=$(mktemp -d) && trap 'rm -r "$T"' EXIT || exit 1; bad=0; export REST=4
says=("" "READ FROM NOWHERE: 30000010.* inner+.* main+" "FLOATING POINT WHILE IT IS OFF.* in_vblank+.* INTERRUPT OF: " "FAILED: crash test 3 of the screen after a crash.* crash_now+.* main+"
    "JUMP TO NOWHERE: 12345678.* CALLED BY .* 68000 CODE AT 0" "BREAKPOINT.* 68000 CODE AT 0.*, RECOMPILED" "BROKEN STACK POINTER: 12345670.* crash_now+" "BROKEN STACK POINTER: 12345670.* crash_now+"
    "WRITE THROUGH A NULL POINTER: 00000010.* inner_write+4" "JUMP TO NOWHERE: 000000.* CALLED BY .* main+" "READ FROM NOWHERE: 4000.* md_frame+.* main+" "BREAKPOINT.* Z80 CODE AT 00.*, RECOMPILED"
    "BREAKPOINT.* jit_c_.* LAST ACCESS BY 68000 CODE AT 0" "WRITE THROUGH A NULL POINTER: 00000010.* crash_early+"
    "BROKEN STACK POINTER: .* odd_stack+" "READ AT AN ODD ADDRESS: 80.* inner+.* main+" "BREAKPOINT.* jit_do_fault+0 .* LAST ACCESS BY 68000 CODE AT 0")
tools/mk.sh crashtest.z64 || exit 1; [ $# -gt 0 ] || set -- {1..16}
lane() {      # DISPLAY NUMBER...
    local d=$1 n; shift; for n in "$@"; do
        python3 tools/pack.py crashtest.z64 bench/bench.bin $T/$n.z64; printf "\\x$(printf %x $n)" | dd of=$T/$n.z64 bs=1 seek=2097151 conv=notrunc status=none      # (just in front of the game)
        SHOT=${SHOTS:+$SHOTS/crash-$n.png} tools/emu.sh $T/$n.z64 150 $d > $T/$n; rm $T/$n.z64
    done
}
odd=() even=(); for n in "$@"; do ((n & 1)) && odd+=($n) || even+=($n); done; lane 51 ${odd[@]} & lane 52 ${even[@]} & wait
for n in "$@"; do
    if ! grep -qa "^CRASH: and another one" $T/$n && grep -a "^CRASH" $T/$n | tr '\n' ' ' | grep -q "${says[n]}.*CRASH end"; then echo "$n as it should be: ${says[n]%%[.+]*}"; else echo "$n WRONG"; grep -a "^CRASH" $T/$n; bad=1; fi
done
exit $bad

#!/bin/bash
# emu.sh ROM SECONDS [DISPLAY [PICTURES]]: run a ROM in ares, print its debug log, stop at a line "DONE", after SECONDS, or when genprof has
# played so many PICTURES (a multiple of 60)
# ARES names the emulator; it can be set in ~/.ultragen64. Needs Xvfb.
[ -f ~/.ultragen64 ] && . ~/.ultragen64
D=${3:-31}; export DISPLAY=:$D HOME=/tmp/h$D LIBGL_ALWAYS_SOFTWARE=1 SDL_AUDIO_DRIVER=dummy N64_PAD=/tmp/pad$D N64_WAV=${N64_WAV:-/dev/null}
[ -f "$1" ] || { echo "no ROM $1"; exit 1; }
mkdir -p $HOME; [ -f $N64_PAD ] || echo 0 > $N64_PAD
pgrep -f "Xvfb :$D " >/dev/null || { rm -f /tmp/.X$D-lock /tmp/.X11-unix/X$D; setsid Xvfb :$D -screen 0 1280x1040x24 >/dev/null 2>&1 & sleep 1; }
L=/tmp/ares$D.log; : > $L
stdbuf -oL ${ARES:-ares} --setting Audio/Blocking=${BLOCK:-false} --system "Nintendo 64" "$1" > $L 2>&1 & P=$!
for ((i=0;i<$2*5;i++)); do sleep .2; grep -qa "^DONE\|^CRASH end\|ASSERT\|Exception" $L && { sleep ${REST:-.3}; break; }; [ -n "$4" ] && grep -qa "^frame $4:" $L && break; kill -0 $P 2>/dev/null || break; done
[ -n "$SHOT" ] && import -silent -window root "$SHOT"
kill $P 2>/dev/null; wait $P 2>/dev/null; cat $L

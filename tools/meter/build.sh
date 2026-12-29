#!/bin/bash
# build.sh [WORKDIR]: fetches the emulator with a timing model for the RDP and RDRAM, adds the meter and builds it.
# Takes about two minutes and needs the packages
#   git python3 clang cmake ninja-build libgl-dev libx11-dev libxext-dev libxrandr-dev libasound2-dev libpulse-dev libudev-dev libgtk-3-dev
set -e; H=$(cd "$(dirname "$0")" && pwd); W=${1:-~/n64-meter}; mkdir -p "$W"; cd "$W"; W=$(pwd)
C=be631f68f16b3e0129c91077012201362f4a1c0b
[ -d src/.git ] || git init -q src
cd src; git fetch -q --depth 1 https://github.com/wScottSh/ares $C; git checkout -qf $C; git clean -qf ares/n64/timing; git apply "$H/meter.patch"
python3 tools/n64-timing/behaviors.py > /dev/null       # one generated page names the git history, which isn't here
N64_BUILD_DIR=$W/build bash tools/n64-timing/build.sh > "$W/log" 2>&1 || { grep -A5 "rror\|missing" "$W/log" | head -40; exit 1; }
grep -qs "^export N64_RUN=" ~/.ultragen64 || printf 'export N64_RUN=%q\n' "$W/build/rundir/bin/n64-run" >> ~/.ultragen64
echo "$W/build/rundir/bin/n64-run"

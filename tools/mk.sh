#!/bin/bash
# mk.sh ROM.z64...: build, and leave no old ROM behind if that fails
cd "$(dirname "$0")/.."; L=$(mktemp)
make -j4 "$@" > $L 2>&1 || { grep -A4 "rror\|undefined" $L | head -30; for r in "$@"; do make -q "$r" 2>/dev/null || rm -f "$r"; done; exit 1; }
rm $L

#!/bin/sh
# mk.sh OUT.bin [TALL]: a picture whose display goes off and on and whose sprite list changes on the way down, also in
# double height (TALL). Every line of a pattern has its own colour, to compare with other emulators line by line.
cd "$(dirname "$0")" && t=$(mktemp -d) && m68k-linux-gnu-as -m68000 ${2:+--defsym TALL=1} lines.s -o $t/a.o && m68k-linux-gnu-ld -Ttext 0 -e 0 $t/a.o -o $t/a.elf 2>/dev/null; m68k-linux-gnu-objcopy -O binary -j .text $t/a.elf "$1" && truncate -s 131072 "$1"; rm -r "$t"

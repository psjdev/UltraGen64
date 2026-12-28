#!/bin/sh
# mk.sh OUT.bin
cd "$(dirname "$0")" && t=$(mktemp -d) && python3 gen.py $t/a.s && m68k-linux-gnu-as -m68000 $t/a.s -o $t/a.o && m68k-linux-gnu-ld -Ttext 0 -e 0 $t/a.o -o $t/a.elf 2>/dev/null; m68k-linux-gnu-objcopy -O binary -j .text $t/a.elf $1 && truncate -s 131072 $1

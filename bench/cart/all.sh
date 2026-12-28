#!/bin/bash
# all.sh DIR: builds every cartridge test into DIR
B=$(dirname "$(readlink -f "$0")")/build.py; mkdir -p "$1"; cd "$1"; L=$(mktemp)
b() { python3 $B "$@" 2>>$L; }
b 1 ea.bin T-50396 U 512 -DBITS=7 -DSIZE=128; b 2 sega.bin MK-1215 U 512 -DBITS=7 -DSIZE=128; b 3 acc16.bin T-081326 U 2048 -DBITS=8 -DSIZE=256
b 4 acc02.bin T-081276 U 2048 -DBITS=8 -DSIZE=256; b 4 acc04.bin T-81406 U 3072 -DBITS=8 -DSIZE=512; b 4 acc65.bin T-81476 U 3072 -DBITS=16 -DSIZE=8192
b 5 code08.bin T-120106 U 1024 -DBITS=8 -DSIZE=1024; b 5 code16.bin T-120096 U 1024 -DBITS=8 -DSIZE=2048; b 5 code65.bin T-120146 U 1024 -DBITS=16 -DSIZE=8192
b 6 bank5.bin T-12056 U 5120 -DPAGES=10; b 6 bank8.bin T-12056 U 8192 -DPAGES=16; b 7 ram1.bin 00000001 U 1024 -Dsram; b 7 ram4.bin 00000001 U 4096 -Dsram
b 8 pad.bin 00000001 U 512; b 8 pads.bin 00000001 U 512 -Dpads; b 8 padea.bin T-50999 J 512; b 8 jcart.bin T-120066 E 1024 -DCODEM
grep -m5 -i "error" $L; rm $L

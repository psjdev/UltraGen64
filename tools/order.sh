#!/bin/bash
# order.sh OUT IN [OFFSET]: libdragon's linker script with the functions of src/hot.txt first, and the small variables
# that every line needs side by side, at a place in the data cache (8 KB) that games' variables and stack use least:
# those are at the start and end of the Genesis' 64 KB, which are aligned here. The initialised small ones come just
# before them: left to chance they pushed the 68000's registers out of the cache, for a quarter of Thunder Force IV's time.
mkdir -p "$(dirname "$1")"
awk -v off="${3:-${HOT_AT:-0x1400}}" '
/\*\(\.text\)/ { while ((getline l < "src/hot.txt") > 0) { n = split(l, a, " "); for (i = 1; i <= n; i++) print "        *(.text." a[i] " .text." a[i] ".*)" } }
/\.sdata : \{/ { print "    . = ALIGN(0x2000) + " off " - 0x200;" }
/\.sbss : \{/ { print "    . = ALIGN(0x2000) + " off ";" }
/\*\(\.sbss\)/ { print "        *(.bss.jitframe) *(.bss.md .bss.vdp .bss.queue) *src/*.o(.sbss .sbss.*)" }
# lists that are written and read side by side (PLACE in md.h) get the two halves that are left between those
function at(p) { print "        . = ALIGN(. - " p ", 0x2000) + " p ";" }     # counted from the start of .bss, which is at 0x1900
/^    \.bss : \{/ { print "    . = ALIGN(. - 0x1900, 0x2000) + 0x1900;" }
/\*\(\.bss\)/ { print "        *(.bss.place.first)"; at("0xe00"); print "        *(.bss.place.second.a)"; at("0xe00"); print "        *(.bss.place.second.b)"; at("0xe00"); print "        *(.bss.place.second.c)"; at("0"); print "        *(.bss.place.psg)" }
{ print }' "$2" > "$1.new"
cmp -s "$1.new" "$1" && rm "$1.new" || { mv "$1.new" "$1"; rm -f "$(dirname "$1")"/*.elf; }

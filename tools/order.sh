#!/bin/bash
# order.sh OUT IN [OFFSET]: the RDK's linker script with the functions of src/hot.txt first (its order comes from tools/places), and the small variables
# (@N there: on to place N of the 16 KB instruction cache, or just on if that is less than 1 KB back, but not with @N!; .text begins at 0x400)
# that every line needs side by side, at a place in the data cache (8 KB) that games' variables and stack use least:
# those are at the start and end of the Genesis' 64 KB, which are aligned here. The initialised small ones come just
# before them: left to chance they pushed the 68000's registers out of the cache, for a quarter of Thunder Force IV's time.
# The screen after a crash (src/crash.c) goes into the gap between those and the small variables, all of it, so that nothing else
# has another place because of it. (0x2400: what it may grow to.)
mkdir -p "$(dirname "$1")"
awk -v off="${3:-${HOT_AT:-0x1400}}" '
/\*\(\.text\)/ { while ((getline l < "src/hot.txt") > 0) { n = split(l, a, " "); for (i = 1; i <= n; i++) if (a[i] ~ /^@/) { p = (substr(a[i], 2) + 15360) % 16384; if (a[i] ~ /!$/) printf "        . = ALIGN(. - %d, 0x4000) + %d;\n", p, p; else printf "        . = (. + 0x4000 - %d) %% 0x4000 < 0x400 ? . : ALIGN(. - %d, 0x4000) + %d;\n", p, p, p } else print "        *(.text." a[i] " .text." a[i] ".*)" } }
/^ *\.rodata : \{/ { print "    . = ALIGN(. - 0xa98, 0x2000) + 0xa98;" }     # the tables of the Z80, away from its registers and memory
/\.sdata : \{/ { print "    . = ALIGN(. - 0x800, 0x2000) + 0x800;" }
/\.sbss : \{/ { print "    . = MAX(., __small);" }
/\*\(\.sbss\)/ { print "        *(.bss.jitframe) *(.bss.md .bss.vdp .bss.queue) *(.bss.z80) *(.bss.psg .bss.psg_amp .bss.psg_over .bss.line_of .bss.bank_now .bss.ee) *(.bss.jit_quiet .bss.streak .bss.short_ones .bss.jit_win) *src/*.o(EXCLUDE_FILE(*src/crash.o) .sbss EXCLUDE_FILE(*src/crash.o) .sbss.*)" }
# lists that are written and read side by side (PLACE in md.h) get the two halves that are left between those
function at(p) { print "        . = ALIGN(. - " p ", 0x2000) + " p ";" }     # counted from the start of .bss, which is at 0x1900
/^    \.bss : \{/ { print "    . = ALIGN(. - 0x1900, 0x2000) + 0x1900;" }
/\*\(\.bss\)/ { print "        *(.bss.place.first) *(.bss.place.first.sound) *(.bss.place.first.pads)"; at("0xe00"); print "        *(.bss.place.second.a)"; at("0xe00"); print "        *(.bss.place.second.b)"; at("0xe00"); print "        *(.bss.place.second.c)"; at("0"); print "        *(.bss.place.psg)"; at("0x10b0"); print "        *(.bss.place.z)"; at("0x300"); print "        *(.bss.place.table)"; at("0xcb0"); print "        *(.bss.place.jit.b)"; at("0xd40"); print "        *(.bss.place.jit.a)"; at("0xba0"); print "        *(.bss.place.jit.c)"; at("0x1f00"); print "        *(.bss.place.turn)" }
/^ *__data_end = / { print "    __small = ALIGN(. + 0x2400 - " off ", 0x2000) + " off ";\n    .crash : { *(.crash.*) *src/crash.o(.text .text.* .rodata .rodata.* .data .data.* .sdata .sdata.* .sbss .sbss.* .bss .bss.*) }\n    . = ALIGN(8);" }
/^ *\*\(\.(text|rodata|data|sdata|sbss|bss)(\.?\*)?\)$/ { sub(/\(/, "(EXCLUDE_FILE(*src/crash.o) ") }
{ print }
END { print "ASSERT(ADDR(.sbss) == __small, \"src/crash.c is too big for the gap that it goes into (tools/order.sh)\")" }' "$2" > "$1.new"
cmp -s "$1.new" "$1" && rm "$1.new" || { mv "$1.new" "$1"; rm -f "$(dirname "$1")"/*.elf; }

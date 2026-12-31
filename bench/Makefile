# The test game: make -> bench.bin. Needs python3 with numpy and Pillow, gcc-m68k-linux-gnu, binutils-z80.
ART=art.py model.py paint.py hero.py cast.py far.py places.py portrait.py
P=m68k-linux-gnu-
CFLAGS=-Ibuild -m68000 -O2 -fomit-frame-pointer -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -fno-pic $(X) -Wall -Wa,--noexecstack -Wno-misleading-indentation -Wno-parentheses
# UltraGen64 translates a game before it starts. What nothing jumps to it finds if it stands behind the end of something and has its
# address somewhere. The tools have a nop before each function, so that they are translated only when they are opened: together with
# them, half of the tour didn't fit any more, and its tests stuttered on the N64. hidden.py looks whether it worked; a number
# in the game may look like an address of theirs, and then they go to another place
HIDDEN=-fpatchable-function-entry=1,1
# the tour; the same tests once more for the menu; the tools themselves. Of the last two only what they need of each other is seen from outside
bench.bin: boot.s main.c slow.c slow.s tools.c check.c wanted.h refs.h slowrefs.h tools.s link.ld hidden.py build/drv.bin build/tone.bin build/mix.bin build/slowcode.s build/rom.bin build/song.bin build/art
	$(P)gcc $(CFLAGS) -c boot.s -o build/boot.o
	$(P)gcc $(CFLAGS) -c main.c -o build/main.o
	$(P)gcc $(CFLAGS) $(HIDDEN) -DTOOLS -Wno-maybe-uninitialized -c main.c -o build/tests_all.o
	$(P)objcopy $(foreach v,rast pad padold tick_ clist wide hs vs buf,--redefine-sym $(v)=t_$(v) --globalize-symbol=t_$(v)) build/tests_all.o build/tests_all.o
	$(P)objcopy $(foreach v,tests t_rast t_pad t_padold t_tick_ t_clist t_wide t_hs t_vs t_buf,-G $(v)) build/tests_all.o build/tests.o
	$(P)gcc $(CFLAGS) $(HIDDEN) -Wno-unused -Wno-array-bounds -c tools.c -o build/tools_all.o
	$(P)objcopy $(foreach v,tools_main crashed hud control trap_to trap_sp trap_got crash_regs hits left maxat pick shows rows mail slow_res,-G $(v)) build/tools_all.o build/tools_c.o
	$(P)gcc $(CFLAGS) -c tools.s -o build/tools_s.o
	$(P)gcc $(CFLAGS) -c slow.s -o build/tools_slow.o
	$(P)gcc $(CFLAGS) -c build/slowcode.s -o build/tools_code.o
	for at in $$(seq 589824 320 640000); do $(P)gcc -nostdlib -Wl,-z,noexecstack -Wl,--no-check-sections -Wl,--no-warn-rwx-segments -Wl,--defsym=TOOLS_AT=$$at -T link.ld -Wl,--build-id=none -Wl,-Map=build/map build/boot.o build/main.o build/tests.o build/tools_c.o build/tools_s.o build/tools_slow.o build/tools_code.o -o build/bench.elf || exit 1; \
	$(P)objcopy --gap-fill 0xff -O binary build/bench.elf build/raw.bin || exit 1; \
	python3 -c "b=open('build/raw.bin','rb').read(); n=1<<max(17,(len(b)-1).bit_length()); b=bytearray(b.ljust(n,b'\xff')); b[0x1a4:0x1a8]=(n-1).to_bytes(4,'big'); s=sum(b[i]<<8|b[i+1] for i in range(512,n,2))&65535; b[0x18e:0x190]=s.to_bytes(2,'big'); open('$@','wb').write(b)" || exit 1; \
	python3 hidden.py $@ build/map && exit 0; done; exit 1
build/%.bin: %.s80 ; mkdir -p build; z80-unknown-coff-as $< -o build/$*.o; z80-unknown-coff-objcopy -O binary build/$*.o $@
.DELETE_ON_ERROR:
build/slowcode.s: slowcode.py ; mkdir -p build; python3 $<
build/song.bin: song.py ; mkdir -p build; python3 $<
build/art: $(ART) ; mkdir -p build; python3 $< && touch $@
clean: ; rm -rf build bench.bin

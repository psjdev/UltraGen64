# The test game: make -> bench.bin. Needs python3 with numpy and Pillow, gcc-m68k-linux-gnu, binutils-z80.
ART=art.py model.py paint.py hero.py cast.py far.py places.py portrait.py
P=m68k-linux-gnu-
bench.bin: boot.s main.c link.ld build/drv.bin build/song.bin build/art
	$(P)gcc -Ibuild -m68000 -O2 -fomit-frame-pointer -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -fno-pic -nostdlib $(X) -Wall -Wa,--noexecstack -Wl,-z,noexecstack -Wno-misleading-indentation -Wno-parentheses -T link.ld -Wl,--build-id=none -Wl,-Map=build/map boot.s main.c -o build/bench.elf
	$(P)objcopy -O binary build/bench.elf build/raw.bin
	python3 -c "b=open('build/raw.bin','rb').read(); n=1<<max(17,(len(b)-1).bit_length()); b=bytearray(b.ljust(n,b'\xff')); b[0x1a4:0x1a8]=(n-1).to_bytes(4,'big'); s=sum(b[i]<<8|b[i+1] for i in range(512,n,2))&65535; b[0x18e:0x190]=s.to_bytes(2,'big'); open('$@','wb').write(b)"
build/drv.bin: drv.s80 ; mkdir -p build; z80-unknown-coff-as $< -o build/drv.o; z80-unknown-coff-objcopy -O binary build/drv.o $@
build/song.bin: song.py ; mkdir -p build; python3 $<
build/art: $(ART) ; mkdir -p build; python3 $< && touch $@
clean: ; rm -rf build bench.bin

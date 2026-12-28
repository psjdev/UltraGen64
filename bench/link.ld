OUTPUT_FORMAT("elf32-m68k") OUTPUT_ARCH(m68k) ENTRY(start)
SECTIONS {
  .text 0 : { *(.boot) *(.text*) *(.rodata*) . = ALIGN(32768); *(.song) . = ALIGN(4); }
  _data_rom = .;
  .data 0xff0000 : AT(_data_rom) { _data = .; *(.data*) . = ALIGN(2); }
  _data_len = SIZEOF(.data);
  .bss : { *(.bss*) *(COMMON) }
  _rom_end = LOADADDR(.data) + SIZEOF(.data);
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}

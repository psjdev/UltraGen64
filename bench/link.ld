OUTPUT_FORMAT("elf32-m68k") OUTPUT_ARCH(m68k) ENTRY(start)
SECTIONS {
  /* the tour, every function at the place that it always had, because the speed on the N64 depends on places: moved by 80 KB, tests
     10, 14 and 15 were 8% slower on average and lost pictures. The tools lie behind it, in the second half */
  .text 0 : { *(.boot) *boot.o(.text) *main.o(.text .text.*) *boot.o(.rodata) *main.o(.rodata .rodata.*) . = ALIGN(131072); *(.b) . = ALIGN(131072); *(.c) . = ALIGN(131072); *(.song) *(.d) . = ALIGN(4); }
  _data_rom = .;
  .data 0xff0000 : AT(_data_rom) { _data = .; *(.data*) . = ALIGN(2); }
  _data_len = SIZEOF(.data);
  .bss : { *main.o(.bss .bss.* COMMON) }
  /* from 0x90000 on, because 0008 is in many instructions, which then look like addresses of the tools; the Makefile looks for a place */
  .tools TOOLS_AT : AT(TOOLS_AT) { _tools_code = .; *tests.o(.text .text.*) *tools*.o(.text .text.*) _tools_code_end = .; *tests.o(.rodata .rodata.*) *tools*.o(.rodata .rodata.*) . = ALIGN(4); }
  /* they never run at the same time, so the tools' variables lie where the tour's own are: behind the few that both use come those
     of the tests, then what the tools keep; the rest of the tools' lies in the tests' largest table */
  .tools_bss vints + 2 (NOLOAD) : { _tools_bss = .; *tests.o(.bss COMMON) *tools_c.o(.bss.keep) . = ALIGN(2); _tools_end = .; }
  .tools_free 0xff0400 (NOLOAD) : { *tools_c.o(.bss COMMON) }
  _tools_words = SIZEOF(.tools_bss) / 2;
  _rom_end = 0x100000;
  ASSERT(_data_rom < 0x80000 - _data_len, "the tour is too large")
  ASSERT(vints > hlist && vints > hnext && vints > hintram && vints > hskip && vints < 0xff0100, "what both use has to come first in the RAM")
  ASSERT(t_wide <= 0xff0400 && 0xff0400 + SIZEOF(.tools_free) <= t_wide + 32768 && _tools_end < 0xffee00, "no room for the tools' variables")
  ASSERT(_data_len == 216, "the tools can't have variables with a value from the start")
  /DISCARD/ : { *(__patchable_function_entries) *(.comment) *(.note*) *(.eh_frame*) }
}

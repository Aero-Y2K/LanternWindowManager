/* Two code segments of up to 64 KB (the desktop, and Nightjar), then one for data and stack. */
OUTPUT_FORMAT(elf32-i386)
ENTRY(_start)
SECTIONS {
  .text 0 : { KEEP(*(.start)) *lantern.o(.text*) . = ALIGN(16); _cend = .; }
  .night 0 : { *night.o(.text*) . = ALIGN(16); _nend = .; }
  _mainparas = _cend >> 4;
  _cparas = (_cend + _nend) >> 4;
  .data 16 : { *(.rodata*) *(.data*) . = ALIGN(16); _bss = .; }   /* nothing lives at address 0 */
  .bss _bss (NOLOAD) : { *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; }
  /DISCARD/ : { *(.eh_frame*) *(.note*) *(.comment*) }
  ASSERT(_cend < 0xFFF0, "too much code")
  ASSERT(_nend < 0xFFF0, "too much code in Nightjar")
  ASSERT(_ebss < 0xC000, "less than 4 KB left for the stack")
}

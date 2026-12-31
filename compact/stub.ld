SECTIONS
{
  .text 0x140001000 :
  {
    *(.text.start)
    *(.text)
    *(.text.*)
    *(.rdata)
    *(.rdata*)
    *(.data)
    *(.bss)
  }
  .idata : { *(.idata*) }
  .reloc : { *(.reloc) }
  /DISCARD/ :
  {
    *(.pdata*)
    *(.xdata*)
    *(.eh_frame*)
    *(.comment*)
    *(.note*)
    *(.debug*)
  }
}

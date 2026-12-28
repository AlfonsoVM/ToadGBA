/* Replacement GBA BIOS by DenSinH and fleroviux (MIT). See res/free_bios. */

  .section .rodata
  .align 4
  .global free_bios
free_bios:
  .incbin "res/free_bios/free_bios.bin"

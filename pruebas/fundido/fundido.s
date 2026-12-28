@ ROM de prueba de ToadGBA: fundido a negro en un modo bitmap (modo 3).
@ La pantalla es blanca y BLDY = línea / 8, así que debe verse un degradado de
@ blanco a negro en 16 bandas (0-127) y quedarse en negro desde la línea 128.
.syntax unified
.global _start
.arm
_start:
  b inicio
  .word 0x51AEFF24          @ ToadGBA solo exige los primeros bytes de la cabecera
  .space 0xC0 - 8
inicio:
  mov r0, #0x04000000
  ldr r1, =0x0403           @ modo 3, BG2
  strh r1, [r0]
  mov r1, #0xFF             @ oscurecer todas las capas
  strh r1, [r0, #0x50]
  mov r1, #0
  strh r1, [r0, #0x54]
  mov r2, #0x06000000
  ldr r1, =0x7FFF7FFF
  ldr r3, =240 * 160 * 2
1:
  str r1, [r2], #4
  subs r3, r3, #4
  bne 1b
2:
  ldrh r1, [r0, #6]         @ VCOUNT
  mov r1, r1, lsr #3
  strh r1, [r0, #0x54]
  b 2b
.ltorg

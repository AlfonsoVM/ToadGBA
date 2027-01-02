@ ROM de prueba de ToadGBA: más sprites en una línea de los que la GBA puede dibujar.
@ Arriba hay 40 sprites de 64x64 con dos prioridades; abajo, 20 con escalado y tamaño
@ doble. La GBA solo llega a dibujar los primeros de cada línea. Con LIBRE=1 el
@ programa pide usar OAM en H-Blank y quedan menos ciclos.
@ La referencia coincide con mGBA.
.syntax unified
.ifndef LIBRE
.set LIBRE, 0
.endif
.global _start
.arm
_start:
  b inicio
  .word 0x51AEFF24          @ ToadGBA solo exige los primeros bytes de la cabecera
  .space 0xC0 - 8
inicio:
  mov r0, #0x04000000
  mov r1, #0x80
  strh r1, [r0]

  ldr r2, =0x06010000       @ 64 tiles lisos
  ldr r1, =0x11111111
  mov r3, #0x800
1:
  str r1, [r2], #4
  subs r3, r3, #4
  bne 1b

  ldr r2, =0x05000200       @ un color para cada paleta
  ldr r1, =0x0C63
  mov r3, #16
2:
  strh r1, [r2, #2]
  add r2, r2, #32
  ldr r4, =0x1D4B
  add r1, r1, r4
  bic r1, r1, #0x8000
  subs r3, r3, #1
  bne 2b

  mov r2, #0x07000000       @ todos apagados
  mov r1, #0x200
  mov r3, #128
3:
  str r1, [r2], #8
  subs r3, r3, #1
  bne 3b

  mov r2, #0x07000000
  mov r3, #0
4:                          @ 40 de 64x64, cada uno 5 puntos a la derecha
  and r1, r3, #7            @ y de 0 a 7
  strh r1, [r2]
  add r1, r3, r3, lsl #2
  sub r1, r1, #20           @ los primeros empiezan fuera de la pantalla
  ldr r4, =0x1FF
  and r1, r1, r4
  orr r1, r1, #0xC000
  strh r1, [r2, #2]
  and r1, r3, #15
  mov r1, r1, lsl #12
  tst r3, #3                @ uno de cada cuatro con menos prioridad
  orreq r1, r1, #0x400
  strh r1, [r2, #4]
  add r2, r2, #8
  add r3, r3, #1
  cmp r3, #40
  blo 4b

  mov r3, #0
5:                          @ 20 de 32x32 con tamaño doble
  add r1, r3, #80
  orr r1, r1, #0x300
  strh r1, [r2]
  add r1, r3, r3, lsl #2
  add r1, r1, r1
  orr r1, r1, #0x8000
  strh r1, [r2, #2]
  and r1, r3, #15
  mov r1, r1, lsl #12
  strh r1, [r2, #4]
  add r2, r2, #8
  add r3, r3, #1
  cmp r3, #20
  blo 5b

  mov r2, #0x07000000       @ matriz 0: al doble
  mov r1, #0x80
  strh r1, [r2, #6]
  strh r1, [r2, #30]
  mov r1, #0
  strh r1, [r2, #14]
  strh r1, [r2, #22]

  ldr r1, =0x1040 + (LIBRE * 0x20)
  strh r1, [r0]
6:
  b 6b
.ltorg

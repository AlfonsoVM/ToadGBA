@ ROM de prueba de ToadGBA: cambios de gráficos a mitad de pantalla (modos 0, 1 y 4).
@ Cada 3 líneas escribe algo distinto en la memoria de vídeo, para comprobar que las
@ líneas anteriores se ven con lo que había antes y las siguientes con lo nuevo:
@ baldosas, mapa, paleta y sprites, con escrituras de 8, 16 y 32 bits, en bloque (STM)
@ y por DMA. Al final de la pantalla cambia el modo de vídeo.
.syntax unified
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

  mov r2, #0x05000000       @ paletas de fondos y sprites
  mov r3, #0
1:
  ldr r4, =0x2B4D
  mul r1, r3, r4
  add r1, r1, #0x0C00
  strh r1, [r2], #2
  add r3, r3, #1
  cmp r3, #512
  blo 1b

  mov r2, #0x06000000       @ baldosas de fondos y sprites
  mov r3, #0
2:
  ldr r4, =0x9E3779B1
  mul r1, r3, r4
  eor r1, r1, r1, lsr #13
  str r1, [r2], #4
  add r3, r3, #1
  cmp r3, #0x6000
  blo 2b

  ldr r2, =0x0600C000       @ mapa: las mismas 4 baldosas en toda la pantalla
  mov r3, #0
3:
  and r1, r3, #3
  strh r1, [r2], #2
  add r3, r3, #1
  cmp r3, #0x400
  blo 3b

  ldr r2, =0x07000000       @ todos los sprites ocultos
  mov r3, #0
4:
  mov r1, #0x200
  str r1, [r2], #4
  mov r1, #0
  str r1, [r2], #4
  add r3, r3, #1
  cmp r3, #128
  blo 4b

  ldr r1, =0x1800           @ BG0: 4bpp
  strh r1, [r0, #0x08]
  ldr r1, =0x9880           @ BG2: 8bpp (modos 1 y 4)
  strh r1, [r0, #0x0C]
  mov r1, #0x100
  strh r1, [r0, #0x20]
  strh r1, [r0, #0x26]

  mvn r10, #0
bucle:
  ldrh r3, [r0, #6]
  cmp r3, r10
  beq bucle
  mov r10, r3
  cmp r3, #160
  bhs bucle

  cmp r3, #0                @ arriba, modo 0; al final, modo 1 y modo 4
  ldreq r1, =0x1140
  strheq r1, [r0]
  cmp r3, #120
  ldreq r1, =0x1541
  strheq r1, [r0]
  cmp r3, #140
  ldreq r1, =0x1444
  strheq r1, [r0]

  mov r4, #0x56             @ r4 = línea / 3, solo cuando es exacta
  mul r5, r3, r4
  mov r4, r5, lsr #8
  add r5, r4, r4, lsl #1
  cmp r5, r3
  bne bucle

  ldr r1, =0x9E3779B1       @ valores que dependen solo de la línea
  mul r6, r1, r3
  eor r6, r6, r6, lsr #11
  mov r7, r6, ror #8
  mov r8, r6, ror #16
  mov r9, r6, ror #24
  ldr r2, =destino          @ el DMA copia estos valores
  ldr r2, [r2]
  stmia r2, {r6-r9}

  and r5, r4, #15
  ldr pc, [pc, r5, lsl #2]
  nop
  .word baldosa8, baldosa16, baldosa32, baldosas, mapa16, paleta16, sprite16, sprite32
  .word sprites, paletaDma, baldosaDma, spriteDma, paletas, paleta8, mapa32, baldosaDma16

baldosa8:
  ldr r2, =0x06000004
  strb r6, [r2]
  b bucle
baldosa16:
  ldr r2, =0x0600002A
  strh r6, [r2]
  b bucle
baldosa32:
  ldr r2, =0x0600004C
  str r6, [r2]
  b bucle
baldosas:
  ldr r2, =0x06000010
  stmia r2, {r6-r9}
  b bucle
mapa16:
  ldr r2, =0x0600C000
  mov r1, r3, lsr #3
  add r2, r2, r1, lsl #6
  and r1, r6, #3
  strh r1, [r2, #20]
  strh r1, [r2, #84]
  b bucle
mapa32:
  ldr r2, =0x0600C000
  mov r1, r3, lsr #3
  add r2, r2, r1, lsl #6
  ldr r1, =0x00050006
  str r1, [r2, #24]
  str r1, [r2, #88]
  b bucle
paleta8:
  ldr r2, =0x05000002
  strb r6, [r2]
  b bucle
paleta16:
  ldr r2, =0x05000006
  strh r6, [r2]
  b bucle
paletas:
  ldr r2, =0x05000010
  stmia r2, {r6-r9}
  b bucle
sprite16:                   @ mueve el sprite 0 a mitad de su dibujo
  ldr r2, =0x07000000
  mov r1, r3
  sub r1, r1, #20
  and r1, r1, #0xFF
  strh r1, [r2]
  and r1, r6, #0x7F
  orr r1, r1, #0xC000
  strh r1, [r2, #2]
  mov r1, #0x240
  strh r1, [r2, #4]
  b bucle
sprite32:
  ldr r2, =0x07000008
  mov r1, r3
  sub r1, r1, #10
  and r1, r1, #0xFF
  orr r1, r1, #0xC0000000
  orr r1, r1, #0x00900000
  str r1, [r2]
  mov r1, #0x280
  str r1, [r2, #4]
  b bucle
sprites:
  ldr r2, =0x07000010
  mov r1, r3
  and r1, r1, #0xFF
  orr r1, r1, #0x80000000
  orr r1, r1, #0x00700000
  mov r5, #0x2C0
  stmia r2, {r1, r5}
  b bucle
paletaDma:                  @ DMA 3 inmediato: 4 palabras
  ldr r2, =0x05000020
  b dma32
baldosaDma:
  ldr r2, =0x06000030
  b dma32
spriteDma:                  @ mosaicos de los sprites
  ldr r2, =0x06014800
dma32:
  ldr r1, =destino
  ldr r1, [r1]
  str r1, [r0, #0xD4]
  str r2, [r0, #0xD8]
  ldr r1, =0x84000004
  str r1, [r0, #0xDC]
  b bucle
baldosaDma16:
  ldr r2, =0x06000060
  ldr r1, =destino
  ldr r1, [r1]
  str r1, [r0, #0xD4]
  str r2, [r0, #0xD8]
  ldr r1, =0x80000008
  str r1, [r0, #0xDC]
  b bucle
.align 2
destino:
  .word 0x03000100
.ltorg

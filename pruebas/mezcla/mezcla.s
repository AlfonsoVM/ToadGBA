@ ROM de prueba de ToadGBA: transparencias entre fondos de texto y sprites (modo 0).
@ Cada 8 líneas cambia qué capas se mezclan (BLDCNT), cuánto (BLDALPHA) y si hay
@ ventana. Incluye una sola capa sobre todo, varias capas a la vez, capas de debajo
@ que no se mezclan, saturación de color y un sprite semitransparente. En cada línea
@ cambian además tres colores de la paleta, con escrituras de 8, 16 y 32 bits.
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

  mov r2, #0x06000000       @ baldosas: huecos y colores según una mezcla de bits
  mov r3, #0
2:
  ldr r4, =0x9E3779B1
  mul r1, r3, r4
  eor r1, r1, r1, lsr #13
  and r5, r1, r1, lsr #7
  tst r3, #0x40             @ la mitad de las baldosas, más vacías
  andne r1, r1, r5
  tst r3, #0x20
  moveq r1, #0
  str r1, [r2], #4
  add r3, r3, #1
  cmp r3, #0x1000
  blo 2b
  ldr r2, =0x06010000
  mov r3, #0x400
3:
  ldr r4, =0x9E3779B1
  mul r1, r3, r4
  eor r1, r1, r1, lsr #11
  str r1, [r2], #4
  subs r3, r3, #1
  bne 3b

  ldr r2, =0x0600C000       @ cuatro mapas de 32x32, con giros y paletas
  mov r3, #0
4:
  ldr r4, =0x6F4D
  mul r1, r3, r4
  eor r1, r1, r1, lsr #9
  strh r1, [r2], #2
  add r3, r3, #1
  cmp r3, #0x1000
  blo 4b

  ldr r2, =0x07000000       @ sprites de 64x64: uno normal y otro semitransparente
  mov r3, #0
5:
  mov r1, #0x200            @ oculto
  str r1, [r2, r3, lsl #3]
  add r3, r3, #1
  cmp r3, #128
  blo 5b
  ldr r1, =0xC0100010
  str r1, [r2]
  ldr r1, =0x1400
  strh r1, [r2, #4]
  ldr r1, =0xC0900468
  str r1, [r2, #8]
  ldr r1, =0x2800
  strh r1, [r2, #12]

  ldr r1, =0x1801           @ BG0 4bpp, BG1 8bpp, BG2 4bpp, BG3 4bpp
  strh r1, [r0, #0x08]
  ldr r1, =0x1980
  strh r1, [r0, #0x0A]
  ldr r1, =0x1A02
  strh r1, [r0, #0x0C]
  ldr r1, =0x1B03
  strh r1, [r0, #0x0E]
  ldr r1, =0x00050003
  str r1, [r0, #0x10]
  ldr r1, =0x000B0006
  str r1, [r0, #0x14]
  ldr r1, =0x0009000D
  str r1, [r0, #0x18]
  ldr r1, =0x00100001
  str r1, [r0, #0x1C]
  ldr r1, =0x28C8           @ ventana 0: columnas 40-200
  strh r1, [r0, #0x40]
  mov r1, #0xA0
  strh r1, [r0, #0x44]

  mvn r10, #0
bucle:
  ldrh r3, [r0, #6]
  cmp r3, r10
  beq bucle
  mov r10, r3
  cmp r3, #160
  bhs bucle
  ldr r2, =tabla
  mov r4, r3, lsr #3
  add r2, r2, r4, lsl #3
  ldmia r2, {r4, r5}
  strh r4, [r0]             @ DISPCNT
  mov r4, r4, lsr #16
  strh r4, [r0, #0x50]      @ BLDCNT
  strh r5, [r0, #0x52]      @ BLDALPHA
  mov r5, r5, lsr #16
  strh r5, [r0, #0x54]      @ BLDY
  ldr r1, =0x3F2D           @ WININ y WINOUT: dentro sin BG1, fuera sin efectos
  ldr r4, =0x001F
  tst r3, #4
  eorne r4, r4, #0x32
  strh r1, [r0, #0x48]
  strh r4, [r0, #0x4A]
  mov r2, #0x05000000       @ paleta: un tamaño de escritura distinto cada línea
  ldr r1, =0x4D2F
  mul r4, r1, r3
  and r5, r3, #3
  and r6, r3, #0x3C
  add r2, r2, r6, lsl #1
  cmp r5, #0
  strbeq r4, [r2, #2]
  cmp r5, #1
  strheq r4, [r2, #4]
  cmp r5, #2
  streq r4, [r2, #8]
  cmp r5, #3
  stmiaeq r2, {r4, r6}
  b bucle
.ltorg

@ DISPCNT, BLDCNT, BLDALPHA, BLDY
.macro banda disp, cnt, alfa, y
  .hword \disp, \cnt, \alfa, \y
.endm
.align 2
tabla:
  banda 0x1F40, 0x3F42, 0x0808, 0     @ BG1 (arriba del todo) sobre todo
  banda 0x1F40, 0x3F44, 0x100E, 0     @ BG2 sobre lo de abajo, saturando
  banda 0x1F40, 0x3F48, 0x040C, 0     @ BG3 sobre el fondo liso
  banda 0x1F40, 0x3F41, 0x1010, 0     @ BG0, suma completa
  banda 0x1F40, 0x0842, 0x0808, 0     @ BG1 solo sobre BG3
  banda 0x1F40, 0x1F42, 0x0808, 0     @ BG1, fondo liso no mezclable
  banda 0x1F40, 0x3F46, 0x0A06, 0     @ dos capas a la vez
  banda 0x1F40, 0x3F52, 0x0A06, 0     @ una capa y los sprites
  banda 0x1540, 0x3F42, 0x0808, 0     @ la capa que mezcla no se ve
  banda 0x1740, 0x3E41, 0x0808, 0     @ BG0 sobre BG1, BG2 y sprites
  banda 0x3F40, 0x3F42, 0x0808, 0     @ lo mismo con ventana
  banda 0x3F40, 0x3F44, 0x100E, 0
  banda 0x3F40, 0x3F41, 0x1F1F, 0
  banda 0x3F40, 0x3F46, 0x0A06, 0
  banda 0x1F40, 0x3F90, 0x0010, 4     @ aclarar solo los sprites
  banda 0x1F40, 0x3FC2, 0x0808, 7     @ oscurecer BG1
  banda 0x0240, 0x3F42, 0x0808, 0     @ una sola capa y el fondo liso
  banda 0x0040, 0x3F42, 0x0808, 0     @ ninguna capa
  banda 0x1000, 0x3F42, 0x0C04, 0     @ solo sprites, en 2D
  banda 0x1F40, 0x2142, 0x0808, 0     @ BG1 sobre BG0 y fondo liso

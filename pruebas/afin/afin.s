@ ROM de prueba de ToadGBA: fondos afines con zoom (modo 2, BG2 encima de BG3).
@ Cada 5 líneas cambia el zoom: normal, invertido, nulo, mínimo y de más de una
@ baldosa por píxel, y una franja girada. BG2 y BG3 alternan línea a línea si se
@ repiten o no fuera del mapa. Líneas 0-79 sin efectos, 80-119 con transparencia
@ y 120-159 aclarando BG2. La línea se programa al empezar, antes de dibujarse.
@ Con --defsym GIRO=1 las franjas están giradas, casi todas poco (ROM "giro").
.syntax unified
.global _start
.arm
_start:
  b inicio
  .word 0x51AEFF24          @ ToadGBA solo exige los primeros bytes de la cabecera
  .space 0xC0 - 8
inicio:
  mov r0, #0x04000000
  mov r1, #0x80             @ pantalla apagada mientras se prepara
  strh r1, [r0]

  mov r2, #0x05000000       @ paleta: 256 colores variados
  mov r3, #0
1:
  ldr r4, =0x1A2F
  mul r1, r3, r4
  strh r1, [r2], #2
  add r3, r3, #1
  cmp r3, #256
  blo 1b

  mov r2, #0x06000000       @ baldosa 0 vacía, 1 llena, 2 a rayas, 3 con un solo píxel por fila
  mov r3, #0
2:
  mov r5, r3, lsr #6        @ número de baldosa
  mov r1, #0
  add r4, r3, #1
  cmp r5, #1
  orreq r1, r4, r4, lsl #8
  addeq r1, r1, #0x0100
  cmp r5, #2
  andeq r1, r4, #0xFF
  cmp r5, #3
  bne 3f
  and r6, r3, #7
  mov r7, r3, lsr #3
  and r7, r7, #3
  cmp r7, r6, lsr #1
  moveq r1, #0xC800
3:
  strh r1, [r2], #2
  add r3, r3, #2
  cmp r3, #256
  blo 2b

  ldr r2, =0x06004000       @ mapas: muchas baldosas vacías seguidas y otras mezcladas
  mov r3, #0
4:
  add r4, r3, r3, lsr #5
  and r1, r4, #3
  tst r3, #0x18
  moveq r1, #0
  and r5, r4, #12
  orr r1, r1, r5, lsl #6
  strh r1, [r2], #2
  add r3, r3, #1
  cmp r3, #0xA00
  blo 4b

  ldr r1, =0x0808           @ BLDALPHA y BLDY
  strh r1, [r0, #0x52]
  mov r1, #8
  strh r1, [r0, #0x54]
  ldr r1, =0x0C02           @ modo 2, BG2 y BG3
  strh r1, [r0]

  mvn r10, #0
bucle:
  ldrh r3, [r0, #6]         @ VCOUNT
  cmp r3, r10
  beq bucle
  mov r10, r3
  cmp r3, #160
  bhs bucle
  ldr r2, =tabla
  add r2, r2, r3, lsl #5
  ldmia r2, {r1, r4-r9, r11}
  add r12, r0, #0x20
  stmia r12, {r1, r4-r9, r11}
  tst r3, #1
  ldreq r1, =0xA800         @ BG2: 512x512, mapa 8, se repite
  ldrne r1, =0x8800         @                      no se repite
  strh r1, [r0, #0x0C]
  ldreq r1, =0x4A01         @ BG3: 256x256, mapa 10, no se repite
  ldrne r1, =0x6A01         @                        se repite
  strh r1, [r0, #0x0E]
  mov r1, #0
  cmp r3, #80
  ldrhs r1, =0x0844         @ transparencia de BG2 sobre BG3
  cmp r3, #120
  movhs r1, #0x84           @ aclarar BG2
  strh r1, [r0, #0x50]
  b bucle
.ltorg

@ Por línea: PA y PB, PC y PD, X, Y de BG2 y luego de BG3
.set linea, 0
.macro franja pa2, pc2, x2, pa3, pc3, x3
  .rept 5
  .hword \pa2, 0, \pc2, 0
  .word \x2, linea * 0x180
  .hword \pa3, 0, \pc3, 0
  .word \x3, linea * 0x1C0 - 0x400
  .set linea, linea + 1
  .endr
.endm
.align 2
tabla:
.rept 2
.ifdef GIRO
  franja   146,   7,        0,   146,  -7,        0
  franja   128,   6,    74565,   128,  -6,  -0x1234
  franja   256,   1,    34661,   256,  -1,    36864
  franja   128,  64,      256,  -128, -64,    65280
  franja   256,  65,        0,  -256, -65,    32640
  franja     0,   3,    18816,     0,  -3,    19072
  franja     1,  -1,    18416,    -1,   1,    20464
  franja   300, -30,  -0x3210,    77,  33,   -0x800
  franja  2048,   5,     2047,  2049,  -5, -0x10001
  franja -2048,  64,   131072, -3000, -64,   196608
  franja  -131,  -7,   130944,  -156,   9,    32768
  franja     0,  64,        0,     0, -64,    32767
  franja   200, -64,  -0x8000,   683,  17,   -0x777
  franja    33,   2,    18431,   -33,  -2,    28672
  franja   512, -20,        0,  1024,  40, -0x18000
  franja   256, 256,        0,  -181, 181,    32768
.else
  franja   256, 0,        0,    256, 0,        0
  franja   131, 0,  0x12345,    156, 0,   -0x1234
  franja  -131, 0,   0x8765,   -256, 0,   0x12000
  franja     0, 0,   0x4980,      0, 0,    0x4A80
  franja     1, 0,   0x47F0,     77, 0,    -0x800
  franja   -77, 0,  -0x3210,     -1, 0,    0x5010
  franja  2048, 0,    0x7FF,   2049, 0,  -0x10001
  franja -2048, 0,  0x20000,  -2049, 0,   0x30000
  franja  3000, 0, -0x54321,   1024, 0,  -0x18000
  franja -3000, 0,  0x54321,  -1023, 0,   0x28001
  franja   300, 0,  0x1FF80,    299, 0,    0x07FF
  franja  2047, 0,  0x00001,  -2047, 0,   0x3FFFF
  franja   200,60,   0x1000,   -180,90,   0x10000
  franja    33, 0,   0x47FF,   -255, 0,    0x9000
  franja   683, 0,   0x0123,    682, 0,   -0x0777
  franja   512, 0,  -0x8000,    128, 0,    0x7F80
.endif
.endr

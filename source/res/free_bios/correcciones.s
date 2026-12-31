@ Correcciones de ToadGBA a la BIOS libre. Algunos juegos cuentan con el valor que la
@ BIOS original deja en R0, R1 y R3 al volver, y la libre dejaba otro.
@
@ Va en un hueco vacío del final (0x3C00). corregir.py lo ensambla y apunta a estas
@ rutinas la tabla de funciones. Cada una llama a la que ya había y arregla el resultado.
@ R11 y R12 se pueden usar: el gestor de SWI los guarda y los recupera.

.syntax unified
.arm
.text
.global _start
_start:

.equ CpuSet,   0x234 - 0x3C00
.equ Div,      0x738 - 0x3C00
.equ Reiniciar, 0xCB0 - 0x3C00
.equ CpuFast,  0x2C8 - 0x3C00
.equ Dif8Wram, 0x4D4 - 0x3C00
.equ Dif8Vram, 0x50C - 0x3C00
.equ Dif16,    0x558 - 0x3C00
.equ LZVram,   0x3B0 - 0x3C00
.equ RLWram,   0x628 - 0x3C00
.equ RLVram,   0x694 - 0x3C00

@ La original vuelve con BX R3, así que deja ahí la dirección de vuelta de su gestor de SWI
.equ VUELTA,   0x170

@ La original no copia nada si el origen está en la zona de la BIOS (por ejemplo, la
@ dirección 0), y hay juegos que lo hacen: Demikids se colgaba porque se copiaba la BIOS
.equ RAM_O_ROM, 0x0E000000

@ De 16 bits: R0 y R1 no cambian. Rellenar con 32 bits: R0 avanza una palabra.
nuevo_CpuSet:
  tst r0, #RAM_O_ROM
  moveq r3, #VUELTA
  bxeq lr
  mov r12, r0
  mov r11, r1
  push {lr}
  bl _start + CpuSet
  tst r2, #0x04000000
  moveq r0, r12
  moveq r1, r11
  cmp r2, #0x05000000         @ CpuSet deja en R2 solo los bits de modo
  cmpeq r0, r12
  bne 1f
  cmp r1, r11                 @ si no ha escrito nada, R0 tampoco avanza
  addne r0, r0, #4

1:
  mov r3, #VUELTA
  pop {lr}
  bx lr

@ El resto tiene el signo del dividendo, también si el divisor es negativo
nuevo_DivArm:
  mov r3, r1
  mov r1, r0
  mov r0, r3
nuevo_Div:
  mov r12, r0
  mov r11, lr
  bl _start + Div
  cmp r1, #0
  rsblt r1, r1, #0
  cmp r12, #0
  rsblt r1, r1, #0
  bx r11

@ R3 no cambia si los datos no llevan ninguna copia, y si llevan alguna queda a cero.
@ Esta sustituye entera a la que había
nuevo_LZWram:
  push {r4, r5}
  tst r0, #RAM_O_ROM
  ldr r2, [r0], #4
  beq 5f
  lsrs r2, r2, #8
  beq 5f

1:                            @ cada byte de marcas vale para 8 bloques
  ldrb r12, [r0], #1
  orr r12, r12, #0x01000000

2:
  tst r12, #0x80
  bne 3f
  ldrb r4, [r0], #1
  strb r4, [r1], #1
  subs r2, r2, #1
  beq 5f
  lsls r12, r12, #1
  bcc 2b
  b 1b

3:
  ldrb r4, [r0], #1
  ldrb r5, [r0], #1
  mov r3, r4, lsr #4
  add r3, r3, #3
  and r4, r4, #0x0F
  orr r4, r5, r4, lsl #8
  add r4, r4, #1

4:
  ldrb r5, [r1, -r4]
  strb r5, [r1], #1
  subs r2, r2, #1
  moveq r3, #0
  beq 5f
  subs r3, r3, #1
  bne 4b
  lsls r12, r12, #1
  bcc 2b
  b 1b

5:
  pop {r4, r5}
  bx lr

nuevo_LZVram:
  tst r0, #RAM_O_ROM
  addeq r0, r0, #4
  moveq r3, #0
  bxeq lr
  mov r11, lr
  bl _start + LZVram
  mov r3, #0
  bx r11

@ La original lee la cabecera con LDM, que no la rota si los datos no están alineados a 4.
@ Mortal Kombat Deadly Alliance y Tournament Edition le pasan direcciones así. Entra en la que había tras leer la cabecera
nuevo_RLWram:
  mov r11, lr
  push {r2, r3, r4}
  ldm r0!, {r2}
  bl _start + RLWram + 8
  mov r3, #VUELTA
  bx r11

nuevo_RLVram:
  mov r11, lr
  bl _start + RLVram
  mov r3, #VUELTA
  bx r11

@ RegisterRamReset. La que había no borraba la última zona de memoria que se le pedía (con
@ una sola no borraba nada), y no ponía la pantalla en blanco ni reiniciaba bien el sonido.
@ Además, varios juegos la llaman dos veces seguidas y la segunda recibe como opciones lo que
@ devolvió la primera. La original devuelve una dirección de la pila.
nuevo_Reiniciar:
  push {r0, r2, r4, lr}
  and r0, r0, #0xE0
  bl _start + Reiniciar       @ la que había, solo para los registros
  ldr r12, [sp]
  mov r4, #0x04000000
  mov r3, #0x80
  strh r3, [r4]               @ DISPCNT: pantalla en blanco

  tst r12, #0x40
  beq 1f
  strh r3, [r4, #0x84]        @ sonido encendido para borrar los dos bancos de onda
  add r1, r4, #0x90
  mov r2, #0
  mov r3, #0
  strh r3, [r4, #0x70]
  str r2, [r1]
  str r2, [r1, #4]
  str r2, [r1, #8]
  str r2, [r1, #12]
  mov r3, #0x40
  strh r3, [r4, #0x70]
  str r2, [r1]
  str r2, [r1, #4]
  str r2, [r1, #8]
  str r2, [r1, #12]
  strh r2, [r4, #0x70]
  strh r2, [r4, #0x84]
  mov r3, #0x8800
  orr r3, r3, #0x0E
  strh r3, [r4, #0x82]

1:
  tst r12, #0x80
  addne r1, r4, #0x200
  mvnne r3, #0
  strhne r3, [r1, #2]         @ IF: se borran las interrupciones pendientes

  mov r3, #0
  push {r3}
  adr r4, zonas

2:
  ldr r1, [r4], #4
  ldr r2, [r4], #4
  cmp r1, #0
  beq 3f
  lsrs r12, r12, #1
  bcc 2b
  mov r0, sp
  bl _start + CpuFast
  b 2b

3:
  add sp, sp, #4
  pop {r0, r2, r4, lr}
  ands r12, r0, #0xFF
  sub r0, sp, #0x18
  moveq r0, #0
  cmp r12, #0x80
  moveq r0, #0x100
  mov r1, #0x03000000
  tst r12, #2
  orrne r1, r1, #0x7E00
  mov r3, #VUELTA
  bx lr

zonas:
  .word 0x02000000, 0x01010000
  .word 0x03000000, 0x01001F80
  .word 0x05000000, 0x01000100
  .word 0x06000000, 0x01006000
  .word 0x07000000, 0x01000100
  .word 0, 0

@ R3 queda con la segunda palabra del último bloque, si ha copiado algo
nuevo_CpuFast:
  tst r0, #RAM_O_ROM
  bxeq lr
  mov r12, r1
  mov r11, lr
  bl _start + CpuFast
  cmp r1, r12
  ldrne r3, [r1, #-28]
  bx r11

@ R0 debe acabar justo detrás de los datos leídos
nuevo_Dif8Wram:
  tst r0, #RAM_O_ROM
  addeq r0, r0, #4
  moveq r3, #VUELTA
  bxeq lr
  mov r11, lr
  ldr r12, [r0]
  bl _start + Dif8Wram
  movs r12, r12, lsr #8
  subne r0, r0, #1
  mov r3, #VUELTA
  bx r11

nuevo_Dif8Vram:
  tst r0, #RAM_O_ROM
  addeq r0, r0, #4
  moveq r3, #VUELTA
  bxeq lr
  mov r11, r0
  push {lr}
  bl _start + Dif8Vram
  ldr r12, [r11], #4
  add r0, r11, r12, lsr #8
  mov r3, #VUELTA
  pop {lr}
  bx lr

nuevo_Dif16:
  tst r0, #RAM_O_ROM
  addeq r0, r0, #4
  bxeq lr
  mov r11, lr
  ldr r12, [r0]
  bl _start + Dif16
  movs r12, r12, lsr #8
  subne r0, r0, #2
  bx r11

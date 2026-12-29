@ Correcciones de ToadGBA a la BIOS libre. Algunos juegos cuentan con el valor que la
@ BIOS original deja en R0, R1 y R3 al volver, y la libre dejaba otro.
@
@ Va en un hueco vacío del final (0x3E00). corregir.py lo ensambla y apunta a estas
@ rutinas la tabla de funciones. Cada una llama a la que ya había y arregla el resultado.
@ R11 y R12 se pueden usar: el gestor de SWI los guarda y los recupera.

.syntax unified
.arm
.text
.global _start
_start:

.equ CpuSet,   0x234 - 0x3E00
.equ Div,      0x738 - 0x3E00
.equ LZVram,   0x3B0 - 0x3E00
.equ RLWram,   0x628 - 0x3E00
.equ RLVram,   0x694 - 0x3E00

@ La original vuelve con BX R3, así que deja ahí la dirección de vuelta de su gestor de SWI
.equ VUELTA,   0x170

@ De 16 bits: R0 y R1 no cambian. Rellenar con 32 bits: R0 avanza una palabra.
nuevo_CpuSet:
  mov r12, r0
  mov r11, r1
  push {lr}
  bl _start + CpuSet
  tst r2, #0x04000000
  moveq r0, r12
  moveq r1, r11
  cmp r2, #0x05000000         @ CpuSet deja en R2 solo los bits de modo
  addeq r0, r0, #4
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
  ldr r2, [r0], #4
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

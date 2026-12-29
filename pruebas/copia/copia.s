@ ROM de prueba de ToadGBA: código que se copia una y otra vez a RAM.
@ Copia funciones distintas a la misma dirección (IWRAM y EWRAM, ARM y Thumb), las
@ ejecuta en varios órdenes y comprueba el resultado. También cambia una sola
@ instrucción al final de una función ya ejecutada, y su longitud.
@ Pantalla verde: todo correcto. Roja: alguna versión equivocada.
.syntax unified
.global _start
.arm
_start:
  b inicio
  .word 0x51AEFF24          @ ToadGBA solo exige los primeros bytes de la cabecera
  .space 0xC0 - 8
inicio:
  ldr sp, =0x03007F00
  mov r11, #0               @ fallos
  mov r10, #0               @ vuelta
vuelta:
  ldr r9, =pasos
paso:
  ldmia r9!, {r4-r8}        @ origen, fin, destino, salto, esperado
  cmp r4, #0
  beq fin_vuelta
  mov r2, r6
copiar:
  ldrh r3, [r4], #2         @ de 16 en 16 bits, vale para las dos RAM
  strh r3, [r2], #2
  cmp r4, r5
  blo copiar
  mov r0, r10
  mov lr, pc
  bx r7
  add r8, r8, r10
  cmp r0, r8
  addne r11, r11, #1
  b paso
fin_vuelta:
  add r10, r10, #1
  cmp r10, #40
  blo vuelta

  mov r0, #0x04000000
  ldr r1, =0x0403
  strh r1, [r0]
  mov r1, #0x001F
  cmp r11, #0
  moveq r1, #0x03E0
  orr r1, r1, r1, lsl #16
  mov r2, #0x06000000
  ldr r3, =240 * 160 * 2
1:
  str r1, [r2], #4
  subs r3, r3, #4
  bne 1b
2:
  b 2b
.ltorg

.align 2
arm_a:  add r0, r0, #1
        add r0, r0, #10
        bx lr
arm_a_fin:
arm_b:  add r0, r0, #2          @ mismo largo, otro principio
        add r0, r0, #10
        bx lr
arm_b_fin:
arm_c:  add r0, r0, #1          @ mismo principio, otro final
        add r0, r0, #20
        bx lr
arm_c_fin:
arm_d:  add r0, r0, #1          @ empieza como la A y sigue más
        add r0, r0, #10
        add r0, r0, #100
        bx lr
arm_d_fin:
arm_e:  bx lr                   @ más corta
arm_e_fin:
arm_f:  mov r1, #5              @ bucle
1:      add r0, r0, #3
        subs r1, r1, #1
        bne 1b
        bx lr
arm_f_fin:
.thumb
thu_a:  adds r0, #1
        adds r0, #10
        bx lr
        nop
thu_a_fin:
thu_b:  adds r0, #1
        adds r0, #30
        bx lr
        nop
thu_b_fin:
thu_c:  movs r1, #4
1:      adds r0, #7
        subs r1, #1
        bne 1b
        bx lr
        nop
thu_c_fin:
.arm
.align 2
.macro p nombre, destino, thumb, valor
  .word \nombre, \nombre\()_fin, \destino, \destino + \thumb, \valor
.endm
pasos:
.irp d, 0x03000100, 0x02000100, 0x03000102
.if \d != 0x03000102
  p arm_a, \d, 0, 11
  p arm_b, \d, 0, 12
  p arm_a, \d, 0, 11
  p arm_c, \d, 0, 21
  p arm_d, \d, 0, 111
  p arm_a, \d, 0, 11
  p arm_e, \d, 0, 0
  p arm_f, \d, 0, 15
  p arm_d, \d, 0, 111
  p arm_d, \d, 0, 111
.endif
  p thu_a, \d, 1, 11
  p thu_b, \d, 1, 31
  p thu_c, \d, 1, 28
  p thu_a, \d, 1, 11
  p thu_a, \d, 1, 11
.endr
  p arm_c, 0x03000100, 0, 21
  p thu_b, 0x03000100, 1, 31
  p arm_c, 0x03000100, 0, 21
  .word 0, 0, 0, 0, 0

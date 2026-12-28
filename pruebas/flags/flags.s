@ ROM de prueba de ToadGBA. Ver generar.py.
@ r1=a r2=b r3=acarreo r4=resultado esperado r5=flags esperados r6=resultado r7=flags
@ r8=n.o de comprobación r9=fallos r10=tabla r11=fin r12=primer fallo
.syntax unified
.global _start
.arm
_start:
  b inicio
  .word 0x51AEFF24          @ ToadGBA solo exige los primeros bytes de la cabecera
  .space 0xC0 - 8
inicio:
  mov r8, #0
  mov r9, #0
  mov r12, #0
  ldr r10, =tabla
  ldr r11, =fin_tabla

.macro ANOTA                @ entra con Z=1 si es correcto
  add r8, r8, #1
  addne r9, r9, #1
  bne 91f
  b 92f
91:
  cmp r12, #0
  moveq r12, r8
92:
.endm

.macro COMPLETA
  mrs r7, cpsr
  and r7, r7, #0xF0000000
  cmp r7, r5
  cmpeq r6, r4
  ANOTA
.endm

.macro PRUEBA op, desp
  ldr r4, [r10, #\desp]
  ldr r5, [r10, #\desp + 4]
  cmp r3, #1                @ C = acarreo de entrada
  \op r6, r1, r2
  COMPLETA
  mov r6, r1                @ destino = primer operando
  cmp r3, #1
  \op r6, r6, r2
  COMPLETA
  mov r6, r2                @ destino = segundo operando
  cmp r3, #1
  \op r6, r1, r6
  COMPLETA
  mov r7, #0                @ solo se usa C: el dynarec omite el resto
  cmp r3, #1
  \op r6, r1, r2
  movcs r7, #0x20000000
  and r0, r5, #0x20000000
  cmp r7, r0
  ANOTA
  mov r7, #0                @ solo se usa V
  cmp r3, #1
  \op r6, r1, r2
  movvs r7, #0x10000000
  and r0, r5, #0x10000000
  cmp r7, r0
  ANOTA
  cmp r2, #0                @ operando inmediato
  bne 93f
  cmp r3, #1
  \op r6, r1, #0
  COMPLETA
93:
.endm

bucle:
  ldmia r10, {r1, r2, r3}
  PRUEBA adcs, 12
  PRUEBA sbcs, 20
  PRUEBA rscs, 28
  add r10, r10, #36
  cmp r10, r11
  blo bucle

  ldr r10, =tabla
bucle_t:
  ldmia r10, {r1, r2, r3}
.macro THUMB_OP rutina, desp
  ldr r4, [r10, #\desp]
  ldr r5, [r10, #\desp + 4]
  mov r6, r1
  mov r7, #0
  ldr r0, =\rutina + 1
  mov lr, pc
  bx r0
  and r0, r5, #0x30000000
  cmp r7, r0
  cmpeq r6, r4
  ANOTA
.endm
  THUMB_OP t_adc, 12
  THUMB_OP t_sbc, 20
  add r10, r10, #36
  cmp r10, r11
  blo bucle_t

  @ Resultado en pantalla (modo 3)
  mov r0, #0x04000000
  ldr r1, =0x0403
  strh r1, [r0]
  cmp r9, #0
  ldreq r1, =0x03E003E0
  ldrne r1, =0x001F001F
  mov r0, #0x06000000
  ldr r2, =240 * 160 * 2
1:
  str r1, [r0], #4
  subs r2, r2, #4
  bne 1b
  ldr r1, =0x7FFF7FFF
  ldr r0, =0x06000000 + 240 * 2 * 120
  mov r2, #16               @ filas
2:
  mov r3, #11               @ bits, de mayor a menor
3:
  mov r4, r12, lsr r3
  tst r4, #1
  strne r1, [r0]
  strne r1, [r0, #4]
  strne r1, [r0, #8]
  strne r1, [r0, #12]
  strne r1, [r0, #16]
  strne r1, [r0, #20]
  add r0, r0, #30
  add r0, r0, #2
  subs r3, r3, #1
  bpl 3b
  add r0, r0, #96           @ siguiente fila: 480 - 12 * 32
  subs r2, r2, #1
  bne 2b
4:
  b 4b
.ltorg

.thumb
.align 2
t_adc:
  cmp r3, #1
  adcs r6, r2
  b t_flags
.align 2
t_sbc:
  cmp r3, #1
  sbcs r6, r2
t_flags:
  bcc 1f
  bvc 2f
  movs r7, #3
  b 3f
2:
  movs r7, #2
  b 3f
1:
  bvc 3f
  movs r7, #1
3:
  lsls r7, r7, #28
  bx lr
.ltorg
.arm

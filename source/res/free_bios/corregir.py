#!/usr/bin/env python3
"""Aplica correcciones.s a la BIOS libre.

Uso: corregir.py <bios original de Cult-of-GBA> <salida>
Necesita arm-none-eabi-as, -ld, -objcopy y -nm. Comprueba que la entrada sea la esperada.
"""
import hashlib
import os
import struct
import subprocess
import sys
import tempfile

ORIGEN = "5b5178cb8bc10c2a95546c9a72cd59575120d2a3034e900fc772c38c48fc2dd9"
LUGAR = 0x3C00
TABLA = 0x17C
FUNCIONES = {0x01: "Reiniciar", 0x06: "Div", 0x07: "DivArm", 0x0B: "CpuSet", 0x0C: "CpuFast",
             0x11: "LZWram", 0x12: "LZVram", 0x14: "RLWram", 0x15: "RLVram",
             0x16: "Dif8Wram", 0x17: "Dif8Vram", 0x18: "Dif16"}

entrada, salida = sys.argv[1:3]
bios = bytearray(open(entrada, "rb").read())
if hashlib.sha256(bios).hexdigest() != ORIGEN:
    sys.exit("La BIOS de entrada no es la del commit indicado en README.md")

fuente = os.path.join(os.path.dirname(os.path.abspath(__file__)), "correcciones.s")
with tempfile.TemporaryDirectory() as d:
    o, elf, b = (os.path.join(d, n) for n in ("c.o", "c.elf", "c.bin"))
    subprocess.run(["arm-none-eabi-as", "-march=armv4t", fuente, "-o", o], check=True)
    subprocess.run(["arm-none-eabi-ld", "-Ttext", hex(LUGAR), o, "-o", elf], check=True)
    subprocess.run(["arm-none-eabi-objcopy", "-O", "binary", elf, b], check=True)
    codigo = open(b, "rb").read()
    simbolos = {}
    for linea in subprocess.run(["arm-none-eabi-nm", elf], capture_output=True, text=True, check=True).stdout.splitlines():
        valor, _, nombre = linea.split()
        simbolos[nombre] = int(valor, 16)

if len(codigo) > 0x4000 - LUGAR or any(bios[LUGAR:LUGAR + len(codigo)]):
    sys.exit("No hay hueco para las correcciones")

bios[LUGAR:LUGAR + len(codigo)] = codigo
for numero, nombre in FUNCIONES.items():
    struct.pack_into("<I", bios, TABLA + numero * 4, simbolos["nuevo_" + nombre])

open(salida, "wb").write(bios)
print("SHA-256:", hashlib.sha256(bios).hexdigest())

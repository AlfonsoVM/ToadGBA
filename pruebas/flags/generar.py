#!/usr/bin/env python3
"""Genera flags.gba: comprueba ADC, SBC y RSC (resultado y flags NZCV) en ARM y Thumb.

Los valores esperados se calculan aquí con enteros de Python, sin usar el emulador.
Pantalla verde: todo correcto. Roja: hay fallos, y los cuadros blancos de abajo son,
en binario, el número de la primera comprobación que falla.
Necesita binutils-arm-none-eabi.  Uso: generar.py salida.gba
"""
import subprocess, sys, tempfile
from pathlib import Path

M = 0xFFFFFFFF
V = [0, 1, 2, 0x12345678, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFE, M]


def suma(a, b, c):
    r = a + b + c
    s = lambda x: x - (1 << 32) if x >> 31 else x
    t = s(a) + s(b) + c
    q = r & M
    return q, (q >> 31) << 31 | (q == 0) << 30 | (r > M) << 29 | (t != s(q)) << 28


filas = [(a, b, c, *suma(a, b, c), *suma(a, b ^ M, c), *suma(b, a ^ M, c))
         for a in V for b in V for c in (0, 1)]

texto = (Path(__file__).parent / "flags.s").read_text()
texto += "\n.align 2\ntabla:\n" + "".join(
    "  .word " + ",".join(f"0x{x:08x}" for x in f) + "\n" for f in filas) + "fin_tabla:\n"
with tempfile.TemporaryDirectory() as d:
    d = Path(d)
    (d / "f.s").write_text(texto)
    subprocess.run(["arm-none-eabi-as", "-mcpu=arm7tdmi", "-o", d / "f.o", d / "f.s"], check=True)
    subprocess.run(["arm-none-eabi-ld", "-Ttext=0x08000000", "-o", d / "f.elf", d / "f.o"], check=True)
    subprocess.run(["arm-none-eabi-objcopy", "-O", "binary", d / "f.elf", sys.argv[1]], check=True)

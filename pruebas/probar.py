#!/usr/bin/env python3
"""Arranca ToadGBA en PPSSPPHeadless con ROMs de prueba libres y compara la pantalla.

Cada prueba se ejecuta como PSP-1000 (32 MB) y como PSP-2000/3000 (64 MB).
Las referencias salen de la v1.0.43. Reflejan lo que ToadGBA hace hoy, incluidos sus
fallos conocidos ("Failed test N"): si una corrección cambia el resultado a mejor,
actualiza la referencia con --actualizar en el mismo PR y explícalo.

No mide rendimiento y no sustituye a la prueba en una PSP real.
"""
import argparse, os, shutil, struct, subprocess, sys
from pathlib import Path
from PIL import Image, ImageChops

PRUEBAS = {
    "arm": "arm/arm.gba", "thumb": "thumb/thumb.gba", "memory": "memory/memory.gba",
    "bios": "bios/bios.gba", "nes": "nes/nes.gba",
    "hello": "ppu/hello.gba", "shades": "ppu/shades.gba", "stripes": "ppu/stripes.gba",
    "sram": "save/sram.gba", "flash64": "save/flash64.gba",
    "flash128": "save/flash128.gba", "none": "save/none.gba",
    "flags": None,     # ROM propia, se genera con pruebas/flags/generar.py
    "fundido": None,   # ROM propia, pruebas/fundido/fundido.s
    "afin": None,      # ROM propia, pruebas/afin/afin.s
    "giro": None,      # la misma, con los fondos girados
    "mezcla": None,    # ROM propia, pruebas/mezcla/mezcla.s
    "copia": None,     # ROM propia, pruebas/copia/copia.s
    "franjas": None,   # ROM propia, pruebas/franjas/franjas.s
    "sprites": None,   # ROM propia, pruebas/sprites/sprites.s
    "sprites2": None,  # la misma, con OAM libre en H-Blank
    "sprites3": None,  # la primera, sin el límite de sprites
}
MODELOS = {"1000": 0, "3000": 1}   # PSPModel en ppsspp.ini
AQUI = Path(__file__).resolve().parent


def config():
    """toadgba.cfg: 34 opciones y 16 botones, en el orden de save_config_file()."""
    o = [0] * 34
    o[1] = 100                    # ampliación
    o[4] = 2                      # sin frameskip
    o[6] = 3                      # 333 MHz
    o[7] = 10                     # volumen
    o[8] = 1; o[13] = 4; o[14] = 1
    o[23] = 1                     # reanudar el último juego: evita usar el menú
    o[25] = o[26] = 4; o[27] = o[28] = 8
    o[31] = o[32] = o[33] = 4
    return struct.pack("<50I", *o, 14, 4, 5, 15, 6, 7, 1, 2, 0, 3, 9, 8, 0, 1, 2, 3)


def ensamblar(fuente, destino, *opciones):
    o, elf = destino.with_suffix(".o"), destino.with_suffix(".elf")
    subprocess.run(["arm-none-eabi-as", "-mcpu=arm7tdmi", *opciones, "-o", o, fuente], check=True)
    subprocess.run(["arm-none-eabi-ld", "-Ttext=0x08000000", "-o", elf, o], check=True)
    subprocess.run(["arm-none-eabi-objcopy", "-O", "binary", elf, destino], check=True)


def ejecutar(nombre, rom, modelo, a, trabajo):
    ms = trabajo / f"ms-{nombre}-{modelo}"
    shutil.rmtree(ms, ignore_errors=True)
    d = ms / "PSP/GAME/ToadGBA"
    for s in ("roms", "save", "state", "cfg", "cheat", "overlays"):
        (d / s).mkdir(parents=True)
    for f in ("EBOOT.PBP", "ToadGBA.prx"):
        shutil.copy(a.build / f, d)
    if a.bios:
        shutil.copy(a.bios, d / "gba_bios.bin")
    (d / "roms/t.gba").write_bytes(rom.read_bytes().ljust(1 << 20, b"\0"))
    # La v1.0.43 recorta el último carácter si las líneas no acaban en CRLF
    (d / "dir.ini").write_bytes(b"".join(
        l + b"\r\n" for l in (b"rom_directory = roms", b"save_directory = save",
        b"save_state_directory = state", b"game_config_directory = cfg",
        b"snapshot_directory = ms0:/PICTURE", b"cheat_directory = cheat",
        b"overlay_directory = overlays")))
    (d / "toadgba.cfg").write_bytes(config())
    # Los colores del juego, sin perfil: TGC1, perfil, brillo, contraste, saturacion...
    (d / "picture.cfg").write_bytes(struct.pack("<16I", 0x31434754, 0, 100, 100, 100, 0,
        100, 100, 100, *[0] * 7))
    # El límite de sprites viene desactivado. Va en el archivo del juego, con el volumen
    if nombre in ("sprites", "sprites2"):
        (d / "cfg/t.cfg").write_bytes(struct.pack("<23I", 0, 100, 0, 2, 0, 3, 10 + 2 * 11,
            14, 4, 5, 15, 6, 7, 1, 2, 0, 3, 9, 8, 0, 1, 2, 3))
    (d / "lastPlayed").write_bytes(b"ms0:/PSP/GAME/ToadGBA/roms/t.gba")
    ini = trabajo / f"modelo-{modelo}.ini"
    ini.write_text(f"[SystemParam]\nPSPModel = {MODELOS[modelo]}\n")
    png = trabajo / f"{nombre}-{modelo}.png"
    png.unlink(missing_ok=True)
    log = trabajo / f"{nombre}-{modelo}.log"
    with open(log, "wb") as f:
        try:
            r = subprocess.run([str(a.ppsspp), "--graphics=software", "--log", "--loglevel=3",
                f"--memstick={ms}", f"--appendconfig={ini}", "--timeout-wall=60",
                "--timeout-emulated=9", f"--screenshot-at=8:{png}", str(d / "EBOOT.PBP")],
                stdout=f, stderr=subprocess.STDOUT, timeout=90).returncode
        except subprocess.TimeoutExpired:
            return None, "PPSSPP colgado"
    shutil.rmtree(ms, ignore_errors=True)
    if not png.exists():
        return None, f"sin captura (código {r})"
    # Sin escalado, la imagen de la GBA ocupa la esquina superior izquierda
    return Image.open(png).convert("RGB"), ""


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--build", type=Path, required=True)
    p.add_argument("--ppsspp", type=Path, required=True)
    p.add_argument("--roms", type=Path, required=True)
    p.add_argument("--bios", type=Path, help="solo para versiones sin BIOS incluida")
    p.add_argument("--salida", type=Path, default=Path("resultado-pruebas"))
    p.add_argument("--actualizar", action="store_true")
    a = p.parse_args()
    a.salida = a.salida.resolve(); a.salida.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, str(AQUI / "flags/generar.py"), str(a.salida / "flags.gba")], check=True)
    for n in ("fundido", "afin", "mezcla", "copia", "franjas", "sprites"):
        ensamblar(AQUI / n / f"{n}.s", a.salida / f"{n}.gba")
    ensamblar(AQUI / "afin/afin.s", a.salida / "giro.gba", "--defsym", "GIRO=1")
    ensamblar(AQUI / "sprites/sprites.s", a.salida / "sprites2.gba", "--defsym", "LIBRE=1")
    shutil.copy(a.salida / "sprites.gba", a.salida / "sprites3.gba")
    filas, fallos = [], 0
    for nombre, ruta in PRUEBAS.items():
        ref = AQUI / "referencias" / f"{nombre}.png"
        for modelo in MODELOS:
            img, error = ejecutar(nombre, a.roms / ruta if ruta else a.salida / f"{nombre}.gba", modelo, a, a.salida)
            if img and a.actualizar and modelo == "3000":
                img.save(ref)
            if not error:
                if not ref.exists():
                    error = "falta la referencia"
                else:
                    r = Image.open(ref).convert("RGB")
                    if r.size != img.size or ImageChops.difference(r, img).getbbox():
                        error = "la pantalla no coincide"
            fallos += bool(error)
            filas.append((nombre, modelo, error))
            print(f"{'FALLO' if error else 'ok   '} {nombre:9} PSP-{modelo} {error}", flush=True)
    resumen = os.environ.get("GITHUB_STEP_SUMMARY")
    if resumen:
        with open(resumen, "a") as f:
            f.write(f"### Pruebas en PPSSPP: {len(filas) - fallos}/{len(filas)} iguales a la referencia\n")
            for n, m, e in filas:
                if e:
                    f.write(f"- ❌ {n} (PSP-{m}): {e}\n")
    print(f"{len(filas) - fallos}/{len(filas)} correctas")
    return 1 if fallos else 0


if __name__ == "__main__":
    sys.exit(main())

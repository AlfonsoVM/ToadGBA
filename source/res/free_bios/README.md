# BIOS libre de GBA

`free_bios.bin` es la BIOS de sustitución de DenSinH y fleroviux, escrita desde cero
y publicada con licencia MIT (ver `LICENSE`). No contiene código de Nintendo.

- Origen: https://github.com/Cult-of-GBA/BIOS
- Commit: 61158c3ca38e5742425c65ae3d7080c02f59df57
- SHA-256 del original: 5b5178cb8bc10c2a95546c9a72cd59575120d2a3034e900fc772c38c48fc2dd9

Va dentro de ToadGBA y se usa cuando no hay un `gba_bios.bin` junto al `EBOOT.PBP`.
Sus autores avisan de que faltan algunas funciones, sobre todo de sonido, así que
algún juego puede necesitar la BIOS original.

## Correcciones de ToadGBA

El binario lleva los cambios de `correcciones.s`, con la misma licencia. Hacen que estas
funciones devuelvan lo mismo que la BIOS original:

- `RegisterRamReset`: la que había no borraba la última zona de memoria que se le pedía, no
  ponía la pantalla en blanco y devolvía otro valor. Drill Dozer, Phalanx, Crazy Chase y
  Tweety and the Magic Gems se quedaban en blanco.
- `CpuSet`, `CpuFastSet`, LZ77 y Diff: no copian nada si el origen está en la zona de la
  BIOS. Demikids Light y Dark Version se colgaban.
- Descompresión RL a RAM: lee bien la cabecera si los datos no están alineados. Sin esto,
  Mortal Kombat Deadly Alliance y Tournament Edition salían con basura en pantalla.
- `Div` y `DivArm`: signo del resto cuando el divisor es negativo.
- Valores que quedan en R0, R1 y R3 al volver de casi todas ellas.

Para rehacerlo: `python3 corregir.py <bios original> free_bios.bin`.
SHA-256 del resultado: 1cc7043568f0712aefc14041a832455370f8491c55e4bd89a95248c5e36a45a7

# ToadGBA

[English](README.md) · **Español**

![ToadGBA](source/res/ICON0.png)

**Un emulador de Game Boy Advance para PSP**, con un menú claro, carátulas, buenos colores
y opciones pensadas para jugar desde el primer momento. Es un fork de
[FrogGBA](https://github.com/tzubertowski/FrogGBA), que viene de TempGBA y gpSP.

> **Hecho con IA.** El código lo escribe Claude y AlfonsoVM lo prueba en una PSP real.
> [¿Es seguro?](#es-seguro-instalarlo) · [Cómo se hace y se comprueba](#hecho-con-ia).

**[Descargar la última versión](https://github.com/AlfonsoVM/ToadGBA/releases)** ·
[Novedades](RELEASE.md#español)

| | |
|---|---|
| ![Lista de juegos con carátula](documents/images/browser.png) | ![Menú principal](documents/images/menu.png) |
| ![Opciones de imagen, cada una con su explicación](documents/images/picture.png) | ![Un juego a toda la altura](documents/images/game.png) |

*Las imágenes son de ROMs de prueba hechas para esta página. ToadGBA no incluye ningún
juego. El menú sale en inglés, pero también está en español.*

## Instalación

Necesitas una PSP con custom firmware (CFW), por ejemplo 6.61 LME, PRO-C2 o ARK-4.

1. Crea la carpeta `/PSP/GAME/ToadGBA/` en la tarjeta de memoria.
2. Copia dentro `EBOOT.PBP` y `ToadGBA.prx`.
3. Abre **ToadGBA** desde *Juego → Memory Stick*.
4. Pon tus juegos en `/PSP/GAME/ToadGBA/roms/`, o elige otra carpeta en
   *Sistema → Carpetas*.

**No hace falta la BIOS de la GBA.** ToadGBA incluye
[una libre](https://github.com/Cult-of-GBA/BIOS). Si pones tu `gba_bios.bin` junto a
`EBOOT.PBP`, se usa esa.

**Para ponerlo en español:** *System → Language*.

**¿Vas a actualizar?** Sustituye los dos archivos. Tus partidas, estados y opciones se
conservan. Mira [qué cambia al actualizar](RELEASE.md#al-actualizar-desde-la-v1043).

## Qué tiene

### Imagen

- **Tamaños:** toda la altura sin estirar ni recortar (el de fábrica), 150%, original,
  estirado, 4:3, llenar, o cualquiera entre 50% y 200%.
- **Filtros:** Sharp Bilinear, Bilinear y Suave.
- **Rejilla** como la de la pantalla de la GBA, con tres intensidades.
- **Perfiles de color** de la GBA, la GBA SP y la Game Boy Micro, además de brillo,
  contraste, saturación, temperatura y RGB.
- **Ajustes rápidos** que cambian todo esto de una vez.
- **Mezclar imágenes** (frame blending): imita el retardo de la pantalla de la GBA y ayuda con las
  transparencias. En Auto solo se activa si hace falta.
- **Ajustes para un juego**, para que cada uno tenga su propia imagen.
- **Luz de la pantalla** con más niveles que el botón de la PSP.
- **Marcos** alrededor del juego.

### Velocidad y batería

- **Saltar imágenes** (frameskip) en Smart: solo lo hace si el juego va lento.
- **Reloj de la CPU automático:** baja la velocidad de la PSP cuando al juego le sobra.
- **Avance rápido** a 2x y 3x.

### Guardado

- Partidas en el formato `.sav` de siempre, también las que vienen de otros emuladores.
- 10 estados por juego, con su imagen.
- **Estado automático:** sigue donde dejaste el juego.
- **Abrir el último juego** al arrancar ToadGBA.

### Y además

- Menú en **español e inglés**, con una explicación de cada opción.
- **Carátulas** en la lista de juegos.
- **Juegos recientes y favoritos**, cada uno en su pestaña. L y R cambian de pestaña, y el
  triángulo añade un juego a tus favoritos o lo quita.
- Reloj para juegos como Pokémon, **sensor de sol** para Boktai y **giroscopio** para
  WarioWare: Twisted! con el stick.
- Trucos, capturas de pantalla y botones configurables.

## Controles

| Botón | Qué hace |
|---|---|
| HOME | Menú |
| SELECT + △ | Avance rápido: 2x, 3x y normal |
| SELECT + □ | Mostrar los FPS |
| SELECT + arriba / abajo | Más o menos sol, solo en Boktai |

Los atajos con SELECT se cambian o se quitan en *Controles → Atajos*, y el resto en
*Controles → Botones*.

## Carátulas

Pon un PNG con el mismo nombre que el juego en la carpeta `Imgs`, que ToadGBA crea dentro
de tu carpeta de juegos:

```
roms/Mi juego.gba
roms/Imgs/Mi juego.png
```

El tamaño máximo es 2048 × 2048. Una imagen pequeña, de unos 480 × 320, aparece antes.

## Preguntas

**Un juego va lento. ¿Qué hago?** Deja *Saltar imágenes* en Smart. En *Imagen*, pon
*Ajuste rápido* en "Más rápido". Si sigue lento, prueba el reloj de la CPU a 333 MHz en *Velocidad*.

**¿Puedo usar archivos ZIP?** Sí, pero los `.gba` cargan antes. En una PSP-1000, un juego
dentro de un ZIP no puede pasar de 8 MB. El mismo juego en `.gba` sí funciona.

**¿En qué PSP funciona?** Está hecho para todas: 1000, 2000, 3000, Go y Street. De momento
la v1.1 se ha probado en una PSP-3000 real, y en un emulador de PC como PSP-1000 y como
PSP-3000. Si la pruebas en otro modelo,
[cuéntanos cómo va](https://github.com/AlfonsoVM/ToadGBA/issues).

**Algo falla.** [Abre un issue](https://github.com/AlfonsoVM/ToadGBA/issues) con el juego,
el modelo de PSP, la versión de ToadGBA (sale abajo en el menú) y lo que estabas haciendo.
No adjuntes juegos.

## Marcos propios

1. Entra en **[froggba.onrender.com](https://froggba.onrender.com)**, el conversor de
   FrogGBA, y sube un PNG de 480 × 272 con el centro transparente.
2. Copia el archivo `.ovl` que te da en `/PSP/GAME/ToadGBA/overlays/`. La web indica la
   carpeta de FrogGBA, pero aquí es esta.
3. En el juego, pulsa HOME y elígelo en *Marco*.

## ¿Es seguro instalarlo?

**Sí. ToadGBA no cambia nada del sistema de la PSP.** Es un programa más dentro de la
tarjeta de memoria, como un juego. No es un firmware ni instala nada en la consola.

- **No toca la memoria interna de la PSP**, que es donde está el sistema. Estropear eso es
  lo que puede dejar una consola inservible, y en ToadGBA no hay código que lo haga.
- **No se conecta a internet.** No envía ni descarga nada.
- **No fuerza la consola.** La velocidad máxima que usa es 333 MHz, la misma que Sony
  permite a los juegos.
- **Solo guarda lo suyo:** partidas, estados, opciones y capturas, en su carpeta, en
  `/PICTURE` o en las carpetas que tú elijas.
- **Se quita borrando su carpeta.** El sistema de la PSP queda como estaba.

**¿Y si la IA se ha equivocado?** Puede haber fallos, como en cualquier programa. Lo normal
es que un juego se vea mal, vaya lento o se quede colgado. Si se cuelga, mantén el botón de
encendido hacia arriba hasta que la consola se apague, y vuelve a encenderla. Lo que sí
podrías perder es el avance de una partida, así que **guarda una copia de tus `.sav`** antes
de actualizar.

**No hace falta que te fíes de estas palabras.** Todo el código está aquí. Cualquiera puede
leerlo, comprobar lo que decimos y compilar su propia copia. Descarga ToadGBA solo desde
[esta página](https://github.com/AlfonsoVM/ToadGBA/releases): las copias de otros sitios
pueden estar modificadas.

<details>
<summary>Detalles para quien sepa programar</summary>

- El código de ToadGBA no usa `flash0:`–`flash3:`, el registro del sistema, la NAND, la red
  ni el Wi-Fi.
- El programa compilado importa cuatro funciones de `sceNetInet` (cerrar, enviar, recibir y
  leer el error). Las añade la librería C del SDK de PSP. No están las de crear ni abrir una
  conexión, y ToadGBA no carga los módulos de red.
- El emulador funciona en modo usuario. Incluye un solo módulo de kernel, `backlight.prx`,
  que lee y cambia el brillo de la pantalla. Es corto, está en
  [`source/prx/backlight`](source/prx/backlight) y se carga solo si eliges un nivel de luz.
- Si pones a mano `ku_bridge.prx` o `exception.prx` en su carpeta, también los carga. No
  vienen con ToadGBA ni hacen falta.
- El reloj se cambia con la función oficial, entre 166 y 333 MHz.

</details>

## Hecho con IA

**El código de ToadGBA está escrito con IA. Conviene que lo sepas antes de probarlo.**

- **Quién lo escribe:** todos los cambios de código de la v1.1 los ha escrito
  [Claude](https://claude.com), la IA de Anthropic. La mayoría de los cambios de las
  versiones anteriores de ToadGBA también se hicieron con ella. Esta página y las
  novedades, también.
- **Quién decide:** AlfonsoVM elige qué se hace, juega a las versiones de prueba en una
  PSP-3000 real, dice qué está mal y decide qué se publica. No revisa el código línea a línea.
- **Cómo se comprueba:** cada cambio se compila y pasa 38 pruebas automáticas en un
  emulador de PC. Para la v1.1, además, se ha comparado automáticamente el principio de
  muchos juegos
  con mGBA. Esto encuentra muchos errores, pero no todos, y no sustituye a jugar en una PSP
  de verdad.
- **De dónde viene:** ToadGBA se apoya en años de trabajo de las personas que salen
  en [Gracias](#gracias). El emulador que escribieron sigue siendo la base de este.

Todos los cambios son públicos, con su motivo, sus riesgos y lo que no se ha probado, en
las [pull requests](https://github.com/AlfonsoVM/ToadGBA/pulls?q=is%3Apr+is%3Aclosed). Las
reglas que sigue la IA están en [AGENTS.md](AGENTS.md).

## Compilar

Con Docker:

```bash
docker compose build
docker compose run --rm psp-dev
```

Salen `build/EBOOT.PBP` y `build/ToadGBA.prx`. Hay más información, en inglés, en
[BUILD_INSTRUCTIONS.md](BUILD_INSTRUCTIONS.md) y en las
[notas técnicas](documents/technical-notes.md).

## Gracias

- **[gpSP](https://github.com/HACKERCHANNEL/gpsp)**, de *Exophase*: el emulador de GBA
  original para PSP.
- **[gpSP Kai](https://github.com/uofw/gpsp)**, de *takka*.
- **[TempGBA](https://github.com/Nebuleon/TempGBA)**, de *Nebuleon*, *Normmatt* y
  *BassAceGold*, y **TempGBA4PSP-mod**.
- **[FrogGBA](https://github.com/tzubertowski/FrogGBA)**, de *tzubertowski*: los marcos,
  los juegos recientes y buena parte de la base de ToadGBA.
- **[BIOS de Cult-of-GBA](https://github.com/Cult-of-GBA/BIOS)**, de *DenSinH* y
  *fleroviux* (licencia MIT).
- **[u/austinswagger](https://www.reddit.com/user/austinswagger/)**, de Reddit, que avisó de que existía una BIOS de
  código abierto. Gracias a eso, ToadGBA funciona sin tener que buscar una.
- *Pokefan531* y *hunterk*, por los perfiles de color de los shaders de libretro (dominio
  público).
- **[mGBA](https://mgba.io)**, de *endrift*: la referencia para comprobar que los juegos
  se ven y suenan bien.

ToadGBA es software libre con licencia [GPL](LICENSE).

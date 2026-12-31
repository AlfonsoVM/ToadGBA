# ToadGBA v1.1

[Página en español](https://github.com/AlfonsoVM/ToadGBA/blob/master/README.es.md) · Abajo están las novedades en español.

## English

This is the biggest update of ToadGBA so far: a new menu, more speed, better picture and sound, and many games that failed now work.

> **Made with AI.** All the code changes in this version were written by Claude, the AI of Anthropic. AlfonsoVM chose what to do and tested it on a real PSP-3000. [Is it safe?](https://github.com/AlfonsoVM/ToadGBA/blob/master/README.md#is-it-safe-to-install) · [How it is made and checked](https://github.com/AlfonsoVM/ToadGBA/blob/master/README.md#made-with-ai).

### How to install

You need a PSP with custom firmware.

1. Download `ToadGBA-v1.1.zip`, below in *Assets*, and extract it.
2. Copy the `ToadGBA` folder to `/PSP/GAME/` on the memory card.
3. Put your games in `/PSP/GAME/ToadGBA/roms/`.

**Updating?** Replace only `EBOOT.PBP` and `ToadGBA.prx`. Your saved games, states and options are kept.

### The most important

- **New menu**, in English and Spanish. Every option explains what it does, and you see the game while you change the picture.
- **Box art** in the game list. Put a PNG with the name of the game in the `Imgs` folder, that is created for you.
- **Recent and favorite games**, each in its own tab of the game list. Change the tab with L and R, and mark your favorites with the triangle.
- **No BIOS needed.** A free one is included, and yours is still used if you have it. Thanks to [u/austinswagger](https://www.reddit.com/user/austinswagger/) for telling us that it existed.
- **More speed.** Most of the drawing and the translation of the games has been reworked. On a PSP-3000, Golden Sun and Bruce Lee run much better than before.
- **Checked with many games.** The beginning of many games was compared automatically with the mGBA emulator on a PC, and the differences that repeated were fixed. This does not guarantee that every game works from start to end.
- **Pokémon Unbound** (v2.1.1.1) works, tested at the request of [u/Vihaan_85](https://www.reddit.com/user/Vihaan_85/): it starts, saves, loads and plays its first battle well. It was tested on a PSP-3000 and on a PC emulator, but not the whole game.

### Picture

- The default size uses the whole height of the screen without stretching anything.
- Color profiles of the GBA, the GBA SP and the Game Boy Micro, and presets.
- New grid in three strengths, and a new Smooth filter.
- **Frame blending**, which copies the slow screen of the GBA. In Auto it turns on only if the game needs it.
- Each game can have its own picture settings.
- Screen light in ten steps.

### Speed and battery

- **Automatic CPU clock**, on by default: the PSP slows down when the game does not need all its speed. How much battery it saves has not been measured yet.
- Driver 2, Starsky & Hutch, Titeuf Mega Compet and Stuntman no longer crawl.

### Games

- **WarioWare: Twisted!** turns with the analog stick.
- **Boktai** has sunlight: SELECT + up / down, or in the menu.
- Many hacks and patched games that could not save now do, such as patched copies of Pokémon Emerald and Zelda.
- Fixed mosaic effects, transparent sprites, fades, windows and overlapping sprites.
- Fixed the classic sound channels, and clicks when the sound restarts.

### Saving

- Saved games that come from mGBA and VBA load well.
- **Automatic state** also works when you choose the game from the list, and no longer leaves a black screen in some games. **Open the last game** also works with games in subfolders.
- States made with another BIOS can be loaded.
- The options are saved when you close the menu, not only when you exit.

### When you update from v1.0.43

Replace `EBOOT.PBP` and `ToadGBA.prx`. Your saved games, states and options still work, but some things change:

- **Fast forward is now SELECT + △.** SELECT + R was used by some games.
- The CPU clock changes from 333 MHz to Auto. You can go back in *Speed*.
- The size and the filter are now the same for all the games. To give one its own, use *Picture → Settings for → This game*.
- To get the new recommended options, use *System → Default options*.

### Known problems

- v1.1 has been tested on a real PSP-3000. The other models have only been tested, in part, on a PC emulator.
- On a PSP-1000, a game inside a ZIP cannot be bigger than 8 MB. Use the `.gba`.
- Some games still have small drawing errors, and a few heavy ones do not always reach 60 FPS.

---

## Español

Es la mayor actualización de ToadGBA hasta ahora: un menú nuevo, más velocidad, mejor imagen y sonido, y muchos juegos que fallaban ya funcionan.

> **Hecho con IA.** Todos los cambios de código de esta versión los ha escrito Claude, la IA de Anthropic. AlfonsoVM ha elegido qué hacer y lo ha probado en una PSP-3000 real. [¿Es seguro?](https://github.com/AlfonsoVM/ToadGBA/blob/master/README.es.md#es-seguro-instalarlo) · [Cómo se hace y se comprueba](https://github.com/AlfonsoVM/ToadGBA/blob/master/README.es.md#hecho-con-ia).

### Cómo se instala

Necesitas una PSP con custom firmware.

1. Descarga `ToadGBA-v1.1.zip`, abajo en *Assets*, y descomprímelo.
2. Copia la carpeta `ToadGBA` en `/PSP/GAME/` de la tarjeta de memoria.
3. Pon tus juegos en `/PSP/GAME/ToadGBA/roms/`.

**¿Actualizas?** Sustituye solo `EBOOT.PBP` y `ToadGBA.prx`. Se conservan tus partidas, estados y opciones.

### Lo más importante

- **Menú nuevo**, en español e inglés. Cada opción explica lo que hace, y ves el juego mientras cambias la imagen.
- **Carátulas** en la lista de juegos. Pon un PNG con el nombre del juego en la carpeta `Imgs`, que se crea sola.
- **Juegos recientes y favoritos**, cada uno en su pestaña de la lista de juegos. Cambia de pestaña con L y R, y marca tus favoritos con el triángulo.
- **No hace falta la BIOS.** Se incluye una libre, y si tienes la tuya se sigue usando. Gracias a [u/austinswagger](https://www.reddit.com/user/austinswagger/) por avisar de que existía.
- **Más velocidad.** Se ha rehecho gran parte del dibujo y de la traducción de los juegos. En una PSP-3000, Golden Sun y Bruce Lee van mucho mejor que antes.
- **Comprobado con muchos juegos.** Se ha comparado automáticamente el principio de muchos juegos con el emulador mGBA en un PC, y se han corregido las diferencias que se repetían. No garantiza que todos funcionen enteros.
- **Pokémon Unbound** (v2.1.1.1) funciona, probado a petición de [u/Vihaan_85](https://www.reddit.com/user/Vihaan_85/): arranca, guarda, carga y juega bien su primer combate. Se ha probado en una PSP-3000 y en un emulador de PC, pero no el juego entero.

### Imagen

- El tamaño de fábrica ocupa toda la altura de la pantalla sin estirar nada.
- Perfiles de color de la GBA, la GBA SP y la Game Boy Micro, y ajustes rápidos.
- Rejilla nueva con tres intensidades, y un filtro nuevo, Suave.
- **Mezclar imágenes** (frame blending), que imita el retardo de la pantalla de la GBA. En Auto solo se activa si hace falta.
- Cada juego puede tener sus propios ajustes de imagen.
- Luz de la pantalla con diez niveles.

### Velocidad y batería

- **Reloj de la CPU automático**, activado de fábrica: la PSP baja la velocidad cuando al juego le sobra. Todavía no se ha medido cuánta batería ahorra.
- Driver 2, Starsky & Hutch, Titeuf Mega Compet y Stuntman ya no van a cámara lenta.

### Juegos

- **WarioWare: Twisted!** se gira con el stick.
- **Boktai** tiene luz del sol: SELECT + arriba / abajo, o en el menú.
- Muchos hacks y juegos parcheados que no podían guardar ya guardan, como las copias parcheadas de Pokémon Esmeralda y Zelda.
- Corregidos los efectos de mosaico, los sprites transparentes, los fundidos, las ventanas y los sprites que se solapan.
- Corregidos los canales de sonido clásicos y los chasquidos al volver el sonido.

### Guardado

- Las partidas que vienen de mGBA y VBA cargan bien.
- **Estado automático** también funciona al elegir el juego en la lista, y ya no deja la pantalla en negro en algunos juegos. **Abrir el último juego** también funciona con juegos en subcarpetas.
- Se pueden cargar estados hechos con otra BIOS.
- Las opciones se guardan al cerrar el menú, no solo al salir.

### Al actualizar desde la v1.0.43

Sustituye `EBOOT.PBP` y `ToadGBA.prx`. Tus partidas, estados y opciones siguen valiendo, pero cambian algunas cosas:

- **El avance rápido es ahora SELECT + △.** SELECT + R lo usaban algunos juegos.
- El reloj de la CPU pasa de 333 MHz a Auto. Se puede volver atrás en *Velocidad*.
- El tamaño y el filtro son ahora los mismos para todos los juegos. Para que uno tenga los suyos: *Imagen → Ajustes para → Este juego*.
- Para tener las opciones nuevas recomendadas, usa *Sistema → Opciones de fábrica*.

### Problemas conocidos

- La v1.1 se ha probado en una PSP-3000 real. Los demás modelos solo se han probado, en parte, en un emulador de PC.
- En una PSP-1000, un juego dentro de un ZIP no puede pasar de 8 MB. Usa el `.gba`.
- Algunos juegos tienen todavía pequeños fallos de dibujo, y unos pocos muy pesados no siempre llegan a 60 FPS.

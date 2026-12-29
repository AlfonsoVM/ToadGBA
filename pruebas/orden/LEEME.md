# Orden de las funciones

La caché de código de la PSP es de 16 KB y 2 vías. Dos trozos de código cuyas direcciones
se separan un múltiplo de 8 KB compiten por el mismo hueco. Si el juego, el dibujo y el
sonido chocan ahí, hay que releer el código de la RAM muchas veces por frame.

`source/orden.ld` dice al enlazador en qué orden colocar las funciones que más se usan para
que choquen lo menos posible. No cambia lo que hace el emulador, solo dónde queda cada
función. Es igual en todos los modelos de PSP y no depende de la dirección de carga.

## Cuándo rehacerlo

Cuando se cambien mucho las funciones de dibujo, `update_gba` o `mips_stub.S`. Si no se
rehace no se rompe nada: se pierde parte de la mejora.

## Cómo se hace

1. Compilar PPSSPP v2.0.2 (`PPSSPPHeadless`) con `ppsspp-cache.patch`. Añade al intérprete
   un modelo de las cachés y la grabación de trazas. Solo se activa con estas variables:
   - `CACHESIM=archivo`: simula las cachés, suma su coste al tiempo emulado y guarda los
     fallos por dirección. Con `CS_FULL=1`, la de código es ideal (sin choques).
   - `CT_F=archivo CT_A=ms CT_B=ms`: graba el código usado entre esos dos momentos.
2. Compilar ToadGBA con `make ENCRYPT=0` y grabar trazas de unos 60 ms, a ser posible de
   muchas escenas de juegos distintos, con `--cpu=interpreter`.
3. `./preparar.sh` (en la carpeta `source`, después de compilar) crea `funciones.txt` y
   `propias.txt`.
4. `g++ -O3 -o ordenar ordenar.cpp && ./ordenar 280000 24000 1 *.traza > orden.ld`

Las trazas solo tienen direcciones del emulador, nada de los juegos, pero no hace falta
subirlas.

El modelo es una aproximación (una lectura de RAM cuesta 57 ciclos, medido en una PSP-3000).
Sirve para comparar versiones entre sí, no para saber los FPS de la consola.

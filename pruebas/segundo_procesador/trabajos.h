#ifndef TRABAJOS_H
#define TRABAJOS_H
#include <psptypes.h>

// Entradas y salidas de los trabajos. Las mismas funciones corren en los dos
// procesadores, asi que no pueden llamar al sistema ni escribir variables globales.

#define TAM_VRAM   (96 * 1024)
#define TAM_MEM    (288 * 1024)
#define MUESTRAS   735

typedef struct
{
  u16 x[3], y[3];
  u32 semilla;
} PARAMS;

u32 trabajo_calculo(u32 vueltas);
void trabajo_dibujo(u16 *salida, const u8 *vram, const u16 *paleta, const PARAMS *p, u32 y0, u32 y1);
void trabajo_sonido(s16 *salida, const s8 *ondas, u32 fase);
u32 trabajo_juego(u8 *mem, u32 vueltas);
#endif

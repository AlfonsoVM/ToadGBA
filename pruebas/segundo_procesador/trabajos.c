// Trabajos parecidos a los de un emulador de GBA
#include "trabajos.h"

u32 trabajo_calculo(u32 vueltas)
{
  u32 a = 0x12345678, b = 0x9E3779B9, i;

  for (i = 0; i < vueltas; i++)
  {
    a ^= a << 13;
    a ^= a >> 17;
    a ^= a << 5;
    b += a * 33 + i;
  }

  return a ^ b;
}

// Tres fondos de tiles de 16 colores con transparencia y mezcla, como una pantalla normal
void trabajo_dibujo(u16 *salida, const u8 *vram, const u16 *paleta, const PARAMS *p, u32 y0, u32 y1)
{
  u32 y, c;

  for (y = y0; y < y1; y++)
  {
    u16 *linea = salida + y * 256;

    for (c = 0; c < 3; c++)
    {
      const u32 fy = (y + p->y[c]) & 255;
      const u16 *mapa = (const u16 *)(vram + 0xC000 + c * 0x800) + (fy >> 3) * 32;
      u32 fx = p->x[c] & 255;
      u32 x = 0;

      while (x < 240)
      {
        const u32 t = mapa[fx >> 3];
        const u32 fila = (t & 0x800) ? (7 - (fy & 7)) : (fy & 7);
        const u32 puntos = *(const u32 *)(vram + (t & 0x3FF) * 32 + fila * 4);
        const u16 *pal = paleta + (t >> 12) * 16;
        u32 i = fx & 7;

        for (; i < 8 && x < 240; i++, x++, fx++)
        {
          const u32 n = (puntos >> (((t & 0x400) ? (7 - i) : i) * 4)) & 15;

          if (c == 0)
            linea[x] = pal[n];
          else if (n != 0)
            linea[x] = (c == 2) ? (((linea[x] & 0x7BDE) >> 1) + ((pal[n] & 0x7BDE) >> 1)) : pal[n];
        }

        fx &= 255;
      }
    }
  }
}

// Ocho canales mezclados, de 1/60 de segundo
void trabajo_sonido(s16 *salida, const s8 *ondas, u32 fase)
{
  u32 i, c;

  for (i = 0; i < MUESTRAS; i++)
  {
    s32 izq = 0, der = 0;

    for (c = 0; c < 8; c++)
    {
      const u32 pos = (fase + i) * (700 + c * 311);
      const s32 a = ondas[((pos >> 10) + c * 512) & 4095], b = ondas[(((pos >> 10) + 1) + c * 512) & 4095];
      const s32 m = a * 1024 + (b - a) * (s32)(pos & 1023);

      izq += (m * (s32)(4 + c)) >> 8;
      der += (m * (s32)(12 - c)) >> 8;
    }

    if (izq > 32767) izq = 32767; else if (izq < -32768) izq = -32768;
    if (der > 32767) der = 32767; else if (der < -32768) der = -32768;
    salida[i * 2] = izq;
    salida[i * 2 + 1] = der;
  }
}

// Hace de juego: cuentas y accesos sueltos a la memoria de la GBA
u32 trabajo_juego(u8 *mem, u32 vueltas)
{
  u32 r = 0xACE1, s = 0, i;

  for (i = 0; i < vueltas; i++)
  {
    u32 dir;
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    // casi todo en 32 KB, como la IWRAM, y el resto en los 256 KB de EWRAM
    dir = ((r & 7) != 0) ? ((r >> 8) & 0x7FFC) : (0x8000 + ((r >> 8) & 0x3FFFC));
    s += *(u32 *)(mem + dir);
    if ((r & 3) == 0)
      *(u32 *)(mem + dir) = s ^ i;
    s = (s << 3) | (s >> 29);
  }

  return s;
}

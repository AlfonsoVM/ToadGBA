// Prueba del segundo procesador de la PSP (Media Engine) para ToadGBA.
// El arranque es de psp-media-engine-custom-core, de mcidclan (m-c/d), con licencia
// MIT: esta en me-core/ sin cambios.
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <psppower.h>
#include <pspiofilemgr.h>
#include <pspsuspend.h>
#include <kubridge.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <malloc.h>
#include "me-core/me-core.h"
#include "trabajos.h"

PSP_MODULE_INFO("ToadGBA_ME", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

#define PROGRAMA "b1"
#define ARCHIVO "resultado.txt"
#define SIN_CACHE(p) ((void *)((u32)(p) | 0x40000000))

// ------------------------------------------------------------------ buzon
enum { T_NADA, T_CALCULO, T_DIBUJO, T_SONIDO, T_JUEGO };

typedef struct
{
  volatile u32 pedido, hecho, vivo, arranques;
  volatile u32 tipo, resultado, ciclos, id;
  u32 arg[8];
  PARAMS par;
} __attribute__((aligned(64))) BUZON;     // ocupa lineas de cache enteras

static BUZON __attribute__((aligned(64))) buzon_[1];
#define B ((BUZON *)SIN_CACHE(buzon_))

static u8  __attribute__((aligned(64))) vram[TAM_VRAM];
static u16 __attribute__((aligned(64))) paleta[256];
static s8  __attribute__((aligned(64))) ondas[4096];
static u8  __attribute__((aligned(64))) mem_juego[TAM_MEM];
static u16 __attribute__((aligned(64))) pant_a[256 * 160];
static u16 __attribute__((aligned(64))) pant_b[256 * 160];
static s16 __attribute__((aligned(64))) son_a[1536];
static s16 __attribute__((aligned(64))) son_b[1536];
static u8  __attribute__((aligned(64))) mem_me[TAM_MEM];

static int simulado;      // en un emulador de PSP no hay segundo procesador: se usa un hilo

static u32 haz(BUZON *b)
{
  switch (b->tipo)
  {
    case T_CALCULO:
      return trabajo_calculo(b->arg[0]);
    case T_DIBUJO:
    {
      const PARAMS p = b->par;
      trabajo_dibujo((u16 *)b->arg[0], (const u8 *)b->arg[1], (const u16 *)b->arg[2], &p, b->arg[3], b->arg[4]);
      return 1;
    }
    case T_SONIDO:
      trabajo_sonido((s16 *)b->arg[0], (const s8 *)b->arg[1], b->arg[2]);
      return 1;
    case T_JUEGO:
      return trabajo_juego((u8 *)b->arg[0], b->arg[1]);
  }

  return 0;
}

static inline u32 cuenta_me(void)
{
  u32 c;
  asm volatile("mfc0 %0, $9\n" : "=r"(c));
  return c;
}

// Lo que corre en el segundo procesador. No puede llamar al sistema.
__attribute__((noinline, aligned(64))) void meLibOnProcess(void)
{
  BUZON *b = B;

  meLibIcacheInvalidateAll();
  meLibDcacheWritebackInvalidateAll();
  b->id = meLibGetCpuId();
  b->hecho = b->pedido;
  b->arranques++;
  meLibSync();

  for (;;)
  {
    const u32 n = b->pedido;

    if (n != b->hecho)
    {
      u32 t;
      meLibDcacheWritebackInvalidateAll();
      t = cuenta_me();
      b->resultado = haz(b);
      b->ciclos = cuenta_me() - t;
      meLibDcacheWritebackInvalidateAll();
      meLibSync();
      b->hecho = n;
      meLibSync();
    }
    else
    {
      u32 i;
      b->vivo++;
      for (i = 0; i < 40; i++)
        asm volatile("nop; nop; nop; nop");
    }
  }
}

static int hilo_simulado(SceSize a, void *b_)
{
  BUZON *b = B;
  b->arranques++;
  for (;;)
  {
    const u32 n = b->pedido;
    if (n != b->hecho) { b->resultado = haz(b); b->hecho = n; }
    else { b->vivo++; sceKernelDelayThread(50); }
  }
  return 0;
}

// ------------------------------------------------------------------ suspender
static volatile int dormido, despierto;

__attribute__((noinline, aligned(4))) void meLibOnSleep(void)
{
  HW_SYS_RESET_ENABLE = SC_HW_RESET;
  meLibSync();
  dormido++;
}

__attribute__((noinline, aligned(4))) void meLibOnWake(void)
{
  HW_SYS_RESET_ENABLE = SC_HW_RESET;
  HW_SYS_RESET_ENABLE = 0;
  meLibSync();
  despierto++;
}

static __attribute__((noinline, aligned(4))) int evento(int id)
{
  static int ultimo = 0;

  if (id == 0x402 && ultimo != 0x402) { meLibOnSleep(); ultimo = id; }
  else if (id == 0x10005 && ultimo != 0x10005) { meLibOnWake(); ultimo = id; }

  return 0;
}

// ------------------------------------------------------------------ pantalla y archivo
static void di(const char *f, ...)
{
  char s[256];
  va_list a;
  SceUID fd;

  va_start(a, f);
  vsnprintf(s, sizeof(s), f, a);
  va_end(a);
  pspDebugScreenPrintf("%s", s);

  // Se abre y se cierra cada vez, para que quede escrito aunque la PSP se cuelgue
  fd = sceIoOpen(ARCHIVO, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
  if (fd >= 0)
  {
    sceIoWrite(fd, s, strlen(s));
    sceIoClose(fd);
  }
}

static u32 us(void) { return sceKernelGetSystemTimeLow(); }

// ------------------------------------------------------------------ pedir trabajos
static void pide(u32 tipo)
{
  B->tipo = tipo;
  meLibSync();
  B->pedido = B->pedido + 1;
  meLibSync();
}

static int espera(u32 limite)
{
  const u32 t = us();

  while (B->hecho != B->pedido)
  {
    if (us() - t > limite)
      return -1;
    if (simulado)
      sceKernelDelayThread(50);
  }

  return 0;
}

static void pide_dibujo(u16 *out, const PARAMS *p, u32 y0, u32 y1)
{
  B->par = *p;
  B->arg[0] = (u32)out; B->arg[1] = (u32)vram; B->arg[2] = (u32)paleta; B->arg[3] = y0; B->arg[4] = y1;
  pide(T_DIBUJO);
}

// Espera activa y con las interrupciones puestas: cada medida se repite y se queda la menor
#define MIDE(var, veces, codigo) { u32 k_; var = 0xFFFFFFFF; for (k_ = 0; k_ < (veces); k_++) { \
  const u32 t_ = us(); codigo; { const u32 d_ = us() - t_; if (d_ < var) var = d_; } } }

static void prepara(void)
{
  u32 i, r = 77;
#define AZAR (r ^= r << 13, r ^= r >> 17, r ^= r << 5, r)
  for (i = 0; i < TAM_VRAM; i++) vram[i] = AZAR;
  for (i = 0; i < 0xC000; i += 4) if ((AZAR & 3) == 0) *(u32 *)(vram + i) = 0;
  for (i = 0; i < 256; i++) paleta[i] = AZAR & 0x7FFF;
  for (i = 0; i < 4096; i++) ondas[i] = AZAR;
  for (i = 0; i < TAM_MEM; i++) mem_juego[i] = mem_me[i] = AZAR;
  memset(buzon_, 0, sizeof(buzon_));
  sceKernelDcacheWritebackInvalidateAll();
}

static void nuevos(PARAMS *p, u32 n)
{
  u32 i;
  for (i = 0; i < 3; i++) { p->x[i] = n * (i + 1); p->y[i] = n * (3 - i) / 2; }
  p->semilla = n;
}

static int distintas(const void *a, const void *b, u32 n)
{
  sceKernelDcacheInvalidateRange((void *)b, (n + 63) & ~63);
  return memcmp(a, b, n) != 0;
}

// ------------------------------------------------------------------ arranque
static int lee_testigo(void) { return hw(0x88300018); }

static int arranca(void)
{
  int r, modelo = kuKernelGetModel();

  di("Modelo: PSP %02dg  Firmware: %08x  Programa %s\n", modelo + 1, sceKernelDevkitVersion(), PROGRAMA);

  // PPSSPP contesta a esto; una PSP no
  if (sceIoDevctl("kemulator:", 0x00000003, NULL, 0, NULL, 0) == 0)
  {
    SceUID h;
    simulado = 1;
    di("AVISO: esto es PPSSPP. Simulado con un hilo: los tiempos no valen.\n");
    h = sceKernelCreateThread("me", hilo_simulado, 0x30, 0x4000, 0, NULL);
    sceKernelStartThread(h, 0, NULL);
    sceKernelDelayThread(100000);
    return 0;
  }

  di("1/8 Cargar el ayudante... ");
  r = meLibLoadPrx();
  if (r < 0) { di("FALLO %d\n", r); return -1; }
  di("bien\n");

  di("2/8 Preparar la suspension... ");
  r = kinit((void *)evento);
  if (r < 0) { di("FALLO %d\n", r); return -1; }
  di("bien\n");

  di("3/8 Leer la version del segundo procesador... ");
  r = kcall(lee_testigo, 0);
  di("%08x\n", r);

  di("4/8 Arrancarlo... ");
  sceKernelDcacheWritebackInvalidateAll();
  kcall((FCall)meLibReset, 0);

  for (r = 0; r < 100 && B->arranques == 0; r++)
    sceKernelDelayThread(10000);

  if (B->arranques == 0) { di("NO RESPONDE\n"); return -1; }
  di("en marcha (procesador %lu, %d ms)\n", B->id, r * 10);
  return 0;
}

// ------------------------------------------------------------------ pruebas
static int prueba_basica(void)
{
  u32 t, i, a, sum = 0, peor = 0;

  di("5/8 Ida y vuelta de un trabajo vacio: ");
  for (i = 0; i < 1000; i++)
  {
    t = us(); pide(T_NADA);
    if (espera(1000000) < 0) { di("NO CONTESTA en el %lu\n", i); return -1; }
    t = us() - t; sum += t; if (t > peor) peor = t;
  }
  di("media %lu.%02lu us, peor %lu us\n", sum / 1000, (sum / 10) % 100, peor);

  for (i = 0; i < 2; i++)
  {
    const int mhz = i ? 222 : 333;
    u32 main_us, me_us, x = 0, y = 0;
    scePowerSetClockFrequency(mhz, mhz, mhz / 2);
    MIDE(main_us, 5, x = trabajo_calculo(200000));
    MIDE(me_us, 5, { B->arg[0] = 200000; pide(T_CALCULO); espera(2000000); y = B->resultado; });
    a = B->ciclos;
    di("    Calculo a %d MHz: principal %lu us, segundo %lu us (%lu) %s\n", mhz, main_us, me_us, a, x == y ? "igual" : "DISTINTO");
  }
  scePowerSetClockFrequency(333, 333, 166);
  return 0;
}

static void prueba_trabajos(void)
{
  PARAMS p;
  u32 m, s, j0, j1, serie, par, vacia, n, vueltas, esp = 0;

  nuevos(&p, 37);
  di("6/8 Trabajos de emulador (333 MHz), en us:\n");

  MIDE(vacia, 20, { trabajo_juego(mem_juego, 2000); { const u32 q = us(); sceKernelDcacheWritebackAll(); esp = us() - q; } });
  di("    Vaciar la cache del principal: %lu\n", esp);

  MIDE(m, 8, trabajo_dibujo(pant_a, vram, paleta, &p, 0, 160));
  sceKernelDcacheWritebackInvalidateAll();
  MIDE(s, 8, { pide_dibujo(pant_b, &p, 0, 160); espera(1000000); });
  di("    Dibujar: principal %lu, segundo %lu  %s\n", m, s, distintas(pant_a, pant_b, sizeof(pant_a)) ? "DISTINTO" : "igual");

  MIDE(m, 8, trabajo_sonido(son_a, ondas, 1234));
  sceKernelDcacheWritebackInvalidateAll();
  MIDE(s, 8, { B->arg[0] = (u32)son_b; B->arg[1] = (u32)ondas; B->arg[2] = 1234; pide(T_SONIDO); espera(1000000); });
  di("    Sonido:  principal %lu, segundo %lu  %s\n", m, s, distintas(son_a, son_b, MUESTRAS * 4) ? "DISTINTO" : "igual");

  vueltas = 60000;
  sceKernelDcacheWritebackInvalidateAll();
  MIDE(j0, 8, trabajo_juego(mem_juego, vueltas));
  MIDE(s, 8, { B->arg[0] = (u32)mem_me; B->arg[1] = vueltas; pide(T_JUEGO); espera(1000000); });
  di("    Juego:   principal %lu, segundo %lu\n", j0, s);

  // El juego en el principal mientras el otro lee y escribe memoria sin parar
  MIDE(j1, 8, { B->arg[0] = (u32)mem_me; B->arg[1] = vueltas * 3; pide(T_JUEGO); { const u32 q = us(); trabajo_juego(mem_juego, vueltas); n = us() - q; } espera(3000000); if (k_ == 0 || n < esp) esp = n; });
  di("    Juego con el segundo usando la memoria: %lu\n", esp);

  MIDE(serie, 8, { trabajo_juego(mem_juego, vueltas); trabajo_dibujo(pant_a, vram, paleta, &p, 0, 160); });
  MIDE(par, 8, { sceKernelDcacheWritebackAll(); pide_dibujo(pant_b, &p, 0, 160); trabajo_juego(mem_juego, vueltas); espera(1000000); });
  di("    Juego + dibujar: uno solo %lu, repartido %lu  -> ahorra %ld%%\n", serie, par, 100 - (long)(par * 100 / serie));
}

static int prueba_larga(void)
{
  PARAMS p;
  u32 i, mal = 0, peor = 0;
  const u32 t0 = us();
  const int y = pspDebugScreenGetY();

  di("7/8 Un minuto repartiendo el trabajo y comprobando cada imagen...\n");
  for (i = 0; us() - t0 < 60000000; i++)
  {
    u32 t, k;
    nuevos(&p, i);
    // El juego cambia graficos en cada imagen
    for (k = 0; k < 2048; k += 4) *(u32 *)(vram + ((i * 2048 + k) % 0xC000)) ^= i * 0x01010101 + k;
    paleta[i & 255] = i & 0x7FFF;
    t = us();
    sceKernelDcacheWritebackAll();
    pide_dibujo(pant_b, &p, 0, 160);
    trabajo_juego(mem_juego, 20000);
    if (espera(1000000) < 0) { di("    SE HA PARADO en la imagen %lu\n", i); return -1; }
    t = us() - t; if (t > peor) peor = t;
    trabajo_dibujo(pant_a, vram, paleta, &p, 0, 160);
    if (distintas(pant_a, pant_b, sizeof(pant_a))) mal++;
    if ((i & 63) == 0)
    {
      pspDebugScreenSetXY(0, y + 1);
      pspDebugScreenPrintf("    %2lu s, %lu imagenes, %lu distintas  ", (us() - t0) / 1000000, i, mal);
      sceKernelDelayThread(1);
    }
  }
  pspDebugScreenSetXY(0, y + 1);
  di("    %lu imagenes, %lu distintas, la mas lenta %lu us\n", i, mal, peor);
  return 0;
}

static void prueba_dormir(void)
{
  SceCtrlData c;
  const u32 antes = B->arranques;
  int ok;

  di("8/8 Suspender. Los resultados ya estan guardados.\n");
  pspDebugScreenPrintf("\n  Sube el interruptor de encendido un momento para suspender,\n  espera 5 segundos y vuelve a subirlo para encender.\n  Si no quieres hacerlo, pulsa O para salir.\n\n");
  do
  {
    sceCtrlReadBufferPositive(&c, 1);
    if (c.Buttons & PSP_CTRL_CIRCLE) { di("    No se ha hecho\n"); return; }
    sceKernelDelayThread(10000);
  } while (despierto == 0);

  sceKernelDelayThread(1500000);
  di("    Ha vuelto (dormir %d, despertar %d, arranques %lu -> %lu). ", dormido, despierto, antes, B->arranques);
  pide(T_NADA);
  ok = espera(1000000);
  di("%s\n", ok < 0 ? "El segundo NO CONTESTA" : "El segundo contesta bien");
}

int main(void)
{
  SceCtrlData c;
  int r;

  pspDebugScreenInit();
  sceCtrlSetSamplingCycle(0);
  sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
  pspDebugScreenPrintf("ToadGBA - prueba del segundo procesador (%s)\n\n"
   "No toca tus juegos, tus partidas ni la memoria interna.\n"
   "Dura algo mas de un minuto. Si se cuelga, manten el\n"
   "interruptor de encendido 10 segundos para apagar.\n\n"
   "X: empezar     O: salir\n\n", PROGRAMA);

  do { sceCtrlReadBufferPositive(&c, 1); sceKernelDelayThread(10000); } while (!(c.Buttons & (PSP_CTRL_CROSS | PSP_CTRL_CIRCLE)));
  if (c.Buttons & PSP_CTRL_CIRCLE) { sceKernelExitGame(); return 0; }

  pspDebugScreenClear();
  sceIoRemove(ARCHIVO);
  scePowerSetClockFrequency(333, 333, 166);
  prepara();

  r = arranca();
  if (r == 0) r = prueba_basica();
  if (r == 0) { prueba_trabajos(); r = prueba_larga(); }
  if (r == 0 && !simulado) prueba_dormir();

  di("%s\n", r == 0 ? "TERMINADO" : "TERMINADO CON FALLOS");
  pspDebugScreenPrintf("\nGuardado en " ARCHIVO ", en la carpeta del programa.\nPulsa O para salir.");
  do { sceCtrlReadBufferPositive(&c, 1); sceKernelDelayThread(10000); } while (c.Buttons & PSP_CTRL_CIRCLE);
  do { sceCtrlReadBufferPositive(&c, 1); sceKernelDelayThread(10000); } while (!(c.Buttons & PSP_CTRL_CIRCLE));
  sceKernelExitGame();
  return 0;
}

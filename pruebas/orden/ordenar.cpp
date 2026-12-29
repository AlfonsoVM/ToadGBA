// Busca un orden de las funciones que reduzca los fallos de la cache de codigo de la
// PSP (16 KB, 2 vias, lineas de 64 bytes). Ver LEEME.md.
//
// Uso: ordenar <accesos por traza> <iteraciones> <semilla> <trazas...>
// Lee funciones.txt (direccion y tamano en hexadecimal, nombre) y propias.txt (nombre y
// objeto). Escribe en la salida el orden para source/orden.ld.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

typedef unsigned u32;

const u32 BASE = 0x08804000;            // direccion de carga en PPSSPP
const u32 LINEA = 64;
const char *ENSAMBLADOR = "mips_update_gba";  // primera rutina de mips_stub.S

struct Funcion { u32 inicio, tam; std::string nombre; };
struct Traza { std::vector<u32> funcion, desplazamiento; };

std::vector<Funcion> funciones;
std::vector<Traza> trazas;

long simular(const std::vector<u32> &base)
{
  static u32 linea[128][2];
  static unsigned char antigua[128];
  long fallos = 0;

  for (const Traza &t : trazas)
  {
    memset(linea, 0, sizeof(linea));
    memset(antigua, 0, sizeof(antigua));

    for (size_t i = 0; i < t.funcion.size(); i++)
    {
      u32 l = (base[t.funcion[i]] + t.desplazamiento[i]) / LINEA;
      u32 c = l % 128;

      if (linea[c][0] == l)
        antigua[c] = 1;
      else if (linea[c][1] == l)
        antigua[c] = 0;
      else
      {
        int v = antigua[c];
        linea[c][v] = l;
        antigua[c] = v ^ 1;
        fallos++;
      }
    }
  }

  return fallos;
}

int main(int argc, char **argv)
{
  if (argc < 5)
  {
    fprintf(stderr, "Uso: ordenar <accesos> <iteraciones> <semilla> <trazas...>\n");
    return 1;
  }

  size_t accesos = atol(argv[1]);
  long iteraciones = atol(argv[2]);
  srand(atoi(argv[3]));

  char nombre[512], objeto[128];
  u32 inicio, tam;
  std::map<std::string, std::string> propias;
  FILE *f = fopen("propias.txt", "r");
  while (f && fscanf(f, "%500s %100s", nombre, objeto) == 2)
    propias[nombre] = objeto;
  if (f) fclose(f);

  // La 0 es para lo que no se mueve: codigo traducido y bibliotecas
  funciones.push_back({ 0, 0, "" });
  f = fopen("funciones.txt", "r");
  while (f && fscanf(f, "%x %x %500s", &inicio, &tam, nombre) == 3)
  {
    if (propias.count(nombre) != 0 && tam != 0 && funciones.back().inicio != inicio + BASE)
      funciones.push_back({ inicio + BASE, tam, nombre });
  }
  if (f) fclose(f);

  std::vector<long> usos(funciones.size());
  std::vector<u32> datos(accesos);

  for (int i = 4; i < argc; i++)
  {
    Traza t;
    f = fopen(argv[i], "rb");
    if (!f) { perror(argv[i]); return 1; }
    size_t n = fread(datos.data(), 4, accesos, f);
    fclose(f);

    for (size_t j = 0; j < n; j++)
    {
      u32 p = datos[j] << 5;  // las trazas van en bloques de 32 bytes
      size_t k = std::upper_bound(funciones.begin(), funciones.end(), p + 31,
        [](u32 a, const Funcion &x) { return a < x.inicio; }) - funciones.begin() - 1;
      if (k != 0 && p >= funciones[k].inicio + funciones[k].tam)
        k = 0;
      t.funcion.push_back(k);
      t.desplazamiento.push_back(p > funciones[k].inicio ? p - funciones[k].inicio : 0);
      usos[k]++;
    }
    trazas.push_back(t);
  }

  std::vector<u32> actual;
  for (const Funcion &x : funciones) actual.push_back(x.inicio);
  long antes = simular(actual);

  std::vector<u32> orden;
  for (size_t i = 1; i < funciones.size(); i++)
    if (usos[i] > 0) orden.push_back(i);
  if (orden.empty()) { fprintf(stderr, "Ninguna funcion en las trazas\n"); return 1; }

  // Primero las que mas se usan para lo que ocupan
  std::sort(orden.begin(), orden.end(), [&](u32 a, u32 b) {
    return (double)usos[a] / (funciones[a].tam + LINEA) > (double)usos[b] / (funciones[b].tam + LINEA); });
  std::vector<u32> hueco(orden.size(), 0);

  auto colocar = [&](const std::vector<u32> &o, const std::vector<u32> &h) {
    std::vector<u32> b = actual;
    u32 p = BASE;
    for (size_t i = 0; i < o.size(); i++)
    {
      p = (p + LINEA - 1) / LINEA * LINEA + (h[i] * LINEA);
      b[o[i]] = p;
      p += funciones[o[i]].tam;
    }
    return b;
  };

  // Cambios al azar: intercambiar dos, mover una o cambiar el hueco que lleva delante
  long mejor = simular(colocar(orden, hueco));
  for (long k = 0; k < iteraciones; k++)
  {
    std::vector<u32> o = orden, h = hueco;
    size_t i = rand() % o.size(), j = rand() % o.size();
    if (rand() % 2) i = rand() % std::min<size_t>(o.size(), 30);

    switch (rand() % 3)
    {
      case 0: std::swap(o[i], o[j]); break;
      case 1: { u32 x = o[i]; o.erase(o.begin() + i); o.insert(o.begin() + j, x); break; }
      default: h[i] = (rand() % 5 == 0) ? 0 : rand() % 16;
    }

    long fallos = simular(colocar(o, h));
    if (fallos < mejor) { mejor = fallos; orden = o; hueco = h; }
  }

  fprintf(stderr, "Fallos: %ld -> %ld (%.0f%%)\n", antes, mejor, 100.0 * mejor / antes - 100);

  printf("/* Orden de las funciones que mas se usan, para que no choquen en la cache de codigo.\n"
         "   Lo calcula pruebas/orden/ordenar.cpp, no lo cambies a mano. Si una funcion cambia\n"
         "   o desaparece, el juego funciona igual, solo se pierde parte de la mejora. */\n\n.text : {\n");
  for (size_t i = 0; i < orden.size(); i++)
  {
    const std::string &n = funciones[orden[i]].nombre;
    printf("  . = ALIGN(%u);", LINEA);
    if (hueco[i] != 0) printf(" . = . + %u;", hueco[i] * LINEA);
    if (n == ENSAMBLADOR) printf(" *mips_stub.o(.text)\n");
    else printf(" *%s.o(.text.%s)\n", propias[n].c_str(), n.c_str());
  }
  printf("}\n");
  return 0;
}

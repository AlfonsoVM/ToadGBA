// Busca un orden de las variables de .bss que reduzca los fallos de la cache de datos de
// la PSP (16 KB, 2 vias, lineas de 64 bytes). Ver LEEME.md.
//
// Uso: ordenar_datos <accesos por traza> <iteraciones> <semilla> <trazas...>
// Lee variables.txt (direccion, tamano y tipo de nm, nombre) y propias_datos.txt (nombre y
// objeto). Escribe en la salida el orden para source/orden.ld.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

typedef unsigned u32;

const u32 BASE = 0x08804000;  // direccion de carga en PPSSPP
const u32 LINEA = 64;
const u32 VIA = 8192;
const u32 HUECO_MAXIMO = 32768 / LINEA;  // memoria que se puede perder en huecos

struct Variable { u32 inicio, tam; std::string nombre; };
struct Traza { std::vector<u32> variable, desplazamiento; };

std::vector<Variable> variables;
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

    for (size_t i = 0; i < t.variable.size(); i++)
    {
      u32 l = (base[t.variable[i]] + t.desplazamiento[i]) / LINEA;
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

// Las variables pequenas van seguidas; desde 64 bytes, cada una empieza una linea
u32 alinear(u32 tam)
{
  return (tam >= LINEA) ? LINEA : (tam >= 16) ? 16 : 8;
}

int main(int argc, char **argv)
{
  if (argc < 5)
  {
    fprintf(stderr, "Uso: ordenar_datos <accesos> <iteraciones> <semilla> <trazas...>\n");
    return 1;
  }

  size_t accesos = atol(argv[1]);
  long iteraciones = atol(argv[2]);
  srand(atoi(argv[3]));

  char nombre[512], objeto[128], tipo;
  u32 inicio, tam;
  std::map<std::string, std::string> propias;
  FILE *f = fopen("propias_datos.txt", "r");
  while (f && fscanf(f, "%500s %100s", nombre, objeto) == 2)
    propias[nombre] = objeto;
  if (f) fclose(f);

  // La 0 es para lo que no se mueve: pila, VRAM de la PSP, tablas y bibliotecas
  variables.push_back({ 0, 0, "" });
  f = fopen("variables.txt", "r");
  while (f && fscanf(f, "%x %x %c %500s", &inicio, &tam, &tipo, nombre) == 4)
  {
    if (propias.count(nombre) != 0 && variables.back().inicio != inicio + BASE)
      variables.push_back({ inicio + BASE, tam, nombre });
  }
  if (f) fclose(f);

  std::vector<long> usos(variables.size());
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
      u32 p = datos[j] << 2;  // las trazas de datos van en palabras
      size_t k = std::upper_bound(variables.begin(), variables.end(), p + 3,
        [](u32 a, const Variable &x) { return a < x.inicio; }) - variables.begin() - 1;
      if (k != 0 && p >= variables[k].inicio + variables[k].tam)
        k = 0;
      t.variable.push_back(k);
      t.desplazamiento.push_back(p > variables[k].inicio ? p - variables[k].inicio : 0);
      usos[k]++;
    }
    trazas.push_back(t);
  }

  std::vector<u32> actual;
  for (const Variable &x : variables) actual.push_back(x.inicio);
  long antes = simular(actual);

  // Primero las pequenas, por uso; despues las grandes
  std::vector<u32> orden;
  for (size_t i = 1; i < variables.size(); i++)
    if (usos[i] > 0) orden.push_back(i);
  if (orden.empty()) { fprintf(stderr, "Ninguna variable en las trazas\n"); return 1; }
  std::sort(orden.begin(), orden.end(), [&](u32 a, u32 b) {
    bool ga = variables[a].tam > 4096, gb = variables[b].tam > 4096;
    return (ga != gb) ? gb : usos[a] > usos[b]; });
  std::vector<u32> hueco(orden.size(), 0);

  u32 principio = (variables[1].inicio + VIA - 1) / VIA * VIA;
  auto colocar = [&](const std::vector<u32> &o, const std::vector<u32> &h) {
    std::vector<u32> b = actual;
    u32 p = principio;
    for (size_t i = 0; i < o.size(); i++)
    {
      u32 a = alinear(variables[o[i]].tam);
      p = (p + a - 1) / a * a + (h[i] * LINEA);
      b[o[i]] = p;
      p += variables[o[i]].tam;
    }
    return b;
  };

  long mejor = simular(colocar(orden, hueco));
  fprintf(stderr, "Fallos: %ld, orden inicial %ld\n", antes, mejor);

  for (long k = 0; k < iteraciones; k++)
  {
    std::vector<u32> o = orden, h = hueco;
    size_t i = rand() % o.size(), j = rand() % o.size();

    switch (rand() % 3)
    {
      case 0: std::swap(o[i], o[j]); break;
      case 1: { u32 x = o[i]; o.erase(o.begin() + i); o.insert(o.begin() + j, x); break; }
      default: h[i] = (rand() % 4 == 0) ? 0 : rand() % ((variables[o[i]].tam > 4096) ? 128 : 8);
    }

    u32 total = 0;
    for (u32 x : h) total += x;
    if (total > HUECO_MAXIMO) continue;

    long fallos = simular(colocar(o, h));
    if (fallos < mejor) { mejor = fallos; orden = o; hueco = h; }
  }

  fprintf(stderr, "Fallos: %ld -> %ld (%.0f%%)\n", antes, mejor, 100.0 * mejor / antes - 100);

  printf("\n/* Lo mismo con las variables y la cache de datos (ordenar_datos.cpp) */\n\n.bss : {\n  . = ALIGN(%u);\n", VIA);
  for (size_t i = 0; i < orden.size(); i++)
  {
    const Variable &x = variables[orden[i]];
    printf("  . = ALIGN(%u);", alinear(x.tam));
    if (hueco[i] != 0) printf(" . = . + %u;", hueco[i] * LINEA);
    printf(" *%s.o(.bss.%s)\n", propias[x.nombre].c_str(), x.nombre.c_str());
  }
  printf("}\n");
  return 0;
}

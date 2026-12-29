#!/bin/sh
# Lista las funciones de ToadGBA.elf y el objeto de cada una, para ordenar.cpp.
# Se ejecuta en la carpeta source, después de compilar.
set -e

psp-nm -nS ToadGBA.elf | awk 'NF == 4 && tolower($3) == "t" { print $1, $2, $4 }' > funciones.txt

for o in main video cpu memory sound input cheats volatile_mem; do
  psp-nm $o.o | awk -v o=$o 'tolower($2) == "t" { print $3, o }'
done > propias.txt

# Las rutinas en ensamblador van todas juntas, desde la primera
tam=$(psp-size mips_stub.o | awk 'NR == 2 { printf "%x", $1 }')
psp-nm ToadGBA.elf | awk -v t="$tam" '$3 == "mips_update_gba" { print $1, t, $3 }' >> funciones.txt
echo "mips_update_gba mips_stub" >> propias.txt
sort -o funciones.txt funciones.txt

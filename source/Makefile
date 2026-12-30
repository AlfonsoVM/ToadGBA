# -x assembler-with-cpp
# gpSP makefile
# Gilead Kutnick - Exophase


# Global definitions

PSPSDK = ${shell psp-config --pspsdk-path}
PREFIX = ${shell psp-config --psp-prefix}

BUILD_PRX = 1
ENCRYPT = 1

PSP_FW_VERSION = 300
PSP_LARGE_MEMORY = 1

PSP_EBOOT_ICON = res/ICON0.png
PSP_EBOOT_TITLE = ToadGBA

EXTRA_TARGETS = EBOOT.PBP

COMMON_FILE = \
 common.h \
 cpu.h cpu_common.h memory.h video.h input.h sound.h main.h message.h mh_print.h gui.h menu_draw.h cover.h color.h backlight.h zip.h png.h \
 ku_bridge.h exception.h ch_print.h

MAINOBJS = \
 cpu.o memory.o video.o input.o sound.o main.o message.o mh_print.o gui.o menu_draw.o cover.o color.o backlight.o backlight_prx.o zip.o png.o \
 mips_stub.o volatile_mem.o free_bios.o \
 ku_bridge.o exception.o cheats.o ch_print.o

OBJZ = adler32.o crc32.o deflate.o infback.o inffast.o inflate.o inftrees.o trees.o zutil.o
OBJG = compress.o uncompr.o gzclose.o gzlib.o gzread.o gzwrite.o

OBJS = $(MAINOBJS) $(OBJZ) $(OBJG)

TARGET = ToadGBA

VPATH = src src/zlib

CFLAGS = \
 -O3 -G0 \
 -march=allegrex -mfp32 -mgp32 -mlong32 \
 -mllsc -mbranch-likely -mno-check-zero-division \
 -fomit-frame-pointer -fstrict-aliasing \
 -fno-split-wide-types -fgcse-after-reload \
 -funroll-loops -fno-unwind-tables -fno-asynchronous-unwind-tables \
 -falign-functions=32 -falign-loops -falign-labels -falign-jumps \
 -ffast-math -fmerge-all-constants -funsigned-char \
 -finline-functions -fipa-cp -fipa-cp-clone -fmodulo-sched -fmodulo-sched-allow-regmoves \
 -fforce-addr \
 -Wall -Wundef -Wpointer-arith -Wbad-function-cast -Wwrite-strings -Wmissing-prototypes -Wsign-compare \
 -DZLIB_CONST

# Las funciones y variables que mas se usan van en el orden de orden.ld, para que no
# choquen en las caches (ver pruebas/orden/LEEME.md)
CFLAGS += -ffunction-sections -fdata-sections -falign-functions=64
LDFLAGS += -Wl,--section-ordering-file=orden.ld

ASFLAGS = ${CFLAGS}

INCDIR = SDK/include src src/zlib src/libpower
LIBDIR = SDK/lib

LIBS = src/libpower/libpsppower.a -lpspgu -lpsprtc -lpspaudio -lpspkubridge -lpspgum -lm

include ${PSPSDK}/lib/build.mak

# The light of the screen needs a module of the kernel, that goes inside the EBOOT
backlight_prx.o: prx/backlight/backlight.prx

prx/backlight/backlight.prx: prx/backlight/main.c prx/backlight/backlight.exp
	$(MAKE) -C prx/backlight

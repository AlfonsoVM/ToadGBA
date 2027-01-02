TARGET = ToadGBA_ME
OBJS = main.o trabajos.o me-core/me-core-custom.o me-core/me-lib.o me-core/me-core-mapping.o me-core/context.o kcall.o kcall_datos.o
CFLAGS = -O2 -G0 -Wall -fno-pic
ASFLAGS = $(CFLAGS)
LIBS = -lpspkubridge -lpsppower
BUILD_PRX = 1
PSP_FW_VERSION = 300
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = ToadGBA - prueba ME
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

K = me-core/kernel
kcall.prx: $(K)/main.c $(K)/exports.exp
	psp-build-exports -b $(K)/exports.exp > kcall_exp.c
	$(CC) -I. -I$(PSPSDK)/include -D_PSP_FW_VERSION=300 -Os -G0 -Wall -Wno-narrowing -fsingle-precision-constant -I$(K) -c $(K)/main.c -o kcall_main.o
	$(CC) -I$(PSPSDK)/include -Os -G0 -c kcall_exp.c -o kcall_exp.o
	$(CC) -L$(PSPSDK)/lib -nostartfiles -Wl,-q -Wl,-T$(PSPSDK)/lib/linkfile.prx -Wl,-zmax-page-size=128 -Wl,--strip-all kcall_main.o kcall_exp.o -lpspkernel -o kcall.elf
	psp-prxgen kcall.elf kcall.prx
	psp-fixup-imports kcall.prx || true
kcall.S: $(K)/exports.exp
	psp-build-exports -s $(K)/exports.exp
kcall_datos.c: kcall.prx
	(echo "unsigned char embedded_kcall[] __attribute__((aligned(64))) = {"; python3 -c "print(','.join(map(str,open('kcall.prx','rb').read())))"; echo "}; unsigned int embedded_kcall_len = sizeof(embedded_kcall);") > $@

# The module of the kernel that changes the light of the screen (prx/backlight), and how
# to call it (from psp-build-exports). It can be missing: then nothing calls it.

	.set noreorder

#include "pspstub.s"

	STUB_START "toadgba_backlight",0x40090000,0x00020005
	STUB_FUNC  0x69E0769E,backlight_get_level
	STUB_FUNC  0xD391239D,backlight_set_level
	STUB_END

	.section .rodata
	.balign 16
	.global backlight_prx
	.global backlight_prx_end

backlight_prx:
	.incbin "prx/backlight/backlight.prx"
backlight_prx_end:

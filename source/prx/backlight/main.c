/******************************************************************************

  backlight.prx: the light of the screen can only be changed from the kernel

******************************************************************************/

#include <pspsdk.h>
#include <pspkernel.h>
#include <pspdisplay_kernel.h>

PSP_MODULE_INFO("toadgba_backlight", PSP_MODULE_KERNEL, 1, 0);
PSP_MAIN_THREAD_ATTR(0);

// From 0 to 100, or -1

int backlight_get_level(void)
{
  int k1 = pspSdkSetK1(0);
  int level = -1;
  int unknown = 0;

  sceDisplayGetBrightness(&level, &unknown);
  pspSdkSetK1(k1);

  return level;
}

int backlight_set_level(int level)
{
  int k1 = pspSdkSetK1(0);

  sceDisplaySetBrightness(level, 0);
  pspSdkSetK1(k1);

  return 0;
}

int module_start(SceSize args, void *argp)
{
  return 0;
}

int module_stop(void)
{
  return 0;
}

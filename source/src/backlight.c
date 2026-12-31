/* ToadGBA - light of the screen
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 */

#include "common.h"
#include "backlight.h"

// The light can only be changed from the kernel, by a small module (prx/backlight) that
// is inside the EBOOT. The first time that it is needed it goes to the folder of
// ToadGBA, because modules are only loaded from a file.

extern const u8 backlight_prx[];
extern const u8 backlight_prx_end[];

int backlight_get_level(void);
int backlight_set_level(int level);

typedef enum
{
  MODULE_NOT_LOADED,
  MODULE_READY,
  MODULE_FAILED
} MODULE_STATE;

u32 option_backlight = BACKLIGHT_SYSTEM;

static MODULE_STATE module_state = MODULE_NOT_LOADED;
static int system_level = -1;
static u32 is_changed = 0;

// After starting or waking up, the PSP can put its own light a moment later than us
#define KEEP_TIME    (3 * 1000 * 1000)
// The light changes little by little
#define SETTLE_TIME  (1000 * 1000)
// The PSP has no level below this one, except when the screen is off or saving battery
#define SYSTEM_MIN   36
#define WATCH_FRAMES 16

static u32 keep_start;
static u32 is_keeping = 0;
static u32 change_start;
static int seen_level = -1;

static u32 write_module(const char *path)
{
  const u32 size = backlight_prx_end - backlight_prx;
  SceIoStat status;
  SceUID file;
  u32 written;

  memset(&status, 0, sizeof(status));

  if ((sceIoGetstat(path, &status) >= 0) && ((u32)status.st_size == size))
    return 1;

  file = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);

  if (file < 0)
    return 0;

  written = sceIoWrite(file, backlight_prx, size);
  sceIoClose(file);

  return written == size;
}

static void load_module(void)
{
  char path[MAX_PATH];
  SceUID module;
  int status = 0;

  module_state = MODULE_FAILED;
  sprintf(path, "%sbacklight.prx", main_path);

  if (write_module(path) == 0)
    return;

  module = kuKernelLoadModule(path, 0, NULL);

  if (module < 0)
    return;

  if (sceKernelStartModule(module, 0, NULL, &status, NULL) < 0)
  {
    sceKernelUnloadModule(module);
    return;
  }

  system_level = backlight_get_level();

  if ((system_level >= 0) && (system_level <= 100))
    module_state = MODULE_READY;
}

// The range is the one of the PSP itself, and a bit less light. More than that can
// turn the light off in some models.

static int get_level(u32 option)
{
  const int model = kuKernelGetModel();
  int min = 30;
  int max = 84;

  if (model == 0)       // PSP-1000
  {
    min = 20;
    max = 80;
  }
  else if (model == 1)  // PSP-2000
  {
    max = 68;
  }

  return min + (((max - min) * (int)(option - 1)) / (BACKLIGHT_MAX - 1));
}

u32 update_backlight(void)
{
  if (option_backlight == BACKLIGHT_SYSTEM)
  {
    restore_backlight();
    return 1;
  }

  if (module_state == MODULE_NOT_LOADED)
    load_module();

  if (module_state != MODULE_READY)
    return 0;

  // What the PSP has now, that can be another one since the last time
  if (is_changed == 0)
    system_level = backlight_get_level();

  backlight_set_level(get_level(option_backlight));
  is_changed = 1;
  seen_level = -1;
  change_start = sceKernelGetSystemTimeLow();

  return 1;
}

void keep_backlight(void)
{
  if ((option_backlight != BACKLIGHT_SYSTEM) && (update_backlight() != 0))
  {
    keep_start = sceKernelGetSystemTimeLow();
    is_keeping = 1;
  }
}

void watch_backlight(void)
{
  static u32 count = 0;
  u32 time;
  int level;

  if ((is_changed == 0) || ((++count % WATCH_FRAMES) != 0))
    return;

  time = sceKernelGetSystemTimeLow();

  if (is_keeping != 0)
  {
    if ((time - keep_start) < KEEP_TIME)
      update_backlight();
    else
      is_keeping = 0;

    return;
  }

  if ((time - change_start) < SETTLE_TIME)
    return;

  level = backlight_get_level();

  if (seen_level < 0)
  {
    seen_level = level;
  }
  else if ((level != seen_level) && (level >= SYSTEM_MIN))
  {
    // Somebody has pressed the button of the PSP, and the last one to choose wins
    option_backlight = BACKLIGHT_SYSTEM;
    is_changed = 0;
  }
}

void restore_backlight(void)
{
  if (is_changed != 0)
  {
    backlight_set_level(system_level);
    is_changed = 0;
  }
}

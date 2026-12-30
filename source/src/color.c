/* ToadGBA - colors of the picture
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 */

#include "common.h"
#include "color.h"
#include <math.h>

u32 option_color_profile = COLOR_PROFILE_DEFAULT;
u32 option_brightness    = COLOR_LEVEL_DEFAULT;
u32 option_contrast      = COLOR_LEVEL_DEFAULT;
u32 option_saturation    = COLOR_LEVEL_DEFAULT;
s32 option_temperature   = 0;
u32 option_color_r       = COLOR_LEVEL_DEFAULT;
u32 option_color_g       = COLOR_LEVEL_DEFAULT;
u32 option_color_b       = COLOR_LEVEL_DEFAULT;

u16 *color_table = NULL;
u32 is_color_table_used = 0;
u32 color_table_version = 0;

// In the GBA and in the PSP red is in the low bits, and blue in the high ones

#define GET_RED(color)   ((color) & 0x1F)
#define GET_GREEN(color) (((color) >> 5) & 0x1F)
#define GET_BLUE(color)  (((color) >> 10) & 0x1F)

// How the light of each channel of the console looks in a normal screen (sRGB). The
// values of the GBA, the Micro and the SP (AGS-101) are the ones of the color shaders
// of libretro, by Pokefan531 and hunterk (public domain). Balanced is a third of the
// way from the colors without changes to the GBA.

typedef struct
{
  float luminance;
  float matrix[3][3];  // red, green and blue of the result, from red, green and blue
} ColorProfile;

static const ColorProfile color_profile[COLOR_PROFILE_COUNT] =
{
  [COLOR_PROFILE_OFF]      = { 1.0f,   { { 1.0f,    0.0f,    0.0f    }, { 0.0f,    1.0f,    0.0f    }, { 0.0f,     0.0f,     1.0f   } } },
  [COLOR_PROFILE_BALANCED] = { 0.98f,  { { 0.967f,  0.068f,  -0.035f }, { 0.035f,  0.8775f, 0.0875f }, { 0.055f,   0.05f,    0.895f } } },
  [COLOR_PROFILE_MICRO]    = { 0.9f,   { { 0.8025f, 0.31f,  -0.1125f }, { 0.1f,    0.6875f, 0.2125f }, { 0.1225f,  0.1125f,  0.765f } } },
  [COLOR_PROFILE_SP]       = { 0.935f, { { 0.96f,   0.11f,   -0.07f  }, { 0.0325f, 0.89f,   0.0775f }, { 0.001f,   -0.03f,   1.029f } } },
  [COLOR_PROFILE_GBA]      = { 0.91f,  { { 0.905f,  0.195f,  -0.1f   }, { 0.1f,    0.65f,   0.25f   }, { 0.1575f,  0.1425f,  0.7f   } } }
};

#define SCREEN_GAMMA 2.2f

// Light goes from 0 to this one
#define LIGHT_ONE    2048

static float clamp_unit(float value)
{
  return (value < 0.0f) ? 0.0f : ((value > 1.0f) ? 1.0f : value);
}

void reset_color_levels(void)
{
  option_brightness  = COLOR_LEVEL_DEFAULT;
  option_contrast    = COLOR_LEVEL_DEFAULT;
  option_saturation  = COLOR_LEVEL_DEFAULT;
  option_temperature = 0;
  option_color_r     = COLOR_LEVEL_DEFAULT;
  option_color_g     = COLOR_LEVEL_DEFAULT;
  option_color_b     = COLOR_LEVEL_DEFAULT;
}

void set_default_colors(void)
{
  option_color_profile = COLOR_PROFILE_DEFAULT;
  reset_color_levels();
}

// The options can come from a damaged file

static void check_level(u32 *level, u32 min, u32 max)
{
  if ((*level < min) || (*level > max))
    *level = COLOR_LEVEL_DEFAULT;
}

void check_color_options(void)
{
  if (option_color_profile >= COLOR_PROFILE_COUNT)
    option_color_profile = COLOR_PROFILE_DEFAULT;

  check_level(&option_brightness, COLOR_LEVEL_MIN, COLOR_LEVEL_MAX);
  check_level(&option_contrast, COLOR_LEVEL_MIN, COLOR_LEVEL_MAX);
  check_level(&option_saturation, SATURATION_LEVEL_MIN, SATURATION_LEVEL_MAX);
  check_level(&option_color_r, COLOR_LEVEL_MIN, COLOR_LEVEL_MAX);
  check_level(&option_color_g, COLOR_LEVEL_MIN, COLOR_LEVEL_MAX);
  check_level(&option_color_b, COLOR_LEVEL_MIN, COLOR_LEVEL_MAX);

  if ((option_temperature < TEMPERATURE_MIN) || (option_temperature > TEMPERATURE_MAX))
    option_temperature = 0;
}

// Everything that works on a channel without looking at the other two. Brightness is a
// curve, so black and white stay in their place and there is no detail lost.

static float adjust_channel(float value, float gain)
{
  value = clamp_unit(value * gain);
  value = clamp_unit(((value - 0.5f) * ((float)option_contrast / 100.0f)) + 0.5f);

  if (option_brightness != COLOR_LEVEL_DEFAULT)
    value = powf(value, 100.0f / (float)option_brightness);

  return value;
}

static void get_channel_gains(float *gain)
{
  const float shift = (float)option_temperature * 0.0125f;

  gain[0] = (float)option_color_r / 100.0f;
  gain[1] = (float)option_color_g / 100.0f;
  gain[2] = (float)option_color_b / 100.0f;

  // Only take light away, so that white is never cut
  if (option_temperature < 0)
  {
    gain[1] *= 1.0f + (shift * 0.4f);
    gain[2] *= 1.0f + shift;
  }
  else
  {
    gain[0] *= 1.0f - shift;
    gain[1] *= 1.0f - (shift * 0.4f);
  }
}

static u32 limit(s32 value, s32 max)
{
  return (value < 0) ? 0 : ((value > max) ? max : value);
}

void update_color_table(void)
{
  const ColorProfile *profile = &color_profile[option_color_profile];
  const u32 is_neutral = (option_brightness == COLOR_LEVEL_DEFAULT) && (option_contrast == COLOR_LEVEL_DEFAULT) &&
   (option_temperature == 0) && (option_color_r == COLOR_LEVEL_DEFAULT) && (option_color_g == COLOR_LEVEL_DEFAULT) &&
   (option_color_b == COLOR_LEVEL_DEFAULT);
  const s32 saturation = ((s32)option_saturation * 256) / 100;
  static u8 light_to_level[LIGHT_ONE + 1];
  static u8 level_to_color[3][256];
  s32 light[3][3][32];  // of each channel of the result, from each one of the game
  float gain[3];
  u32 i, from, to;

  // Everything has to be drawn again with the new colors
  color_table_version++;
  palette_update = 1;

  if ((option_color_profile == COLOR_PROFILE_OFF) && (option_saturation == COLOR_LEVEL_DEFAULT) && (is_neutral != 0))
  {
    is_color_table_used = 0;
    return;
  }

  // The light of the channels is added, and what the eye sees is not proportional to it
  for (i = 0; i < 32; i++)
  {
    const float value = powf((float)i / 31.0f, SCREEN_GAMMA) * profile->luminance * (float)LIGHT_ONE;

    for (to = 0; to < 3; to++)
    {
      for (from = 0; from < 3; from++)
        light[to][from][i] = (s32)(value * profile->matrix[to][from] * 256.0f);
    }
  }

  get_channel_gains(gain);

  for (i = 0; i <= LIGHT_ONE; i++)
    light_to_level[i] = (u8)((powf((float)i / (float)LIGHT_ONE, 1.0f / SCREEN_GAMMA) * 255.0f) + 0.5f);

  for (to = 0; to < 3; to++)
  {
    for (i = 0; i < 256; i++)
      level_to_color[to][i] = (u8)((adjust_channel((float)i / 255.0f, gain[to]) * 31.0f) + 0.5f);
  }

  for (i = 0; i < 32768; i++)
  {
    s32 level[3];

    for (to = 0; to < 3; to++)
    {
      const s32 sum = light[to][0][GET_RED(i)] + light[to][1][GET_GREEN(i)] + light[to][2][GET_BLUE(i)];

      level[to] = light_to_level[limit((sum + 128) >> 8, LIGHT_ONE)];
    }

    if (saturation != 256)
    {
      const s32 gray = ((level[0] * 77) + (level[1] * 150) + (level[2] * 29)) >> 8;

      for (to = 0; to < 3; to++)
        level[to] = limit(gray + (((level[to] - gray) * saturation) >> 8), 255);
    }

    color_table[i] = level_to_color[0][level[0]] | (level_to_color[1][level[1]] << 5) | (level_to_color[2][level[2]] << 10);
  }

  is_color_table_used = 1;
}

u16 apply_color_options(u32 color)
{
  color &= 0x7FFF;

  return (is_color_table_used != 0) ? color_table[color] : color;
}

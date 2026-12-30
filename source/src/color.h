/* ToadGBA - colors of the picture
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 */

#ifndef COLOR_H
#define COLOR_H

typedef enum
{
  COLOR_PROFILE_OFF,
  COLOR_PROFILE_BALANCED,
  COLOR_PROFILE_MICRO,
  COLOR_PROFILE_SP,
  COLOR_PROFILE_GBA,
  COLOR_PROFILE_COUNT
} COLOR_PROFILE;

// The colors of the game, like the other emulators
#define COLOR_PROFILE_DEFAULT COLOR_PROFILE_OFF

// Percentages, 100 is normal
#define COLOR_LEVEL_DEFAULT   100
#define COLOR_LEVEL_MIN       60
#define COLOR_LEVEL_MAX       140
#define COLOR_LEVEL_STEP      2
#define SATURATION_LEVEL_MIN  0
#define SATURATION_LEVEL_MAX  200
#define SATURATION_LEVEL_STEP 5

// Below 0 is warm, above is cool
#define TEMPERATURE_MIN       (-20)
#define TEMPERATURE_MAX       20

extern u32 option_color_profile;
extern u32 option_brightness;
extern u32 option_contrast;
extern u32 option_saturation;
extern s32 option_temperature;
extern u32 option_color_r;
extern u32 option_color_g;
extern u32 option_color_b;

// What the screen shows for each color of the GBA. It is not used if there is nothing to
// change. The version is a different number for each table.
extern u16 *color_table;
extern u32 is_color_table_used;
extern u32 color_table_version;

void set_default_colors(void);
void reset_color_levels(void);
void check_color_options(void);

// Call it when a color option changes
void update_color_table(void);
u16 apply_color_options(u32 color);

#endif /* COLOR_H */

/* unofficial gameplaySP kai
 *
 * Copyright (C) 2006 Exophase <exophase@gmail.com>
 * Copyright (C) 2007 takka <takka@tfact.net>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#ifndef MAIN_H
#define MAIN_H


// video scale type
#define SCALED_NONE   0
#define SCALED_X15_GU 1
#define SCALED_X15_SW 2
#define SCALED_USER   3

// video filter type
#define FILTER_NEAREST        0
#define FILTER_BILINEAR       1
#define FILTER_SHARP_BILINEAR 2   // GPU 2x nearest upscale into buffer + GPU bilinear to screen
#define FILTER_SMOOTH         3   // The same with a filtered first pass, softer
#define FILTER_COUNT          4

// color correction modes
#define COLOR_CORRECTION_OFF      0
#define COLOR_CORRECTION_GPSP     1
#define COLOR_CORRECTION_RETRO    2
#define COLOR_CORRECTION_AGS101   3
#define COLOR_CORRECTION_LCD_DIM  4
#define COLOR_CORRECTION_COUNT    5

// brightness adjustment (0=darkest, 4=normal, 8=brightest)
#define BRIGHTNESS_MIN     0
#define BRIGHTNESS_DEFAULT 4
#define BRIGHTNESS_MAX     8

// contrast adjustment (0=flat, 4=normal, 8=high contrast)
#define CONTRAST_MIN     0
#define CONTRAST_DEFAULT 4
#define CONTRAST_MAX     8

// saturation adjustment (0=grayscale, 8=normal, 16=vivid)
#define SATURATION_MIN     0
#define SATURATION_DEFAULT 8
#define SATURATION_MAX     16

// grid filter (0=off, 1=subtle horizontal, 2=full GBA grid)
#define GRID_MIN     0
#define GRID_DEFAULT 0
#define GRID_MAX     3 // 0 = off, then from soft to strong

// per-channel RGB gain (0-8, 4=neutral/1.0x, 0=black, 8=2x)
#define COLOR_RGB_MIN     0
#define COLOR_RGB_DEFAULT 4
#define COLOR_RGB_MAX     8

// color temperature (0=warm/amber, 8=neutral, 16=cool/blue)
#define COLORTEMP_MIN     0
#define COLORTEMP_DEFAULT 8
#define COLORTEMP_MAX     16
#define COLORTEMP_STEP    8   // per-step shift in 8-bit space (±64 max ≈ ±25% range)

// frameskip type
#define FRAMESKIP_AUTO   0   // reactive only (vblank counter)
#define FRAMESKIP_MANUAL 1   // fixed interval skip
#define FRAMESKIP_NONE   2   // no skipping
#define FRAMESKIP_SMART  3   // reactive + predictive (ticker-based)

// psp cpu clock frequency
#define PSP_CLOCK_222 0
#define PSP_CLOCK_266 1
#define PSP_CLOCK_300 2
#define PSP_CLOCK_333 3

#define CONFIRMATION_NONE  0
#define CONFIRMATION_CONT  1
#define CONFIRMATION_QUIT  2


extern u32 option_screen_scale;
extern u32 option_screen_mag;
extern u32 option_screen_filter;
extern u32 option_sound_volume;
extern u32 option_stack_optimize;
extern u32 option_boot_mode;
extern u32 option_update_backup;
extern u32 option_screen_capture_format;
extern u32 option_enable_analog;
extern u32 option_analog_sensitivity;
extern u32 option_language;
extern u32 option_aspect_ratio;

extern u32 option_overlay_enabled;
extern u32 option_overlay_selected;
extern u32 option_overlay_offset_x;
extern u32 option_overlay_offset_y;

extern u32 option_frameskip_type;
extern u32 option_frameskip_value;
extern u32 option_clock_speed;

extern char main_path[MAX_PATH];

extern int date_format;
extern u32 enable_home_menu;

extern u32 sleep_flag;

extern u32 synchronize_flag;
extern u32 psp_fps_debug;
extern u32 option_color_correction;
extern u32 option_brightness;
extern u32 option_contrast;
extern u32 option_saturation;
extern u32 option_colortemp;
extern u32 option_grid;
extern u32 option_frame_blend;
extern u32 emulated_frame;
extern u32 option_color_r;
extern u32 option_color_g;
extern u32 option_color_b;
extern u32 option_button_mapping;
extern u32 option_resume_on_boot;
extern u32 option_auto_save_state;
extern u32 fast_forward_speed;
extern u32 option_compatibility_mode;

extern u32 real_frame_count;
extern u32 virtual_frame_count;

void direct_sound_timer_select(u32 value);

void timer_control_low(u8 timer_number, u32 value);
CPU_ALERT_TYPE timer_control_high(u8 timer_number, u32 value);

extern u32 dma_cycle_count;

u32 update_gba(void);

void reset_gba(void);
void quit(void);

void error_msg(const char *text, u8 confirm);
void change_ext(char *src, char *buffer, const char *extension);

u64 ticker(void);
u32 file_length(char *filename);

int set_cpu_clock(u32 psp_clock);

SceUID psp_fopen(const char *filename, const char *mode);
void psp_fclose(SceUID *filename_tag);

void *safe_malloc(size_t size);

void main_write_mem_savestate(SceUID savestate_file);
void main_read_savestate(SceUID savestate_file);


#endif /* MAIN_H */

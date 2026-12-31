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

#ifndef INPUT_H
#define INPUT_H

typedef enum
{
  BUTTON_L      = 0x200,
  BUTTON_R      = 0x100,
  BUTTON_DOWN   = 0x80,
  BUTTON_UP     = 0x40,
  BUTTON_LEFT   = 0x20,
  BUTTON_RIGHT  = 0x10,
  BUTTON_START  = 0x08,
  BUTTON_SELECT = 0x04,
  BUTTON_B      = 0x02,
  BUTTON_A      = 0x01,
  BUTTON_NONE   = 0x00
} INPUT_BUTTONS_TYPE;

typedef enum
{
  BUTTON_ID_UP,
  BUTTON_ID_DOWN,
  BUTTON_ID_LEFT,
  BUTTON_ID_RIGHT,
  BUTTON_ID_A,
  BUTTON_ID_B,
  BUTTON_ID_L,
  BUTTON_ID_R,
  BUTTON_ID_START,
  BUTTON_ID_SELECT,
  BUTTON_ID_MENU,
  BUTTON_ID_FASTFORWARD,
  BUTTON_ID_LOADSTATE,
  BUTTON_ID_SAVESTATE,
  BUTTON_ID_RAPIDFIRE_A,
  BUTTON_ID_RAPIDFIRE_B,
  BUTTON_ID_RAPIDFIRE_L,
  BUTTON_ID_RAPIDFIRE_R,
  BUTTON_ID_FPS,
  BUTTON_ID_NONE
} INPUT_BUTTONS_ID_TYPE;

typedef enum
{
  CURSOR_RTRIGGER,
  CURSOR_LTRIGGER,
  CURSOR_UP,
  CURSOR_DOWN,
  CURSOR_LEFT,
  CURSOR_RIGHT,
  CURSOR_SELECT,
  CURSOR_BACK,
  CURSOR_EXIT,
  CURSOR_DEFAULT,
  CURSOR_FAVORITE,
  CURSOR_NONE
} GUI_ACTION_TYPE;


// The order is the one of the menu
typedef enum
{
  SHORTCUT_FAST_FORWARD,
  SHORTCUT_FPS,
  SHORTCUT_LOAD_STATE,
  SHORTCUT_SAVE_STATE,
  SHORTCUT_MENU,
  SHORTCUT_NONE,
  SHORTCUTS
} SHORTCUT;

extern u32 option_shortcuts;
extern u32 option_shortcut_triangle;
extern u32 option_shortcut_square;

extern u32 gamepad_config_map[16];

extern u32 enable_tilt_sensor;
extern u32 tilt_sensorX;
extern u32 tilt_sensorY;

// Sensors connected to the GPIO port of the cartridge
enum
{
  GPIO_SENSOR_NONE,
  GPIO_SENSOR_GYRO,  // WarioWare Twisted
  GPIO_SENSOR_SOLAR  // Boktai
};

#define SOLAR_LEVELS 11

extern u32 gpio_sensor;
extern u32 gyro_sensor;
extern u32 solar_sensor_level;

void init_input(void);
void init_input_kernel(void);

u32 update_input(void);

u32 get_pad_input(u32 mask);

GUI_ACTION_TYPE get_gui_input(void);
GUI_ACTION_TYPE get_gui_input_fs_hold(u32 button_id);

void input_write_mem_savestate(SceUID savestate_file);
void input_read_savestate(SceUID savestate_file);


#endif /* INPUT_H */

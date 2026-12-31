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

#include "common.h"


#define PSP_ALL_BUTTON_MASK 0xFFFF

#define BUTTON_REPEAT_START    200000
#define BUTTON_REPEAT_CONTINUE 50000

#define PSP_CTRL_ANALOG_UP    (1 << 28)
#define PSP_CTRL_ANALOG_DOWN  (1 << 29)
#define PSP_CTRL_ANALOG_LEFT  (1 << 30)
#define PSP_CTRL_ANALOG_RIGHT (1 << 31)


static int (*__sceCtrlPeekBufferPositive)(SceCtrlData *pad_data, int count);
static int (*__sceCtrlReadBufferPositive)(SceCtrlData *pad_data, int count);

u32 key = 0;

u32 ALIGN_DATA gamepad_config_map[16] =
{
  BUTTON_ID_RAPIDFIRE_A,		//0 Triangle - Turbo A
  BUTTON_ID_A,		//1
  BUTTON_ID_B,		//2
  BUTTON_ID_RAPIDFIRE_B,	//3 Square - Turbo B
  BUTTON_ID_L,		//4
  BUTTON_ID_R,		//5
  BUTTON_ID_DOWN,		//6
  BUTTON_ID_LEFT,		//7
  BUTTON_ID_UP,		//8
  BUTTON_ID_RIGHT,	//9
  BUTTON_ID_SELECT,	//10
  BUTTON_ID_START,	//11
  BUTTON_ID_UP,		//12
  BUTTON_ID_DOWN,		//13
  BUTTON_ID_LEFT,		//14
  BUTTON_ID_RIGHT		//15
//  BUTTON_ID_LOADSTATE
//  BUTTON_ID_SAVESTATE
//  BUTTON_ID_FASTFORWARD
//  BUTTON_ID_FPS
};

const u32 ALIGN_DATA button_psp_mask_to_config[] =
{
  PSP_CTRL_TRIANGLE,		//0
  PSP_CTRL_CIRCLE,		//1
  PSP_CTRL_CROSS,			//2
  PSP_CTRL_SQUARE,		//3
  PSP_CTRL_LTRIGGER,		//4
  PSP_CTRL_RTRIGGER,		//5
  PSP_CTRL_DOWN,			//6
  PSP_CTRL_LEFT,			//7
  PSP_CTRL_UP,			//8
  PSP_CTRL_RIGHT,			//9
  PSP_CTRL_SELECT,		//10
  PSP_CTRL_START,			//11
  PSP_CTRL_ANALOG_UP,		//12
  PSP_CTRL_ANALOG_DOWN,	//13
  PSP_CTRL_ANALOG_LEFT,	//14
  PSP_CTRL_ANALOG_RIGHT	//15
};

const u32 ALIGN_DATA button_id_to_gba_mask[] =
{
  BUTTON_UP,
  BUTTON_DOWN,
  BUTTON_LEFT,
  BUTTON_RIGHT,
  BUTTON_A,
  BUTTON_B,
  BUTTON_L,
  BUTTON_R,
  BUTTON_START,
  BUTTON_SELECT,
  BUTTON_NONE,
  BUTTON_NONE,
  BUTTON_NONE,
  BUTTON_NONE
};

typedef enum
{
  BUTTON_NOT_HELD,
  BUTTON_HELD_INITIAL,
  BUTTON_HELD_REPEAT
} BUTTON_REPEAT_STATE_TYPE;

BUTTON_REPEAT_STATE_TYPE button_repeat_state = BUTTON_NOT_HELD;
u32 button_repeat = 0;
GUI_ACTION_TYPE cursor_repeat = CURSOR_NONE;

#define BUTTON_REPEAT_MASK \
 (PSP_CTRL_UP | PSP_CTRL_RIGHT | PSP_CTRL_DOWN | PSP_CTRL_LEFT)

u32 last_buttons = 0;
u32 button_repeat_timestamp;

u32 rapidfire_flag = 1;

u32 enable_tilt_sensor = 0;
u32 tilt_sensorX = 0x800;
u32 tilt_sensorY = 0x800;

u32 gpio_sensor = GPIO_SENSOR_NONE;
u32 gyro_sensor = 0x700;
// In the dark: the game asks for it the first time, to adjust the sensor
u32 solar_sensor_level = 0;

#define GYRO_DEAD_ZONE 24
#define GYRO_STICK_MAX (127 - GYRO_DEAD_ZONE)

// Each unit of the sensor is 0.88 degrees per second in WarioWare Twisted. With the usual
// sensitivity, 4, the stick turns at most 240 degrees per second. The lowest one is half of
// that, because some games need fast turns.
#define GYRO_RANGE(sensitivity) ((275 * (4 + (s32)(sensitivity))) / 8)

static void trigger_key(u32 key);

// For the PSP only the buttons are activity, so playing with the stick alone would make
// the screen go dark
#define STICK_ACTIVE 40

static void keep_screen_on(const SceCtrlData *ctrl_data)
{
  const s32 x = (s32)ctrl_data->Lx - 128;
  const s32 y = (s32)ctrl_data->Ly - 128;

  if (((ctrl_data->Buttons & PSP_CTRL_HOLD) == 0) &&
      ((x < -STICK_ACTIVE) || (x > STICK_ACTIVE) || (y < -STICK_ACTIVE) || (y > STICK_ACTIVE)))
    scePowerTick(0);
}


static void trigger_key(u32 key)
{
  u16 p1_cnt = pIO_REG(REG_P1CNT);

  if (((p1_cnt & 0x4000) != 0) || (reg[CPU_HALT_STATE] == CPU_STOP))
  {
    u16 key_intersection = (p1_cnt & key) & 0x3FF;

    if ((p1_cnt & 0x8000) != 0)
    {
      if (key_intersection == (p1_cnt & 0x3FF))
        pIO_REG(REG_IF) |= IRQ_KEYPAD;
    }
    else
    {
      if (key_intersection != 0)
        pIO_REG(REG_IF) |= IRQ_KEYPAD;
    }
  }
}


u32 get_pad_input(u32 mask)
{
  if (__sceCtrlPeekBufferPositive)
  {
    SceCtrlData ctrl_data;
    (*__sceCtrlPeekBufferPositive)(&ctrl_data, 1);
    return ctrl_data.Buttons & mask;
  }

  return 0;
}


GUI_ACTION_TYPE get_gui_input(void)
{
  SceCtrlData ctrl_data;
  GUI_ACTION_TYPE new_button = CURSOR_NONE;

  u32 new_buttons;
  u32 analog_sensitivity = 20 + (option_analog_sensitivity * 10);
  u32 inv_analog_sensitivity = 255 - analog_sensitivity;

  sceCtrlReadBufferPositive(&ctrl_data, 1);
  watch_backlight();
  keep_screen_on(&ctrl_data);

  if ((option_enable_analog != 0) && ((ctrl_data.Buttons & PSP_CTRL_HOLD) == 0))
  {
    if (ctrl_data.Lx < analog_sensitivity)
      ctrl_data.Buttons |= PSP_CTRL_LEFT;

    if (ctrl_data.Lx > inv_analog_sensitivity)
      ctrl_data.Buttons |= PSP_CTRL_RIGHT;

    if (ctrl_data.Ly < analog_sensitivity)
      ctrl_data.Buttons |= PSP_CTRL_UP;

    if (ctrl_data.Ly > inv_analog_sensitivity)
      ctrl_data.Buttons |= PSP_CTRL_DOWN;
  }

  ctrl_data.Buttons &= PSP_ALL_BUTTON_MASK;

  new_buttons = (last_buttons ^ ctrl_data.Buttons) & ctrl_data.Buttons;
  last_buttons = ctrl_data.Buttons;

  if ((new_buttons & PSP_CTRL_RTRIGGER) != 0)
    new_button = CURSOR_RTRIGGER;

  if ((new_buttons & PSP_CTRL_LTRIGGER) != 0)
    new_button = CURSOR_LTRIGGER;

  if ((new_buttons & PSP_CTRL_LEFT) != 0)
    new_button = CURSOR_LEFT;

  if ((new_buttons & PSP_CTRL_RIGHT) != 0)
    new_button = CURSOR_RIGHT;

  if ((new_buttons & PSP_CTRL_UP) != 0)
    new_button = CURSOR_UP;

  if ((new_buttons & PSP_CTRL_DOWN) != 0)
    new_button = CURSOR_DOWN;

  if ((new_buttons & PSP_CTRL_START) != 0)
    new_button = CURSOR_SELECT;

  if ((new_buttons & PSP_CTRL_SELECT) != 0)
    new_button = CURSOR_DEFAULT;

  if ((new_buttons & PSP_CTRL_CIRCLE) != 0)
    new_button = (option_button_mapping == 0) ? CURSOR_SELECT : CURSOR_EXIT;

  if ((new_buttons & PSP_CTRL_CROSS) != 0)
    new_button = (option_button_mapping == 0) ? CURSOR_EXIT : CURSOR_SELECT;

  if ((new_buttons & PSP_CTRL_SQUARE) != 0)
    new_button = CURSOR_BACK;

  if ((new_buttons & PSP_CTRL_TRIANGLE) != 0)
    new_button = CURSOR_FAVORITE;

  if (new_button != CURSOR_NONE)
  {
    button_repeat_timestamp = ctrl_data.TimeStamp;
    button_repeat_state = BUTTON_HELD_INITIAL;
    button_repeat = new_buttons & BUTTON_REPEAT_MASK;
    cursor_repeat = new_button;
  }
  else
  {
    if ((ctrl_data.Buttons & button_repeat) != 0)
    {
      u32 new_ticks = ctrl_data.TimeStamp;

      if (button_repeat_state == BUTTON_HELD_INITIAL)
      {
        if ((new_ticks - button_repeat_timestamp) > BUTTON_REPEAT_START)
        {
          new_button = cursor_repeat;
          button_repeat_timestamp = new_ticks;
          button_repeat_state = BUTTON_HELD_REPEAT;
        }
      }

      if (button_repeat_state == BUTTON_HELD_REPEAT)
      {
        if ((new_ticks - button_repeat_timestamp) > BUTTON_REPEAT_CONTINUE)
        {
          new_button = cursor_repeat;
          button_repeat_timestamp = new_ticks;
        }
      }
    }
  }

  return new_button;
}

GUI_ACTION_TYPE get_gui_input_fs_hold(u32 button_id)
{
  GUI_ACTION_TYPE new_button = get_gui_input();

  if ((last_buttons & button_psp_mask_to_config[button_id]) == 0)
    return CURSOR_BACK;

  return new_button;
}

// What SELECT and another button do
u32 option_shortcuts = 1;
u32 option_shortcut_triangle = SHORTCUT_FAST_FORWARD;
u32 option_shortcut_square = SHORTCUT_FPS;

static const u8 shortcut_action[SHORTCUTS] =
{
  BUTTON_ID_FASTFORWARD, BUTTON_ID_FPS, BUTTON_ID_LOADSTATE, BUTTON_ID_SAVESTATE, BUTTON_ID_MENU, BUTTON_ID_NONE
};

static u32 shortcut_buttons = 0;

// 2x, 3x and normal again

static void change_fast_forward(void)
{
  if (synchronize_flag != 0)
  {
    synchronize_flag = 0;
    fast_forward_speed = 0;
  }
  else if (fast_forward_speed == 0)
  {
    fast_forward_speed = 1;
  }
  else
  {
    synchronize_flag = 1;
    fast_forward_speed = 0;
  }
}

// The buttons that are for the emulator and not for the game. Returns 1 if the game is not
// where it was.

static u32 run_emulator_action(u32 button_id)
{
  switch (button_id)
  {
    case BUTTON_ID_MENU:
      return menu();

    case BUTTON_ID_LOADSTATE:
      action_loadstate();
      return 1;

    case BUTTON_ID_SAVESTATE:
      action_savestate();
      break;

    case BUTTON_ID_FASTFORWARD:
      change_fast_forward();
      break;

    case BUTTON_ID_FPS:
      psp_fps_debug ^= 1;
      break;
  }

  return 0;
}

u32 update_input(void)
{
  SceCtrlData ctrl_data = { 0, };
  u32 buttons;
  u32 non_repeat_buttons;
  u32 button_id = 0;
  u32 i;
  u32 new_key = 0;
  u32 analog_sensitivity = 20 + (option_analog_sensitivity * 10);
  u32 inv_analog_sensitivity = 255 - analog_sensitivity;
  static u32 turbo_counter = 0;

  tilt_sensorX = 0x800;
  tilt_sensorY = 0x800;

  if (__sceCtrlPeekBufferPositive)
    (*__sceCtrlPeekBufferPositive)(&ctrl_data, 1);

  keep_screen_on(&ctrl_data);

  buttons = ctrl_data.Buttons & 0x0003FFFF;

  // The analog stick is the speed of the turn. There is no other way to play with it, so it
  // does not depend on the option that turns the stick on
  if (gpio_sensor == GPIO_SENSOR_GYRO)
  {
    s32 turn = (s32)ctrl_data.Lx - 128;

    if (((ctrl_data.Buttons & PSP_CTRL_HOLD) != 0) || ((turn > -GYRO_DEAD_ZONE) && (turn < GYRO_DEAD_ZONE)))
      turn = 0;
    else
      turn = (turn > 0) ? (turn - GYRO_DEAD_ZONE) : (turn + GYRO_DEAD_ZONE);

    // Between a square and a cube: half of the way is a sixth of the speed, so the slow
    // turns are easy to do
    {
      const s32 way = (turn < 0) ? -turn : turn;
      const s32 slow = ((3 * GYRO_STICK_MAX) + (7 * way)) / 10;

      turn = (turn * way * slow * GYRO_RANGE(option_analog_sensitivity)) /
       (GYRO_STICK_MAX * GYRO_STICK_MAX * GYRO_STICK_MAX);
    }

    gyro_sensor = 0x700 + turn;
  }
  else if ((option_enable_analog != 0) && ((ctrl_data.Buttons & PSP_CTRL_HOLD) == 0))
  {
    if (enable_tilt_sensor != 0)
    {
      if ((ctrl_data.Lx < analog_sensitivity) || (ctrl_data.Lx > inv_analog_sensitivity))
      {
        tilt_sensorX = (0xFF - ctrl_data.Lx) << 4;
      }

      if ((ctrl_data.Ly < analog_sensitivity) || (ctrl_data.Ly > inv_analog_sensitivity))
      {
        tilt_sensorY = (0xFF - ctrl_data.Ly) << 4;
      }
    }
    else
    {
      if (ctrl_data.Lx < analog_sensitivity)
        buttons |= PSP_CTRL_ANALOG_LEFT;

      if (ctrl_data.Lx > inv_analog_sensitivity)
        buttons |= PSP_CTRL_ANALOG_RIGHT;

      if (ctrl_data.Ly < analog_sensitivity)
        buttons |= PSP_CTRL_ANALOG_UP;

      if (ctrl_data.Ly > inv_analog_sensitivity)
        buttons |= PSP_CTRL_ANALOG_DOWN;
    }
  }

  non_repeat_buttons = (last_buttons ^ buttons) & buttons;
  last_buttons = buttons;

  // SELECT + up or down: more or less sun
  if ((gpio_sensor == GPIO_SENSOR_SOLAR) && (option_shortcuts != 0) && ((buttons & PSP_CTRL_SELECT) != 0))
  {
    if (((non_repeat_buttons & PSP_CTRL_UP) != 0) && (solar_sensor_level < (SOLAR_LEVELS - 1)))
      solar_sensor_level++;

    if (((non_repeat_buttons & PSP_CTRL_DOWN) != 0) && (solar_sensor_level > 0))
      solar_sensor_level--;

    if ((buttons & (PSP_CTRL_UP | PSP_CTRL_DOWN)) != 0)
    {
      char text[40];

      snprintf(text, sizeof(text), MSG[MSG_NOTICE_SUN], (int)solar_sensor_level, SOLAR_LEVELS - 1);
      show_game_notice(text, 90);
      return 0;
    }
  }

  // The shortcuts with SELECT. The GBA does not have these two buttons, so no game uses them.
  if ((option_shortcuts != 0) && ((buttons & PSP_CTRL_SELECT) != 0))
  {
    const u32 button = ((non_repeat_buttons & PSP_CTRL_TRIANGLE) != 0) ? PSP_CTRL_TRIANGLE : (non_repeat_buttons & PSP_CTRL_SQUARE);
    const u32 action = shortcut_action[(button == PSP_CTRL_TRIANGLE) ? option_shortcut_triangle : option_shortcut_square];

    if ((button != 0) && (action != BUTTON_ID_NONE))
    {
      shortcut_buttons |= button;
      return run_emulator_action(action);
    }
  }

  // Until it is released, the button of a shortcut does nothing in the game
  shortcut_buttons &= buttons;
  buttons &= ~shortcut_buttons;
  non_repeat_buttons &= ~shortcut_buttons;

  if ((enable_home_menu != 0) && ((non_repeat_buttons & PSP_CTRL_HOME) != 0))
  {
    // Safety wrapper for HOME button menu call to help debug crashes
    /*FILE *debug_log = fopen("toadgba_debug.log", "a");
    if (debug_log) {
      fprintf(debug_log, "HOME button pressed - calling menu() safely\n");
      fflush(debug_log);
      fclose(debug_log);
    }*/
    
    u32 menu_result = menu();
    
    /*debug_log = fopen("toadgba_debug.log", "a");
    if (debug_log) {
      fprintf(debug_log, "menu() returned: %lu\n", (unsigned long)menu_result);
      fflush(debug_log);
      fclose(debug_log);
    }*/
    
    // Ensure HOME button is released before returning to prevent immediate re-trigger
    SceCtrlData ctrl_wait;
    do {
      sceCtrlReadBufferPositive(&ctrl_wait, 1);
      sceKernelDelayThread(16000); // ~16ms delay (1/60th second)
    } while ((ctrl_wait.Buttons & PSP_CTRL_HOME) != 0);
    
    /*debug_log = fopen("toadgba_debug.log", "a");
    if (debug_log) {
      fprintf(debug_log, "HOME button released, returning result: %lu\n", (unsigned long)menu_result);
      fflush(debug_log);
      fclose(debug_log);
    }*/
    
    return menu_result;
  }

  for (i = 0; i < 16; i++)
  {
    if ((non_repeat_buttons & button_psp_mask_to_config[i]) != 0)
    {
      button_id = gamepad_config_map[i];

      if ((button_id == BUTTON_ID_MENU) || (button_id == BUTTON_ID_LOADSTATE) || (button_id == BUTTON_ID_SAVESTATE) ||
          (button_id == BUTTON_ID_FASTFORWARD) || (button_id == BUTTON_ID_FPS))
        return run_emulator_action(button_id);
    }

    if ((buttons & button_psp_mask_to_config[i]) != 0)
    {
      button_id = gamepad_config_map[i];

      if (button_id < BUTTON_ID_MENU)
      {
        // Apply button mapping: in O/X mode (mapping==1), swap A and B
        // so the physical layout matches what the menu uses
        u32 mapped_id = button_id;
        if (option_button_mapping == 1) {
          if (button_id == BUTTON_ID_A) mapped_id = BUTTON_ID_B;
          else if (button_id == BUTTON_ID_B) mapped_id = BUTTON_ID_A;
        }
        new_key |= button_id_to_gba_mask[mapped_id];
      }
      else
      {
        if ((button_id >= BUTTON_ID_RAPIDFIRE_A) && (button_id <= BUTTON_ID_RAPIDFIRE_R))
        {
          // Turbo buttons alternate on/off each frame while held
          if ((turbo_counter & 3) < 2)  // On for 2 frames, off for 2 frames
          {
            new_key |= button_id_to_gba_mask[button_id - BUTTON_ID_RAPIDFIRE_A + BUTTON_ID_A];
          }
        }
      }
    }
  }

  // Increment turbo counter for next frame
  turbo_counter++;

  if ((new_key | key) != key)
    trigger_key(new_key);

  key = new_key;
  pIO_REG(REG_P1) = (~key) & 0x3FF;

  return 0;
}


void init_input(void)
{
  sceCtrlSetSamplingCycle(0);
  sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

  __sceCtrlPeekBufferPositive = sceCtrlPeekBufferPositive;
  __sceCtrlReadBufferPositive = sceCtrlReadBufferPositive;
}

void init_input_kernel(void)
{
  kuCtrlSetSamplingCycle(0);
  kuCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

  __sceCtrlPeekBufferPositive = kuCtrlPeekBufferPositive;
  __sceCtrlReadBufferPositive = kuCtrlReadBufferPositive;
}


// type = READ / WRITE_MEM
#define INPUT_SAVESTATE_BODY(type)                                            \
{                                                                             \
  FILE_##type##_VARIABLE(savestate_file, key);                                \
}                                                                             \

void input_read_savestate(SceUID savestate_file)
{
  INPUT_SAVESTATE_BODY(READ);
}

void input_write_mem_savestate(SceUID savestate_file)
{
  INPUT_SAVESTATE_BODY(WRITE_MEM);
}


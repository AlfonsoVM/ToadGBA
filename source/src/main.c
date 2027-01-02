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
#include "volatile_mem.h"
#include "gui.h"


// Main Thread Params
#define PRIORITY       (32)
#define STACK_SIZE_KB  (512)
#define ATTRIBUTE      (THREAD_ATTR_USER | PSP_THREAD_ATTR_CLEAR_STACK)

PSP_MODULE_INFO("PSP ToadGBA", PSP_MODULE_USER, 0, 9);
PSP_MAIN_THREAD_PARAMS(PRIORITY, STACK_SIZE_KB, ATTRIBUTE);
PSP_HEAP_SIZE_KB(-800);


u32 option_screen_scale = SCALED_USER;
u32 option_screen_mag = SCREEN_MAG_FULL;
u32 option_screen_filter = FILTER_SHARP_BILINEAR;
u32 option_sound_volume = 10;
u32 option_stack_optimize = 1;
u32 option_sprite_limit = 0;
u32 option_compatibility_mode = 0;
u32 option_boot_mode = 0;
u32 option_update_backup = 1;
u32 option_screen_capture_format = 0;
u32 option_enable_analog = 0;
u32 option_analog_sensitivity = 4;
u32 option_language = 1;
u32 option_aspect_ratio = 0; // 0=Core Provided (3:2), 1=Zoom (fill screen), 2=Stretch (full PSP)

// Overlay options
u32 option_overlay_enabled = 0;
u32 option_overlay_selected = 0;
u32 option_overlay_offset_x = 120;  // X offset for game screen (0-240) - default center
u32 option_overlay_offset_y = 56;   // Y offset for game screen (0-112) - default center

u32 option_frameskip_type = FRAMESKIP_SMART;
u32 option_frameskip_value = 3;
u32 option_clock_speed = PSP_CLOCK_AUTO;

char main_path[MAX_PATH];

int date_format = 0;
u32 enable_home_menu = 1;

u32 sleep_flag = 0;

u32 synchronize_flag = 1;
u32 psp_fps_debug = 0;
u32 option_grid       = GRID_DEFAULT;
u32 option_frame_blend = 2;  // 0 = off, 1 = on, 2 = auto (only if the game flickers)

// Number of the GBA frame that is being emulated, drawn or not
u32 emulated_frame = 0;
u32 option_button_mapping = 0;  // 0 = X/O (X confirm, O cancel), 1 = O/X (O confirm, X cancel)
u32 option_resume_on_boot = 0;  // 0 = off, 1 = on
u32 option_auto_save_state = 0; // 0 = off, 1 = on
u32 fast_forward_speed = 0;  // 0 = 1x (off), 1 = 2x, 2 = 3x

u32 real_frame_count = 0;
u32 virtual_frame_count = 0;

// When the emulation of this frame started, after all the waits
static u64 frame_start_us = 0;
// What the last frame waited for the GE, that does not depend on the CPU
static u32 ge_wait_us = 0;


typedef enum
{
  TIMER_INACTIVE,
  TIMER_PRESCALE,
  TIMER_CASCADE
} TIMER_STATUS_TYPE;

typedef enum
{
  TIMER_NO_IRQ,
  TIMER_TRIGGER_IRQ
} TIMER_IRQ_TYPE;

typedef enum
{
  TIMER_DS_CHANNEL_NONE,
  TIMER_DS_CHANNEL_A,
  TIMER_DS_CHANNEL_B,
  TIMER_DS_CHANNEL_BOTH
} TIMER_DS_CHANNEL_TYPE;

typedef struct
{
  TIMER_DS_CHANNEL_TYPE direct_sound_channels;
  TIMER_IRQ_TYPE irq;
  TIMER_STATUS_TYPE status;
  FIXED08_24 frequency_step;
  s32 count;
  u32 reload;
  u32 reload_update;
  u32 prescale;
} TimerType;

const u8 ALIGN_DATA prescale_table[] = { 0, 6, 8, 10 };
TimerType ALIGN_DATA timer[4];

u32 dma_cycle_count = 0;

u32 cpu_ticks = 0;
s32 video_count = 272;

u32 irq_ticks = 0;
u8 cpu_init_state = 0;

u32 skip_next_frame = 0;
u32 num_skipped_frames = 0;
u32 frameskip_counter = 0;
u32 interval_skipped_frames = 0;
u32 frames = 0;
u32 vblank_count = 0;

static u8 caches_inited = 0;

static void cpu_interrupt(void);

int main(int argc, char *argv[]);
int user_main(int argc, char *argv[]);

static void init_main(void);
static void setup_main(void);
static void load_setting_cfg(void);
static void load_bios_file(void);
static int load_ku_bridge_prx(int devkit_version);

static void setup_callbacks(void);
static int exit_callback(int arg1, int arg2, void *common);
static int power_callback(int unknown, int powerInfo, void *arg);
static int callback_thread(SceSize args, void *argp);

static void vblank_interrupt_handler(u32 sub, u32 *parg);

static void synchronize(void);
static void clear_old_text(void);
static void psp_sleep_loop(void);

#define scePowerSetClockFrequency371  scePower_EBD177D6
static int (*__scePowerSetClockFrequency)(int pllfreq, int cpufreq, int busfreq);


#define SOUND_UPDATE_FREQUENCY_STEP                                           \
  FLOAT_TO_FP08_24((16777216.0 / SOUND_FREQUENCY) / timer_reload)             \

#define CHECK_COUNT(count_var)                                                \
  if (count_var < reg[EXECUTE_CYCLES])                                        \
  {                                                                           \
    reg[EXECUTE_CYCLES] = count_var;                                          \
  }                                                                           \

#define CHECK_TIMER(timer_number)                                             \
  if (timer[timer_number].status == TIMER_PRESCALE)                           \
  {                                                                           \
    CHECK_COUNT((u32)timer[timer_number].count);                              \
  }                                                                           \


void timer_control_low(u8 timer_number, u32 value)
{
  TimerType *tm = timer + timer_number;

  tm->reload = 0x10000 - value;
  tm->reload_update = 1;
}

CPU_ALERT_TYPE timer_control_high(u8 timer_number, u32 value)
{
  TimerType *tm = timer + timer_number;

  if ((value & 0x80) != 0)
  {
    if (tm->status == TIMER_INACTIVE)
    {
      if ((value & 0x04) != 0)
      {
        tm->status = TIMER_CASCADE;
        tm->prescale = 0;
      }
      else
      {
        tm->status = TIMER_PRESCALE;
        u32 prescale_index = value & 0x03;
        tm->prescale = prescale_table[prescale_index];
      }

      tm->irq = (value >> 6) & 0x01;

      u32 timer_reload = tm->reload;

      pIO_REG(REG_TM0D + (timer_number << 1)) = 0x10000 - timer_reload;

      timer_reload <<= tm->prescale;
      tm->count = timer_reload;

      if (timer_number < 2)
      {
        tm->frequency_step = SOUND_UPDATE_FREQUENCY_STEP;
        tm->reload_update = 0;

        if ((tm->direct_sound_channels & 0x01) != 0)
          adjust_direct_sound_buffer(0, cpu_ticks + timer_reload);

        if ((tm->direct_sound_channels & 0x02) != 0)
          adjust_direct_sound_buffer(1, cpu_ticks + timer_reload);
      }

      return CPU_ALERT_TIMER;
    }
  }
  else
  {
    tm->status = TIMER_INACTIVE;
  }

  return CPU_ALERT_NONE;
}

void direct_sound_timer_select(u32 value)
{
  TIMER_DS_CHANNEL_TYPE timer_select;

  timer_select = ((value >> 13) & 0x02) | ((value >> 10) & 0x01);

  timer[0].direct_sound_channels = timer_select ^ 0x03;
  timer[1].direct_sound_channels = timer_select;
}


static void cpu_interrupt(void)
{
  // Interrupt handler in BIOS
  reg_mode[MODE_IRQ][6] = reg[REG_PC] + 4;
  spsr[MODE_IRQ] = reg[REG_CPSR];
  reg[REG_CPSR] = (reg[REG_CPSR] & ~0xFF) | 0x92; // set mode IRQ & disable IRQ
  reg[REG_PC] = 0x00000018;
  set_cpu_mode(MODE_IRQ);

  bios_read_protect = 0xe55ec002;

  reg[CPU_HALT_STATE] = CPU_ACTIVE;
  reg[CHANGED_PC_STATUS] = 1;
}

#define UPDATE_TIMER(timer_number)                                            \
{                                                                             \
  TimerType *tm = timer + timer_number;                                       \
                                                                              \
  if (tm->status != TIMER_INACTIVE)                                           \
  {                                                                           \
    if (tm->status != TIMER_CASCADE)                                          \
      tm->count -= reg[EXECUTE_CYCLES];                                       \
                                                                              \
    if (tm->count <= 0)                                                       \
    {                                                                         \
      if (tm->irq == TIMER_TRIGGER_IRQ)                                       \
      {                                                                       \
        irq_raised |= (IRQ_TIMER0 << timer_number);                           \
      }                                                                       \
                                                                              \
      if (timer_number != 3)                                                  \
      {                                                                       \
        if (tm[1].status == TIMER_CASCADE)                                    \
          tm[1].count--;                                                      \
      }                                                                       \
                                                                              \
      u32 timer_reload = tm->reload << tm->prescale;                          \
                                                                              \
      if (timer_number < 2)                                                   \
      {                                                                       \
        if ((tm->direct_sound_channels & 0x01) != 0)                          \
          sound_timer(tm->frequency_step, 0);                                 \
                                                                              \
        if ((tm->direct_sound_channels & 0x02) != 0)                          \
          sound_timer(tm->frequency_step, 1);                                 \
                                                                              \
        if (tm->reload_update != 0)                                           \
        {                                                                     \
          tm->frequency_step = SOUND_UPDATE_FREQUENCY_STEP;                   \
          tm->reload_update = 0;                                              \
        }                                                                     \
      }                                                                       \
                                                                              \
      tm->count += timer_reload;                                              \
    }                                                                         \
                                                                              \
    pIO_REG(REG_TM0D + (timer_number << 1)) = 0x10000 - (tm->count >> tm->prescale); \
  }                                                                           \
}                                                                             \

#define TRANSFER_HBLANK_DMA(channel)                                          \
  if (dma[channel].start_type == DMA_START_HBLANK)                            \
  {                                                                           \
    dma_transfer(dma + channel);                                              \
  }                                                                           \

#define TRANSFER_VBLANK_DMA(channel)                                          \
  if (dma[channel].start_type == DMA_START_VBLANK)                            \
  {                                                                           \
    dma_transfer(dma + channel);                                              \
  }                                                                           \

u32 update_gba(void)
{
  s32 i;
  IRQ_TYPE irq_raised = IRQ_NONE;

  do
  {
    reg[CPU_DMA_HACK] = 0;

    update_gba_loop:

    if (sleep_flag != 0)
      psp_sleep_loop();

    cpu_ticks += reg[EXECUTE_CYCLES];

    if (gbc_sound_update != 0)
    {
      update_gbc_sound(cpu_ticks);
      gbc_sound_update = 0;
    }

    for (i = 0; i < 4; i++)
    {
      UPDATE_TIMER(i);
    }

    video_count -= reg[EXECUTE_CYCLES];

    if (video_count <= 0)
    {
      u16 dispstat = pIO_REG(REG_DISPSTAT);
      u16 vcount   = pIO_REG(REG_VCOUNT);

      if ((dispstat & 0x02) == 0)
      {
        // Transition from hrefresh to hblank
        video_count += 272;
        dispstat |= 0x02;

        if ((dispstat & 0x01) == 0)
        {
          if (!skip_next_frame)
            update_scanline();

          // If in visible area also fire HDMA
          for (i = 0; i < 4; i++)
          {
            TRANSFER_HBLANK_DMA(i);
          }
        }

        // H-blank interrupts do occur during v-blank (unlike hdma, which does not)
        if ((dispstat & 0x10) != 0)
        {
          irq_raised |= IRQ_HBLANK;
        }
      }
      else
      {
        // Transition from hblank to next line
        video_count += 960;
        dispstat &= ~0x02;

        vcount++;

        if (vcount == 160)
        {
          // Transition from vrefresh to vblank
          dispstat |= 0x01;

          render_pending_lines();

          if (update_input() != 0)
            continue;

          if (!skip_next_frame) {
            clear_old_text();
            (*update_screen)();
          }

          update_gbc_sound(cpu_ticks);
          gbc_sound_update = 0;

          affine_reference_x[0] = (s32)(ADDRESS32(io_registers, 0x28) << 4) >> 4;
          affine_reference_y[0] = (s32)(ADDRESS32(io_registers, 0x2C) << 4) >> 4;
          affine_reference_x[1] = (s32)(ADDRESS32(io_registers, 0x38) << 4) >> 4;
          affine_reference_y[1] = (s32)(ADDRESS32(io_registers, 0x3C) << 4) >> 4;

          for (i = 0; i < 4; i++)
          {
            TRANSFER_VBLANK_DMA(i);
          }

          if ((dispstat & 0x08) != 0)
          {
            irq_raised |= IRQ_VBLANK;
          }
        }
        else

        if (vcount > 227)
        {
          // Transition from vblank to next screen
          dispstat &= ~0x01;

          if (option_update_backup != 0)
            update_backup();

          process_cheats();
          watch_backlight();

          u32 draw_this_frame = skip_next_frame ^ 0x01;

          const u64 ge_start_us = ticker();
          finish_screen();
          ge_wait_us = (u32)(ticker() - ge_start_us);

          synchronize();
          synchronize_sound();

          // The time spent waiting for the vblank or for the sound is not work. It was
          // seen as a slow frame, that made the clock go up and Smart skip an image.
          frame_start_us = ticker();

          __draw_volume_status(draw_this_frame);

          if (draw_this_frame != 0)
            flip_screen(0);

          vcount = 0;
        }

        if (vcount == (dispstat >> 8))
        {
          // vcount trigger
          dispstat |= 0x04;

          if ((dispstat & 0x20) != 0)
          {
            irq_raised |= IRQ_VCOUNT;
          }
        }
        else
        {
          dispstat &= ~0x04;
        }

        pIO_REG(REG_VCOUNT) = vcount;
      }

      pIO_REG(REG_DISPSTAT) = dispstat;
    }

    reg[EXECUTE_CYCLES] = video_count;


    for (i = 0; i < 4; i++)
    {
      CHECK_TIMER(i);
    }

    if (dma_cycle_count != 0)
    {
      CHECK_COUNT(dma_cycle_count);
      dma_cycle_count -= reg[EXECUTE_CYCLES];

      goto update_gba_loop;
    }

    if (irq_raised != IRQ_NONE)
    {
      pIO_REG(REG_IF) |= irq_raised;
      irq_raised = IRQ_NONE;
    }

    if ((pIO_REG(REG_IF) != 0) && GBA_IME_STATE && ARM_IRQ_STATE)
    {
      u16 irq_mask = (reg[CPU_HALT_STATE] == CPU_STOP) ? 0x3080 : 0x3FFF;

      if ((pIO_REG(REG_IE) & pIO_REG(REG_IF) & irq_mask) != 0)
      {
        if (cpu_init_state != 0)
        {
          if (irq_ticks == 0)
          {
            cpu_interrupt();
            cpu_init_state = 0;
          }
        }
        else
        {
          if (reg[CPU_HALT_STATE] != CPU_ACTIVE)
          {
            cpu_interrupt();
          }
          else
          {
            // IRQ delay - Tsyncmax=3, Texc=3, Tirq=2, Tldm=20
            //             Tsyncmin=2
            irq_ticks = 9;
            cpu_init_state = 1;
          }
        }
      }
    }

    if (irq_ticks != 0)
    {
      CHECK_COUNT(irq_ticks);
      irq_ticks -= reg[EXECUTE_CYCLES];
    }
  }
  while (reg[CPU_HALT_STATE] != CPU_ACTIVE);

skip_normal_execution:
  return reg[EXECUTE_CYCLES];
}


static void vblank_interrupt_handler(u32 sub, u32 *parg)
{
  real_frame_count++;
  vblank_count++;
}

// The FPS and the fast forward mark can be outside of the game image, where nothing is
// drawn over them. Clear them when they change, in both frame buffers.

#define NOTICE_Y (PSP_SCREEN_HEIGHT - FONTHEIGHT - 2)

extern int overlay_needs_update;

static char notice_text[80];
static u32 notice_frames = 0;
static u32 notice_number = 0;

void show_game_notice(const char *text, u32 frames)
{
  snprintf(notice_text, sizeof(notice_text), "%s", text);
  notice_frames = frames;
  notice_number++;
}

static void draw_game_notice(void)
{
  if (notice_frames != 0)
    print_string(notice_text, (PSP_SCREEN_WIDTH - (print_width(notice_text) * FONTWIDTH)) / 2, NOTICE_Y, COLOR15_WHITE, COLOR15_BLACK);
}

static void clear_old_notice(void)
{
  static u32 last_notice = 0;
  static u32 frames_to_clear = 0;
  u32 notice = (notice_frames != 0) ? notice_number : 0;

  if (notice != last_notice)
  {
    // There is nothing to clear before the first one
    if (last_notice != 0)
      frames_to_clear = 2;

    last_notice = notice;
  }

  if (frames_to_clear != 0)
  {
    char spaces[(PSP_SCREEN_WIDTH / FONTWIDTH) + 1];

    frames_to_clear--;
    memset(spaces, ' ', sizeof(spaces) - 1);
    spaces[sizeof(spaces) - 1] = 0;
    print_string(spaces, 0, NOTICE_Y, COLOR15_BLACK, COLOR15_BLACK);

    // It may have cleared a part of the frame around the game too
    overlay_needs_update = 1;
  }
}

static void clear_old_text(void)
{
  static u32 last_text = 0;
  static u32 frames_to_clear = 0;
  u32 text = ((psp_fps_debug != 0) ? 0x01 : 0) | ((synchronize_flag == 0) ? 0x02 : 0);

  if (text != last_text)
  {
    last_text = text;
    frames_to_clear = 2;
  }

  clear_old_notice();

  if (frames_to_clear != 0)
  {
    frames_to_clear--;
    print_string("      ", 0, 0, COLOR15_BLACK, COLOR15_BLACK);
    print_string("      ", 0, 12, COLOR15_BLACK, COLOR15_BLACK);
  }
}


// The automatic clock. It goes down one step when the frames of a while would have finished
// in time with it, and goes up when several of them do not. One slow frame alone is normal
// and is not a reason to change. Only the divider of the CPU changes: the bus, the RAM and
// the GE are always at the maximum.

#define AUTO_CLOCK_STEPS     4
#define AUTO_CLOCK_GOOD_US   14000   // of the 16667 of a frame
#define AUTO_CLOCK_LATE_US   16200
#define AUTO_CLOCK_WINDOW    60      // frames
#define AUTO_CLOCK_MAX_LATE  3       // in a window
#define AUTO_CLOCK_MAX_SLOW  2
#define AUTO_CLOCK_SETTLE    4       // frames after a change, that takes some time itself
#define AUTO_CLOCK_MAX_WAIT  8       // windows

static const u16 auto_clock_mhz[AUTO_CLOCK_STEPS] = { 333, 266, 222, 166 };
static u32 auto_clock_step = 0;
static u32 auto_clock_settle = 0;
static u32 auto_clock_frames = 0;
static u32 auto_clock_late = 0;
static u32 auto_clock_slow = 0;
static u32 auto_clock_good = 0;      // good windows in a row
static u32 auto_clock_wait = 1;      // the ones that are needed to go down

static void clear_auto_clock_window(void)
{
  auto_clock_frames = 0;
  auto_clock_late = 0;
  auto_clock_slow = 0;
}

static void set_auto_clock_step(u32 step)
{
  auto_clock_step = step;
  auto_clock_settle = AUTO_CLOCK_SETTLE;
  auto_clock_good = 0;
  clear_auto_clock_window();

  if (__scePowerSetClockFrequency != NULL)
    (*__scePowerSetClockFrequency)(333, auto_clock_mhz[step], 166);
}

// The time of a frame in another step. It is less than this, because the RAM is as fast
// as before.

static u32 get_auto_clock_time(u32 work_us, u32 step)
{
  return ((work_us * auto_clock_mhz[auto_clock_step]) / auto_clock_mhz[step]) + ge_wait_us;
}

static void update_auto_clock(u32 frame_us, u32 is_late)
{
  static u32 calm_windows = 0;
  const u32 work_us = (frame_us > ge_wait_us) ? (frame_us - ge_wait_us) : 0;

  if (auto_clock_settle != 0)
  {
    auto_clock_settle--;
    return;
  }

  if ((is_late != 0) || (frame_us > AUTO_CLOCK_LATE_US))
    auto_clock_late++;

  if ((auto_clock_step < (AUTO_CLOCK_STEPS - 1)) &&
      (get_auto_clock_time(work_us, auto_clock_step + 1) > AUTO_CLOCK_GOOD_US))
    auto_clock_slow++;

  if (auto_clock_late >= AUTO_CLOCK_MAX_LATE)
  {
    calm_windows = 0;

    if (auto_clock_step != 0)
    {
      u32 step = auto_clock_step - 1;

      while ((step != 0) && (get_auto_clock_time(work_us, step) > AUTO_CLOCK_GOOD_US))
        step--;

      set_auto_clock_step(step);
      auto_clock_wait = LIMIT_MAX(auto_clock_wait * 2, AUTO_CLOCK_MAX_WAIT);
    }
    else
    {
      auto_clock_good = 0;
      clear_auto_clock_window();
    }

    return;
  }

  if (++auto_clock_frames < AUTO_CLOCK_WINDOW)
    return;

  // Forget the last mistakes little by little
  if ((++calm_windows >= 10) && (auto_clock_wait > 1))
  {
    calm_windows = 0;
    auto_clock_wait >>= 1;
  }

  auto_clock_good = (auto_clock_slow <= AUTO_CLOCK_MAX_SLOW) ? (auto_clock_good + 1) : 0;

  if ((auto_clock_step < (AUTO_CLOCK_STEPS - 1)) && (auto_clock_good >= auto_clock_wait))
    set_auto_clock_step(auto_clock_step + 1);
  else
    clear_auto_clock_window();
}

static void synchronize(void)
{
  static s32 fps = 60;
  static s32 frames_drawn = 60;
  // Measure now, before any vblank wait, so that (now_us - frame_start_us)
  // equals the time spent in actual GBA emulation for this frame.
  u64 now_us = ticker();

  u32 used_frameskip_type  = option_frameskip_type;
  u32 used_frameskip_value = option_frameskip_value;

  frames++;

  if (frames == 60)
  {
    fps = (vblank_count > 0) ? (3600 / vblank_count) : 0;
    frames_drawn = 60 - interval_skipped_frames;

    vblank_count = 0;
    frames = 0;
    interval_skipped_frames = 0;
  }

  if (notice_frames != 0)
    notice_frames--;

  if (!skip_next_frame)
  {
    draw_game_notice();

    // GBA - sleep mode
    if (reg[CPU_HALT_STATE] == CPU_STOP)
    {
      clear_screen(0);
      print_string_gbk(MSG[MSG_GBA_SLEEP_MODE], X_POS_CENTER, 130, COLOR15_WHITE, BG_NO_FILL);
    }

    // PSP controller - hold
    if (get_pad_input(PSP_CTRL_HOLD) != 0)
      print_string(FONT_KEY_ICON, 6, 258, COLOR15_YELLOW, BG_NO_FILL);

    // fps
    if (psp_fps_debug != 0)
    {
      char print_buffer[80];
      // Six columns are the black bar at the left of the image at 170%
      sprintf(print_buffer, "%3ld/%02ld", (long)fps, (long)frames_drawn);
      print_string(print_buffer, 0, 0, COLOR15_WHITE, COLOR15_BLACK);

      if ((option_clock_speed == PSP_CLOCK_AUTO) && (synchronize_flag != 0))
      {
        sprintf(print_buffer, "%3d   ", (int)auto_clock_mhz[auto_clock_step]);
        print_string(print_buffer, 0, 12, COLOR15_WHITE, COLOR15_BLACK);
      }
    }
  }

  if (!synchronize_flag)
  {
    char turbo_msg[32];
    sprintf(turbo_msg, "%s %lux ", MSG[MSG_TURBO], fast_forward_speed + 2);

    if (psp_fps_debug != 0)
	{
			print_string_gbk(turbo_msg, 0, 12, COLOR15_WHITE, COLOR15_BLACK);
	}
	else
	{
		print_string_gbk(turbo_msg, 0, 0, COLOR15_WHITE, COLOR15_BLACK);
	}
    used_frameskip_type = FRAMESKIP_MANUAL;
    // Scale skip value with speed: 2x→skip1, 3x→skip2, 4x→skip3
    used_frameskip_value = fast_forward_speed + 1;
  }

  if ((option_clock_speed == PSP_CLOCK_AUTO) && (frame_start_us != 0))
  {
    // With fast forward all the speed is needed
    if (synchronize_flag != 0)
      update_auto_clock((u32)(now_us - frame_start_us), real_frame_count > virtual_frame_count);
    else if (auto_clock_step != 0)
      set_auto_clock_step(0);
  }

  skip_next_frame = 0;
  virtual_frame_count++;

  if (real_frame_count >= virtual_frame_count)
  {
    if ((real_frame_count > virtual_frame_count) &&
        (used_frameskip_type == FRAMESKIP_AUTO || used_frameskip_type == FRAMESKIP_SMART) &&
        (num_skipped_frames < option_frameskip_value))
    {
      skip_next_frame = 1;
      num_skipped_frames++;
    }
    else
    {
      real_frame_count = 0;
      virtual_frame_count = 0;

      num_skipped_frames = 0;
    }
  }
  else
  {
    if (synchronize_flag != 0)
    {
      sceDisplayWaitVblankStart();
      real_frame_count = 0;
      virtual_frame_count = 0;
    }

    num_skipped_frames = 0;
  }

  // Predictive frameskip (SMART mode only): accumulate the per-frame time
  // excess and skip once the debt reaches a full frame budget (16667 µs).
  //
  // The old single-frame threshold (> 16667 µs) fired on EVERY rendered frame
  // for games running at ~22 ms/frame, producing a render/skip/render/skip
  // alternation that settled at 30 FPS.
  //
  // The debt accumulator fires at the same net rate as the reactive counter
  // (one skip per N slow frames) but one frame earlier, without oscillating:
  //   - Each frame adds (emulation_time - 16667) to the debt.
  //   - When debt >= 16667 µs (one full frame of accumulated lag), the next
  //     frame is skipped and 16667 µs is deducted from the debt.
  //   - Skipped frames are fast (~5 ms of emulation, no rendering), so debt
  //     naturally decreases after a skip, preventing back-to-back skips.
  //   - If the reactive already fired this frame (real > virtual), debt is
  //     reset so the predictive doesn't pile on immediately afterwards.
  static s64 smart_debt_us = 0;
  if (used_frameskip_type == FRAMESKIP_SMART && frame_start_us != 0)
  {
    smart_debt_us += (s64)(now_us - frame_start_us) - 16667LL;
    // Cap credit at one frame so a stretch of fast frames doesn't suppress
    // the predictive for an unreasonably long time afterwards.
    if (smart_debt_us < -16667LL)
      smart_debt_us = -16667LL;

    if (skip_next_frame)
    {
      // Reactive counter already decided to skip (real > virtual); reset debt
      // so the predictive doesn't also fire on the very next rendered frame.
      smart_debt_us = 0;
    }
    else if (num_skipped_frames < option_frameskip_value &&
             smart_debt_us >= 16667LL)
    {
      skip_next_frame = 1;
      num_skipped_frames++;
      smart_debt_us -= 16667LL;
    }
  }

  if (used_frameskip_type == FRAMESKIP_MANUAL)
  {
    frameskip_counter = (frameskip_counter + 1) % (used_frameskip_value + 1);

    if (frameskip_counter != 0)
      skip_next_frame = 1;
  }

  // The games that need frame blending alternate two images, so each frame drawn is
  // averaged with the last one of the other kind, odd or even. If only frames of the
  // same kind are being drawn that one gets old, and moving things look double: then
  // skip one more frame to change to the other kind.
  // Manual frameskip is regular already, and is left as the user set it.
  static u32 last_drawn[2];
  static u32 last_drawn_kind = 0;
  u32 next_kind;

  emulated_frame++;
  next_kind = emulated_frame & 1;

  if ((skip_next_frame == 0) && (synchronize_flag != 0) && (frame_blend_is_active() != 0) &&
      (used_frameskip_type == FRAMESKIP_AUTO || used_frameskip_type == FRAMESKIP_SMART) &&
      (next_kind == last_drawn_kind) &&
      ((emulated_frame - last_drawn[next_kind ^ 1]) > FRAME_BLEND_MAX_AGE))
  {
    skip_next_frame = 1;
  }

  if (skip_next_frame == 0)
  {
    last_drawn[next_kind] = emulated_frame;
    last_drawn_kind = next_kind;
  }

  interval_skipped_frames += skip_next_frame;
}


static void init_main(void)
{
  s32 i;

  init_cpu();

  skip_next_frame = 0;

  vblank_count = 0;
  frames = 0;
  interval_skipped_frames = 0;

  for (i = 0; i < 4; i++)
  {
    memset(&dma[i], 0, sizeof(DmaTransferType));

    dma[i].start_type = DMA_INACTIVE;
    dma[i].direct_sound_channel = DMA_NO_DIRECT_SOUND;

    memset(&timer[i], 0, sizeof(TimerType));

    timer[i].status = TIMER_INACTIVE;
    timer[i].reload = 0x10000;
    timer[i].direct_sound_channels = TIMER_DS_CHANNEL_NONE;
  }

  cpu_ticks = 0;

  video_count = option_boot_mode ? 960 : 272;
  reg[EXECUTE_CYCLES] = video_count;

  irq_ticks = 0;
  cpu_init_state = 0;

  if (!caches_inited)
  {
    flush_translation_cache(TRANSLATION_REGION_READONLY, FLUSH_REASON_INITIALIZING);
    flush_translation_cache(TRANSLATION_REGION_WRITABLE, FLUSH_REASON_INITIALIZING);
  }
  else
  {
    flush_translation_cache(TRANSLATION_REGION_READONLY, FLUSH_REASON_LOADING_ROM);
    clear_metadata_area(METADATA_AREA_EWRAM, CLEAR_REASON_LOADING_ROM);
    clear_metadata_area(METADATA_AREA_IWRAM, CLEAR_REASON_LOADING_ROM);
    clear_metadata_area(METADATA_AREA_VRAM,  CLEAR_REASON_LOADING_ROM);
  }

  caches_inited = 1;
}


static int load_ku_bridge_prx(int devkit_version)
{
  SceUID mod;
  char prx_path[MAX_PATH];

  sprintf(prx_path, "%sku_bridge.prx", main_path);

  if ((mod = kuKernelLoadModule(prx_path, 0, NULL)) >= 0)
  {
    int status;

    if (sceKernelStartModule(mod, 0, 0, &status, NULL) < 0)
    {
      sceKernelUnloadModule(mod);

      print_string("Could not start ku_bridge.prx", 6, 6, COLOR15_WHITE, COLOR15_BLACK);
      flip_screen(1);
      sceKernelDelayThread(5 * 1000 * 1000);
      quit();
    }

    init_ku_bridge(devkit_version);

	// Kernel-Mode input functions don't work with PPSSPP - disable these so input works on both
	// real hardware and PSP emulation via PPSSPP
    // init_input_kernel();

    if (devkit_version >= 0x03050210)
      __draw_volume_status = draw_volume_status;

    return 0;
  }

  return -1;
}


static void load_setting_cfg(void)
{
  char filename[MAX_FILE];

  sprintf(filename, "%sdir.ini", main_path);

  if (load_dir_cfg(filename) < 0)
  {
    // dir.ini missing — create it with sensible defaults so the user
    // never sees this error again on subsequent boots
    FILE *f = fopen(filename, "w");
    if (f)
    {
      fprintf(f, "# ToadGBA directory config\n");
      fprintf(f, "# Edit this file or use System > Directories in the emulator menu\n\n");
      fprintf(f, "rom_directory = roms\n\n");
      fprintf(f, "save_directory = save\n\n");
      fprintf(f, "save_state_directory = state\n\n");
      fprintf(f, "game_config_directory = cfg\n\n");
      fprintf(f, "snapshot_directory = ms0:/PICTURE\n\n");
      fprintf(f, "cheat_directory = cheat\n\n");
      fprintf(f, "overlay_directory = overlays\n");
      fclose(f);

      // Also create the subdirectories so they exist from the start
      char subdir[MAX_PATH];
      const char *subdirs[] = { "roms", "save", "state", "cfg", "cheat", "overlays", NULL };
      for (int i = 0; subdirs[i]; i++) {
        sprintf(subdir, "%s%s", main_path, subdirs[i]);
        sceIoMkdir(subdir, 0777);
      }

      // Reload now that the file exists
      load_dir_cfg(filename);
    }
    // If we still couldn't create it, silently use defaults — no popup
  }
}

static void load_bios_file(void)
{
  char filename[MAX_FILE];

  sprintf(filename, "%sgba_bios.bin", main_path);

  // The original BIOS is optional
  if (load_bios(filename) < 0)
    load_free_bios();
}

static void setup_main(void)
{
  scePowerLock(0);

  initExceptionHandler();

  int devkit_version = sceKernelDevkitVersion();

  if (devkit_version < 0x05000010)
    __scePowerSetClockFrequency = scePowerSetClockFrequency;
  else
    __scePowerSetClockFrequency = scePowerSetClockFrequency371;

  __draw_volume_status = draw_volume_status_null;

  init_input();
  init_video(devkit_version);
  video_resolution_large();

  // Copy the directory path of the executable into main_path
  getcwd(main_path, MAX_PATH);
  strcat(main_path, "/");

  sceKernelRegisterSubIntrHandler(PSP_VBLANK_INT, 0, vblank_interrupt_handler, NULL);
  sceKernelEnableSubIntr(PSP_VBLANK_INT, 0);

  sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_DATE_FORMAT, &date_format);

  if ((load_ku_bridge_prx(devkit_version) < 0) && (devkit_version < 0x06000010))
    enable_home_menu = 0;
  else
    enable_home_menu = 1;

  load_config_file();
  load_picture_config_file();

  keep_backlight();

  setup_callbacks();
  sceImposeSetHomePopup(enable_home_menu ^ 1);

  load_setting_cfg();
  create_cover_folder();
  load_bios_file();

  init_gamepak_buffer();

  sound_pause = 1;
  set_sound_volume();
  init_sound();

  scePowerUnlock(0);
}

int user_main(int argc, char *argv[])
{
  char load_filename[MAX_PATH];
  u32 is_started = 0;
  const char *file_ext[] = { ".zip", ".gba", ".bin", ".agb", ".gbz", NULL };

  setup_main();
  
  // Initialize overlay cache at boot
  init_overlays_at_boot();
  
  // Initialize recent games tracking
  load_recent_games();

  // Load initial overlay if one is selected
  if (option_overlay_selected > 0 && option_overlay_selected < 10) {
    load_overlay(overlay_names[option_overlay_selected]);
    overlay_needs_update = 1; // Ensure overlay gets rendered
  }
  

  gamepak_filename[0] = 0;

  // NOW check for resume on boot functionality AFTER config is loaded
  if (argc <= 1 && option_resume_on_boot != 0) {
    char last_game_path[MAX_PATH];
    if (load_last_played_game(last_game_path, MAX_PATH) == 0) {
      
      // Old versions saved only the name of the file if it was in the folder of games
      if ((last_game_path[0] != '/') && (strstr(last_game_path, ":/") == NULL)) {
        // It's just a filename, construct full path
        char temp_filename[MAX_PATH];
        strcpy(temp_filename, last_game_path);
        sprintf(last_game_path, "%s%s", dir_roms, temp_filename);
        
      }
      
      // We have a last played game, try to load it
      if (load_gamepak(last_game_path) >= 0) {
        // Successfully loaded last played game
        
        // Check if we should load auto-save state
        int will_load_auto_save = (option_auto_save_state != 0);
        
        if (!will_load_auto_save) {
          // Only reset GBA if we're NOT going to load a save state
          reset_gba();
        }
        
        set_cpu_clock(option_clock_speed);
        sceDisplayWaitVblankStart();
        video_resolution_small();
        sound_pause = 0;
        
        // Try to load the auto-save state AFTER all initialization (only if enabled)
        if (will_load_auto_save) {
          // Do basic reset first, then load save state over it
          reset_gba();
          load_auto_resume_state();
        }
        
        // Continue with execution
        execute_arm_translate(reg[EXECUTE_CYCLES]);
        return 0;
      }
      // If we failed to load last played game, continue with normal logic
    }
  }

  if (argc > 1)
  {
    const s32 load_result = load_gamepak((char *)argv[1]);

    if (load_result < 0)
    {
      clear_screen(COLOR32_BLACK);
      error_msg(MSG[(load_result == LOAD_ERROR_ZIP_SIZE) ? MSG_ERR_ZIP_SIZE : MSG_ERR_LOAD_GAMEPACK], CONFIRMATION_QUIT);
      quit();
    }
  }
  else
  {
    // The menu starts the game that it loads, with its state if it has one
    if (load_file(file_ext, load_filename, dir_roms) < 0)
    {
      menu();
      is_started = 1;
    }
    else
    {
      // load_file() sets cwd to the directory containing the selected file and writes
      // either a bare filename (normal pick) or a full path (recent game) into load_filename.
      // Pass it straight to load_gamepak — same as menu_load_file() does.
      const s32 load_result = load_gamepak(load_filename);

      if (load_result < 0)
      {
        clear_screen(COLOR32_BLACK);
        error_msg(MSG[(load_result == LOAD_ERROR_ZIP_SIZE) ? MSG_ERR_ZIP_SIZE : MSG_ERR_LOAD_GAMEPACK], CONFIRMATION_CONT);
        menu();
        is_started = 1;
      }
      else
      {
        // Add to recent games list. Build the full absolute path the same way
        // menu_load_file() does: use getcwd() for normal picks (cwd = game dir),
        // use load_filename directly if it is already an absolute path (recent game).
        char full_game_path[MAX_PATH];
        if (load_filename[0] == '/' || strstr(load_filename, ":/"))
        {
          strcpy(full_game_path, load_filename);
        }
        else
        {
          if (getcwd(full_game_path, MAX_PATH) != NULL)
          {
            u32 len = strlen(full_game_path);
            if (full_game_path[len - 1] != '/') { full_game_path[len] = '/'; full_game_path[len + 1] = '\0'; }
            strcat(full_game_path, load_filename);
          }
          else
          {
            sprintf(full_game_path, "%s/%s", dir_roms, load_filename);
          }
        }
        add_recent_game(full_game_path);
      }
    }
  }

  if (is_started == 0)
  {
    reset_gba();

    if (option_auto_save_state != 0)
      load_auto_resume_state();
  }

  set_cpu_clock(option_clock_speed);

  sceDisplayWaitVblankStart();
  video_resolution_small();

  sound_pause = 0;

  // We'll never actually return from here.
  execute_arm_translate(reg[EXECUTE_CYCLES]);

  return 0;
}

int main(int argc, char *argv[])
{
  user_main(argc, argv);

  return 0;
}


void quit(void)
{
  // Auto-save is already done in menu(), no need to duplicate here
  
  update_backup_immediately();
  save_config_file();
  restore_backlight();

  sound_term();
  memory_term();
  cpu_term();
  video_term();

  set_cpu_clock(PSP_CLOCK_222);

  sceKernelDisableSubIntr(PSP_VBLANK_INT, 0);
  sceKernelReleaseSubIntrHandler(PSP_VBLANK_INT, 0);

  scePowerUnregisterCallback(0);

  sceKernelExitGame();
}

void reset_gba(void)
{
  clear_texture(0x7FFF);
  init_memory();
  init_main();
  reset_sound();
}


static void psp_sleep_loop(void)
{
  finish_screen();

  if (FILE_CHECK_VALID(gamepak_file_large))
  {
    s32 i;

    FILE_CLOSE(gamepak_file_large);

    do
    {
      sceKernelDelayThread(500 * 1000);
    }
    while (sleep_flag != 0);

    for (i = 0; i < 5; i++)
    {
      FILE_OPEN(gamepak_file_large, gamepak_filename_raw, READ);

      if (FILE_CHECK_VALID(gamepak_file_large))
        return;

      sceKernelDelayThread(500 * 1000);
    }

    clear_screen(COLOR32_BLACK);
    error_msg(MSG[MSG_ERR_OPEN_GAMEPACK], CONFIRMATION_QUIT);
    quit();
  }
  else
  {
    do
    {
      sceKernelDelayThread(500 * 1000);
    }
    while (sleep_flag != 0);
  }
}


static int exit_callback(int arg1, int arg2, void *common)
{
  quit();

  return 0;
}

static int power_callback(int unknown, int powerInfo, void *arg)
{
  if ((powerInfo & PSP_POWER_CB_SUSPENDING) != 0)
  {
    sleep_flag = 1;
  }
  else

  if ((powerInfo & PSP_POWER_CB_RESUME_COMPLETE) != 0)
  {
    psp_sound_frequency(SOUND_SAMPLES, SOUND_FREQUENCY);

    // The PSP wakes up with its own light
    keep_backlight();

    sleep_flag = 0;
  }

  return 0;
}

static int callback_thread(SceSize args, void *argp)
{
  SceUID cbid;

  cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
  sceKernelRegisterExitCallback(cbid);

  cbid = sceKernelCreateCallback("Power Callback", power_callback, NULL);
  scePowerRegisterCallback(0, cbid);

  sceKernelSleepThreadCB();

  return 0;
}

static void setup_callbacks(void)
{
  SceUID thid = -1;

  thid = sceKernelCreateThread("Update Thread",
                               callback_thread,
                               0x11,
                               0xFA0,
                               0,
                               NULL);
  if (thid < 0)
  {
    error_msg(MSG[MSG_ERR_START_CALLBACK_THREAD], CONFIRMATION_QUIT);
    quit();
  }

  sleep_flag = 0;
  sceKernelStartThread(thid, 0, 0);
}


u64 ticker(void)
{
  u64 current_ticks;

  sceRtcGetCurrentTick(&current_ticks);

  return current_ticks;
}

u32 file_length(char *filename)
{
  SceIoStat stats;

  sceIoGetstat(filename, &stats);

  return stats.st_size;
}

void change_ext(char *src, char *buffer, const char *extension)
{
  char *dot_position;

  strcpy(buffer, src);
  dot_position = strrchr(buffer, '.');

  if (dot_position)
  {
    strcpy(dot_position, extension);
  }
}

void error_msg(const char *text, u8 confirm)
{
  char text_buff[512];
  GUI_ACTION_TYPE gui_action = CURSOR_NONE;

  switch (confirm)
  {
    case CONFIRMATION_NONE:
      strcpy(text_buff, text);
      break;

    case CONFIRMATION_CONT:
      sprintf(text_buff, "%s\n\n%s", text, MSG[MSG_ERR_CONT]);
      break;

    case CONFIRMATION_QUIT:
      sprintf(text_buff, "%s\n\n%s", text, MSG[MSG_ERR_QUIT]);
      break;
  }
  print_string_gbk(text_buff, 6, 6, COLOR15_WHITE, COLOR15_BLACK);
  flip_screen(1);

  while (gui_action == CURSOR_NONE)
  {
    gui_action = get_gui_input();
  }
}


int set_cpu_clock(u32 psp_clock)
{
  int ret = -1;

  if (psp_clock == PSP_CLOCK_AUTO)
  {
    auto_clock_wait = 1;
    set_auto_clock_step(0);
    return 0;
  }

  if (__scePowerSetClockFrequency != NULL)
  {
    switch (psp_clock)
    {
      case PSP_CLOCK_333:
        ret = (*__scePowerSetClockFrequency)(333, 333, 166);
        break;

      case PSP_CLOCK_300:
        ret = (*__scePowerSetClockFrequency)(300, 300, 150);
        break;

      case PSP_CLOCK_266:
        ret = (*__scePowerSetClockFrequency)(266, 266, 133);
        break;

      default:
      case PSP_CLOCK_222:
        ret = (*__scePowerSetClockFrequency)(222, 222, 111);
        break;
    }
  }

  return ret;
}


SceUID psp_fopen(const char *filename, const char *mode)
{
  SceUID tag;

  if ((*mode != 'r') && (*mode != 'w'))
    return -1;

  tag = sceIoOpen(filename, PSP_O_RDONLY, 0777);

  if (*mode == 'w')
  {
    int flags;

    if (tag < 0)
    {
      flags = PSP_O_WRONLY | PSP_O_CREAT;
    }
    else
    {
      sceIoClose(tag);
      flags = PSP_O_WRONLY | PSP_O_TRUNC;
    }

    tag = sceIoOpen(filename, flags, 0777);
  }

  return tag;
}

void psp_fclose(SceUID *filename_tag)
{
  if (*filename_tag < 0)
    return;

  sceIoClose(*filename_tag);
  *filename_tag = -1;
}


void *safe_malloc(size_t size)
{
  void *p;

  if ((p = memalign(MEM_ALIGN, size)) == NULL)
  {
    clear_screen(COLOR32_BLACK);
    error_msg(MSG[MSG_ERR_MALLOC], CONFIRMATION_QUIT);
    quit();
  }

  return p;
}


// type = READ / WRITE_MEM
#define MAIN_SAVESTATE_BODY(type)                                             \
{                                                                             \
  FILE_##type##_VARIABLE(savestate_file, cpu_ticks);                          \
  FILE_##type##_VARIABLE(savestate_file, video_count);                        \
  FILE_##type##_VARIABLE(savestate_file, irq_ticks);                          \
  FILE_##type##_VARIABLE(savestate_file, cpu_init_state);                     \
  FILE_##type##_ARRAY(savestate_file, timer);                                 \
}                                                                             \

void main_read_savestate(SceUID savestate_file)
{
  MAIN_SAVESTATE_BODY(READ);
}

void main_write_mem_savestate(SceUID savestate_file)
{
  MAIN_SAVESTATE_BODY(WRITE_MEM);
}


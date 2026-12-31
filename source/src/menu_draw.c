/* ToadGBA - look of the menus
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 */

#include "common.h"
#include "menu_draw.h"
#include "version.h"

#define ROW_LABEL_X   (MENU_LIST_X + 8)
#define ROW_VALUE_X2  (MENU_LIST_X + MENU_LIST_WIDTH - 15)
#define ROW_CHARS     ((ROW_VALUE_X2 - ROW_LABEL_X) / FONTWIDTH)

// Copy the characters of text that fit in width, with two dots if there are more

static void cut_text(char *dest, u32 dest_size, const char *text, u32 width)
{
  u32 length = 0;
  u32 used = 0;

  if (print_width(text) <= width)
  {
    snprintf(dest, dest_size, "%s", text);
    return;
  }

  width -= 2;

  while ((text[length] != 0) && (length < (dest_size - 4)))
  {
    const u32 bytes = print_char_bytes(text + length);
    const u32 columns = print_char_columns(text + length);

    if ((used + columns) > width)
      break;

    used += columns;
    length += bytes;
  }

  memcpy(dest, text, length);
  strcpy(dest + length, "..");
}

// The end of a path is the interesting part, so what does not fit goes from the start

static void cut_path(char *dest, u32 dest_size, const char *path, u32 width)
{
  if (print_width(path) <= width)
  {
    snprintf(dest, dest_size, "%s", path);
    return;
  }

  while ((*path != 0) && ((print_width(path) + 4) > width))
    path += print_char_bytes(path);

  snprintf(dest, dest_size, "/ ..%s", path);
}

void draw_menu_frame(const char *path, const char *time, const char *battery, u16 battery_color)
{
  const u16 time_x = PSP_SCREEN_WIDTH - (FONTWIDTH * 15) - (print_width(time) * FONTWIDTH) - 6;
  char text[120];

  clear_screen(COLOR15_TO_32(COLOR_BG));

  draw_box_fill(0, 0, PSP_SCREEN_WIDTH - 1, 19, COLOR_BAR);
  draw_box_fill(0, 20, PSP_SCREEN_WIDTH - 1, 20, COLOR_ACCENT);
  draw_box_fill(0, 254, PSP_SCREEN_WIDTH - 1, PSP_SCREEN_HEIGHT - 1, COLOR_BAR);

  print_string("ToadGBA", 10, 4, COLOR_TITLE, BG_NO_FILL);
  cut_path(text, sizeof(text), path, ((time_x - 58) / FONTWIDTH) - 1);
  print_string(text, 58, 4, COLOR_DIM_TEXT, BG_NO_FILL);
  print_string(time, time_x, 4, COLOR_TEXT, BG_NO_FILL);
  print_string(battery, PSP_SCREEN_WIDTH - (FONTWIDTH * 15), 4, battery_color, BG_NO_FILL);
  print_string(TOADGBA_VERSION, PSP_SCREEN_WIDTH - 10 - ((sizeof(TOADGBA_VERSION) - 1) * FONTWIDTH), 257, COLOR_DIM_TEXT, BG_NO_FILL);
}

void draw_menu_row(u16 y, const char *label, const char *value, MENU_ROW_TYPE type, u32 is_selected)
{
  char text[ROW_CHARS * 2 + 4];
  u32 label_width = print_width(label);
  u32 value_width = 0;
  u16 text_color = (type == ROW_FOLDER) ? COLOR_FOLDER : COLOR_TEXT;
  u16 value_color = COLOR_DIM_TEXT;

  if (is_selected != 0)
  {
    draw_box_fill(MENU_LIST_X, y - 1, MENU_LIST_X + MENU_LIST_WIDTH - 1, y + MENU_ROW_HEIGHT - 2, COLOR_TITLE);
    draw_box_fill(MENU_LIST_X, y - 1, MENU_LIST_X + 2, y + MENU_ROW_HEIGHT - 2, COLOR_ACCENT);
    text_color = value_color = COLOR_SELECTED_TEXT;
  }

  if (label_width > ROW_CHARS)
    label_width = ROW_CHARS;

  if ((value != NULL) && (value[0] != 0))
  {
    u32 room = ROW_CHARS - label_width;
    u16 x;

    // Something of the value has to be seen
    if (room < 12)
    {
      room = 12;
      label_width = ROW_CHARS - room;
    }

    cut_text(text, sizeof(text), value, room - 2);
    value_width = print_width(text);
    x = ROW_VALUE_X2 - (value_width * FONTWIDTH);
    print_string(text, x, y, value_color, BG_NO_FILL);

    if ((is_selected != 0) && (type == ROW_CHOICE))
    {
      print_string(FONT_CURSOR_LEFT_FILL, x - (FONTWIDTH * 2) - 1, y, COLOR_ACCENT, BG_NO_FILL);
      print_string(FONT_CURSOR_RIGHT_FILL, ROW_VALUE_X2 + 1, y, COLOR_ACCENT, BG_NO_FILL);
    }
  }

  if (type == ROW_SUBMENU)
    print_string(FONT_CURSOR_RIGHT_FILL, ROW_VALUE_X2 + 1, y, (is_selected != 0) ? COLOR_ACCENT : COLOR_DIM_TEXT, BG_NO_FILL);

  cut_text(text, sizeof(text), label, label_width);
  print_string(text, ROW_LABEL_X, y, text_color, BG_NO_FILL);
}

void draw_menu_separator(u16 y)
{
  draw_box_fill(MENU_LIST_X + 4, y, MENU_LIST_X + MENU_LIST_WIDTH - 6, y, COLOR_PANEL);
}

// The lists that L and R change, over the first row

void draw_menu_tabs(const char **names, u32 num, u32 selected)
{
  const u16 y = MENU_LIST_Y - 2;
  u16 x = MENU_LIST_X + 17;
  u32 i;

  draw_box_fill(MENU_LIST_X, y - 1, MENU_LIST_X + 11, y + 12, COLOR_PANEL);
  print_string("L", MENU_LIST_X + 3, y, COLOR_KEY, BG_NO_FILL);

  for (i = 0; i < num; i++)
  {
    const u16 width = print_width(names[i]) * FONTWIDTH;

    print_string(names[i], x, y, (i == selected) ? COLOR_TITLE : COLOR_DIM_TEXT, BG_NO_FILL);

    if (i == selected)
      draw_box_fill(x, y + 12, x + width - 1, y + 13, COLOR_ACCENT);

    x += width + 14;
  }

  draw_box_fill(x - 9, y - 1, x + 2, y + 12, COLOR_PANEL);
  print_string("R", x - 6, y, COLOR_KEY, BG_NO_FILL);
}

void draw_menu_scroll_bar(u16 y, u32 first, u32 rows, u32 total)
{
  const u32 height = rows * MENU_ROW_HEIGHT;
  u32 bar;

  if (total <= rows)
    return;

  bar = (height * rows) / total;
  if (bar < 8)
    bar = 8;

  first = ((height - bar) * first) / (total - rows);

  draw_box_fill(226, y - 1, 228, y + height - 2, COLOR_PANEL);
  draw_box_fill(226, y - 1 + first, 228, y - 2 + first + bar, COLOR_ACCENT);
}

void draw_menu_image(u16 *image)
{
  draw_box_fill(MENU_PANEL_X1, MENU_IMAGE_Y - 1, MENU_PANEL_X2, MENU_IMAGE_Y + GBA_SCREEN_HEIGHT, COLOR_BAR);

  if (image != NULL)
    blit_to_screen(image, GBA_SCREEN_WIDTH, GBA_SCREEN_HEIGHT, MENU_IMAGE_X, MENU_IMAGE_Y);
}

// text can have three lines of 38 characters

void draw_menu_info(const char *title, const char *text)
{
  char line[84];

  draw_box_fill(MENU_PANEL_X1, MENU_INFO_Y1, MENU_PANEL_X2, MENU_INFO_Y2, COLOR_PANEL);

  cut_text(line, sizeof(line), title, 38);
  print_string(line, MENU_PANEL_X1 + 7, MENU_INFO_Y1 + 4, COLOR_TITLE, BG_NO_FILL);
  print_string(text, MENU_PANEL_X1 + 7, MENU_INFO_Y1 + 18, COLOR_TEXT, BG_NO_FILL);
}

// Returns where the next one goes

u16 draw_menu_key(u16 x, const char *key, const char *text)
{
  const u16 key_width = print_width(key) * FONTWIDTH;

  draw_box_fill(x, 256, x + key_width + 5, 269, COLOR_PANEL);
  print_string(key, x + 3, 257, COLOR_KEY, BG_NO_FILL);
  x += key_width + 11;
  print_string(text, x, 257, COLOR_TEXT, BG_NO_FILL);

  return x + (print_width(text) * FONTWIDTH) + 14;
}

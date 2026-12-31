/* ToadGBA - look of the menus
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 */

#ifndef MENU_DRAW_H
#define MENU_DRAW_H

#define COLOR_BG            COLOR15( 2,  4,  4)
#define COLOR_BAR           COLOR15( 1,  3,  2)   // top and bottom bars
#define COLOR_PANEL         COLOR15( 4,  7,  6)
#define COLOR_TEXT          COLOR15(25, 28, 26)
#define COLOR_DIM_TEXT      COLOR15(15, 19, 17)
#define COLOR_TITLE         COLOR15(31, 30, 27)   // also the selected row
#define COLOR_SELECTED_TEXT COLOR15( 3,  4,  4)
#define COLOR_ACCENT        COLOR15(28,  9,  7)
#define COLOR_KEY           COLOR15(29, 23, 10)
#define COLOR_FOLDER        COLOR_KEY

#define MENU_ROW_HEIGHT     (13)
#define MENU_GROUP_GAP      (7)
#define MENU_LIST_X         (8)
#define MENU_LIST_Y         (28)
#define MENU_LIST_WIDTH     (216)
#define MENU_TABS_HEIGHT    (17)

#define MENU_PANEL_X1       (231)
#define MENU_PANEL_X2       (472)
#define MENU_IMAGE_X        (232)
#define MENU_IMAGE_Y        (28)
#define MENU_INFO_Y1        (192)
#define MENU_INFO_Y2        (248)

// Buttons, as they are in the font
#define KEY_CIRCLE          "\x81\x9B"
#define KEY_CROSS           "\x81\x7E"
#define KEY_SQUARE          "\x81\xA0"
#define KEY_TRIANGLE        "\x81\xA2"
#define KEY_STAR            "\x81\x9A"
#define KEY_LEFT_RIGHT      FONT_CURSOR_LEFT FONT_CURSOR_RIGHT

typedef enum
{
  ROW_PLAIN,
  ROW_CHOICE,   // left and right change the value
  ROW_SUBMENU,
  ROW_FOLDER
} MENU_ROW_TYPE;

void draw_menu_frame(const char *path, const char *time, const char *battery, u16 battery_color);
void draw_menu_row(u16 y, const char *label, const char *value, MENU_ROW_TYPE type, u32 is_selected);
void draw_menu_separator(u16 y);
void draw_menu_tabs(const char **names, u32 num, u32 selected);
void draw_menu_scroll_bar(u16 y, u32 first, u32 rows, u32 total);
void draw_menu_image(u16 *image);
void draw_menu_info(const char *title, const char *text);
u16 draw_menu_key(u16 x, const char *key, const char *text);

#endif /* MENU_DRAW_H */

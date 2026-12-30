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

#ifndef GUI_H
#define GUI_H


extern char overlay_names[MAX_OVERLAYS][64];

extern char dir_roms[MAX_PATH];
extern char dir_save[MAX_PATH];
extern char dir_state[MAX_PATH];
extern char dir_cfg[MAX_PATH];
extern char dir_snap[MAX_PATH];
extern char dir_cheat[MAX_PATH];
extern char dir_overlay[MAX_PATH];

s32 load_file(const char **wildcards, char *result, char *default_dir_name);
void add_recent_game(const char *game_path);

s32 load_game_config_file(void);
s32 load_config_file(void);
void load_picture_config_file(void);
s32 save_config_file(void);

s32 load_dir_cfg(char *file_name);

u32 menu(void);

void action_loadstate(void);
void action_savestate(void);

void init_overlays_at_boot(void);
void create_cover_folder(void);

// What is seen while a game is being loaded. The game can be a path or a file of the
// current directory.
void show_loading_screen(const char *game);
void draw_loading_progress(u32 done, u32 total);
void free_loading_screen(void);

void load_recent_games(void);


#endif /* GUI_H */

/* unofficial gameplaySP kai
 *
 * Copyright (C) 2006 Exophase <exophase@gmail.com>
 * Copyright (C) 2007 takka <takka@tfact.net>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public Licens e as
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
#include "menu_draw.h"
#include "cover.h"
#include "version.h"
#include <pspiofilemgr.h>

#define GPSP_CONFIG_FILENAME  "toadgba.cfg"
#define FRAME_BLEND_CONFIG_ON 0x10
#define FRAME_BLEND_CONFIG_AUTO 0x20
#define GPSP_CONFIG_NUM       (34 + 16) // [0..33] options, [34..49] gamepad (moved: was buggy at 25+i overlapping brightness..grid)
#define GPSP_GAME_CONFIG_NUM  (7 + 16)

#define COLOR_BATT_NORMAL   COLOR_TEXT
#define COLOR_BATT_LOW      COLOR_ACCENT
#define COLOR_BATT_CHARG    COLOR15(16, 28, 18)

char dir_roms[MAX_PATH];
char dir_save[MAX_PATH];
char dir_state[MAX_PATH];
char dir_cfg[MAX_PATH];
char dir_snap[MAX_PATH];
char dir_cheat[MAX_PATH];//cheat
char dir_overlay[MAX_PATH];//overlay

u32 menu_cheat_page = 0;

// Overlay variables
char overlay_names[MAX_OVERLAYS][64] = {
  "None", "None", "None", "None", "None", 
  "None", "None", "None", "None", "None"
};
const char *overlay_name_options[MAX_OVERLAYS] = {
  overlay_names[0], overlay_names[1], overlay_names[2], overlay_names[3], overlay_names[4],
  overlay_names[5], overlay_names[6], overlay_names[7], overlay_names[8], overlay_names[9]
};
u32 num_overlays = 1; // Start with 1 for "None"
static u32 overlays_scanned = 0; // Flag to track if we've already scanned

// Recent games tracking system
#define MAX_RECENT_GAMES 5
static char recent_games[MAX_RECENT_GAMES][MAX_PATH];
static int num_recent_games = 0;

// Initialize overlays at emulator boot - called from main.c
void init_overlays_at_boot(void)
{
  u32 i;
  SceUID dir;
  SceIoDirent dirent;
  char *ext;
  
  /*FILE *debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "DEBUG: init_overlays_at_boot() called\n");
    fprintf(debug_log, "DEBUG: dir_overlay = '%s'\n", dir_overlay);
    fflush(debug_log);
    fclose(debug_log);
  }*/
  
  // Start with just "None"
  num_overlays = 1;
  
  // Try to open the overlays directory
  dir = sceIoDopen(dir_overlay);
  
  /*debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "DEBUG: sceIoDopen returned %d\n", dir);
    fflush(debug_log);
    fclose(debug_log);
  }*/
  
  if (dir >= 0)
  {
    // Scan for PNG files in the overlay directory
    while (sceIoDread(dir, &dirent) > 0 && num_overlays < MAX_OVERLAYS)
    {
      // Skip directories and hidden files
      if (!(dirent.d_stat.st_mode & FIO_SO_IFREG) || dirent.d_name[0] == '.')
        continue;
        
      // Check if it's an OVL file (or PNG for backwards compatibility)
      ext = strrchr(dirent.d_name, '.');
      if (ext && (strcasecmp(ext, ".ovl") == 0 || strcasecmp(ext, ".png") == 0))
      {
        /*debug_log = fopen("toadgba_debug.log", "a");
        if (debug_log) {
          fprintf(debug_log, "DEBUG: Found overlay: %s\n", dirent.d_name);
          fflush(debug_log);
          fclose(debug_log);
        }*/
        
        // Copy filename and remove extension for display
        strncpy(overlay_names[num_overlays], dirent.d_name, sizeof(overlay_names[num_overlays]) - 1);
        overlay_names[num_overlays][sizeof(overlay_names[num_overlays]) - 1] = '\0';
        
        // Remove .ovl or .png extension from display name
        char *dot = strrchr(overlay_names[num_overlays], '.');
        if (dot) *dot = '\0';
        
        // Pointer is already set up safely at compile time
        num_overlays++;
      }
    }
    
    sceIoDclose(dir);
  }
  
  /*debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "DEBUG: init_overlays_at_boot complete, found %u overlays\n", num_overlays);
    fflush(debug_log);
    fclose(debug_log);
  }*/
  
  // Mark as scanned
  overlays_scanned = 1;
  
  // Ensure option_overlay_selected is within bounds
  if (option_overlay_selected >= num_overlays)
  {
    option_overlay_selected = 0;
  }
  
}

// Forward declaration
static void overlay_changed(void);

// Empty function - overlays already loaded at boot
void scan_overlay_files(void)
{
  // Do nothing - overlays are cached from boot
}

// Called when overlay selection changes
static void overlay_changed(void)
{
  /*FILE *debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "overlay_changed: selected=%d, num_overlays=%d, name='%s'\n", 
            option_overlay_selected, num_overlays, 
            option_overlay_selected < num_overlays ? overlay_names[option_overlay_selected] : "INVALID");
    fclose(debug_log);
  }*/
  
  if (option_overlay_selected < num_overlays) {
    load_overlay(overlay_names[option_overlay_selected]);
    overlay_needs_update = 1;
  }
}

// Called when overlay enabled/disabled changes
static void overlay_enabled_changed(void)
{
  /*FILE *debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "overlay_enabled_changed: enabled=%d, selected=%d\n", 
            option_overlay_enabled, option_overlay_selected);
    fclose(debug_log);
  }*/
  
  if (option_overlay_enabled && option_overlay_selected > 0) {
    // Load the selected overlay
    load_overlay(overlay_names[option_overlay_selected]);
    overlay_needs_update = 1;
    
    // Apply overlay immediately
    apply_overlay_borders();
  } else {
    // Clear overlay when disabled and force screen refresh
    clear_overlay();
    force_screen_refresh(); // Clear any remaining overlay pixels
  }
}

// Called when X/Y offset changes - need to reapply overlay and regenerate display list
static void overlay_offset_changed(void)
{
  // Force complete screen refresh
  force_screen_refresh();
  
  // Mark overlay for re-rendering
  overlay_needs_update = 1;
  
  // Regenerate display list with new offset - THIS IS CRITICAL
  set_gba_resolution();
  
  // DEBUG: Log when offset changes
  /*FILE *debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    extern u32 option_overlay_offset_x, option_overlay_offset_y;
    fprintf(debug_log, "overlay_offset_changed: new offset X=%d Y=%d, set overlay_needs_update=1, called set_gba_resolution\n", 
            option_overlay_offset_x, option_overlay_offset_y);
    fclose(debug_log);
  }*/
}

// The memory card does not care about capital letters, and the same folder can have been
// written in two ways: roms in dir.ini and ROMs in the card

static u32 is_same_path(const char *a, const char *b)
{
  while (1)
  {
    while ((a[0] == '/') && (a[1] == '/'))
      a++;

    while ((b[0] == '/') && (b[1] == '/'))
      b++;

    if (tolower((u8)*a) != tolower((u8)*b))
      return 0;

    if (*a == 0)
      return 1;

    a++;
    b++;
  }
}

// Recent games tracking functions
void load_recent_games(void) {
  char recent_games_file[MAX_PATH];
  sprintf(recent_games_file, "%stoadgba_recent.txt", dir_cfg);
  
  for (int i = 0; i < MAX_RECENT_GAMES; i++) {
    recent_games[i][0] = '\0';
  }
  num_recent_games = 0;
  
  FILE *file = fopen(recent_games_file, "r");
  if (file) {
    char line[MAX_PATH];
    while (fgets(line, sizeof(line), file) && num_recent_games < MAX_RECENT_GAMES) {
      // Remove newline
      int len = strlen(line);
      if (len > 0 && line[len-1] == '\n') {
        line[len-1] = '\0';
      }
      
      // The old versions could save the same game twice
      int is_repeated = 0;
      for (int i = 0; i < num_recent_games; i++) {
        if (is_same_path(recent_games[i], line) != 0)
          is_repeated = 1;
      }

      if (is_repeated != 0)
        continue;

      // Copy to recent games array
      strcpy(recent_games[num_recent_games], line);
      num_recent_games++;
    }
    fclose(file);
  }
}

static void save_recent_games(void) {
  char recent_games_file[MAX_PATH];
  sprintf(recent_games_file, "%stoadgba_recent.txt", dir_cfg);
  
  FILE *file = fopen(recent_games_file, "w");
  if (file) {
    for (int i = 0; i < num_recent_games; i++) {
      fprintf(file, "%s\n", recent_games[i]);
    }
    fclose(file);
  }
}

void add_recent_game(const char *game_path) {
  if (!game_path || strlen(game_path) == 0) return;
  
  // Check if game already exists in recent list
  int existing_index = -1;
  for (int i = 0; i < num_recent_games; i++) {
    if (is_same_path(recent_games[i], game_path) != 0) {
      existing_index = i;
      break;
    }
  }
  
  if (existing_index >= 0) {
    // Move existing game to top
    char temp[MAX_PATH];
    strcpy(temp, recent_games[existing_index]);
    
    // Shift games down
    for (int i = existing_index; i > 0; i--) {
      strcpy(recent_games[i], recent_games[i-1]);
    }
    
    // Put game at top
    strcpy(recent_games[0], temp);
  } else {
    // Add new game at top
    // Shift existing games down
    for (int i = (num_recent_games < MAX_RECENT_GAMES ? num_recent_games : MAX_RECENT_GAMES - 1); i > 0; i--) {
      strcpy(recent_games[i], recent_games[i-1]);
    }
    
    // Add new game at top
    strcpy(recent_games[0], game_path);
    
    // Update count
    if (num_recent_games < MAX_RECENT_GAMES) {
      num_recent_games++;
    }
  }
  
  
  save_recent_games();
}

/*-----------------------------------------------------------------------------
  Favorite games: the paths that the user has marked, one in each line
-----------------------------------------------------------------------------*/

#define MAX_FAVORITE_GAMES 200
#define FAVORITES_FILENAME "toadgba_favorites.txt"

static char *favorite_games[MAX_FAVORITE_GAMES];
static u32 num_favorite_games = 0;

static u32 find_favorite_game(const char *path)
{
  u32 i;

  for (i = 0; i < num_favorite_games; i++)
  {
    if (is_same_path(favorite_games[i], path) != 0)
      break;
  }

  return i;
}

static u32 is_favorite_game(const char *path)
{
  return find_favorite_game(path) < num_favorite_games;
}

static u32 add_favorite_game(const char *path)
{
  char *copy;

  if ((path[0] == 0) || (num_favorite_games == MAX_FAVORITE_GAMES) || (is_favorite_game(path) != 0))
    return 0;

  copy = (char *)malloc(strlen(path) + 1);

  if (copy == NULL)
    return 0;

  strcpy(copy, path);
  favorite_games[num_favorite_games++] = copy;
  return 1;
}

static void load_favorite_games(void)
{
  static u32 is_loaded = 0;
  char line[MAX_PATH];
  FILE *file;

  if (is_loaded != 0)
    return;

  is_loaded = 1;
  sprintf(line, "%s" FAVORITES_FILENAME, dir_cfg);
  file = fopen(line, "r");

  if (file == NULL)
    return;

  while (fgets(line, sizeof(line), file) != NULL)
  {
    line[strcspn(line, "\r\n")] = 0;
    add_favorite_game(line);
  }

  fclose(file);
}

static void save_favorite_games(void)
{
  char path[MAX_PATH];
  FILE *file;
  u32 i;

  sprintf(path, "%s" FAVORITES_FILENAME, dir_cfg);
  scePowerLock(0);
  file = fopen(path, "w");

  if (file != NULL)
  {
    for (i = 0; i < num_favorite_games; i++)
      fprintf(file, "%s\n", favorite_games[i]);

    fclose(file);
  }

  scePowerUnlock(0);
}

static void change_favorite_game(const char *path)
{
  const u32 index = find_favorite_game(path);

  if (index < num_favorite_games)
  {
    free(favorite_games[index]);
    favorite_games[index] = favorite_games[--num_favorite_games];
  }
  else
  {
    add_favorite_game(path);
  }

  save_favorite_games();
}

u32 ALIGN_DATA gamepad_config_line_to_button[] =
{
 8,
 6,
 7,
 9,
 1,
 2,
 3,
 0,
 4,
 5,
 11,
 10,
};

u32 savestate_slot = 0;


void _flush_cache(void);

static s32 save_game_config_file(void);

static void update_status_string(char *time_str, char *batt_str, u16 *color_batt);
static void get_timestamp_string(char *buffer, u16 msg_id, ScePspDateTime *msg_time, int day_of_week);

static void get_savestate_info(char *filename, u16 *snapshot, char *timestamp);
static void get_savestate_filename(u32 slot, char *name_buffer);

static void get_snapshot_filename(char *name, const char *ext);
static void save_bmp(const char *path, u16 *screen_image);


void _flush_cache(void)
{
  invalidate_all_cache();
}


static s32 save_picture_config_file(void);
static void save_game_picture(void);
static void load_game_picture(void);

/*-----------------------------------------------------------------------------
  File browser
-----------------------------------------------------------------------------*/

typedef enum
{
  ENTRY_GAME,     // of the recent ones or the favorites
  ENTRY_PARENT,
  ENTRY_FOLDER,
  ENTRY_FILE
} FILE_ENTRY_TYPE;

typedef struct
{
  char *name;     // the whole path if it is ENTRY_GAME
  u32 size;
  u32 is_favorite;
  FILE_ENTRY_TYPE type;
} FileEntry;

typedef struct
{
  FileEntry *entry;
  u32 num;
  u32 allocated;
} FileList;

typedef enum
{
  TAB_GAMES,
  TAB_RECENT,
  TAB_FAVORITES,
  BROWSER_TABS
} BROWSER_TAB;

// The last one that was used
static u32 browser_tab = TAB_GAMES;

static s32 save_picture_config_file(void);

#define BROWSER_ROWS 17
#define BROWSER_ROWS_WITH_TABS 16
#define COVER_IDLE_FRAMES 5
#define COVER_FOLDER "Imgs"

static void add_file_entry(FileList *list, const char *name, u32 size, FILE_ENTRY_TYPE type)
{
  FileEntry *entry;

  if (list->num == list->allocated)
  {
    entry = (FileEntry *)realloc(list->entry, sizeof(FileEntry) * (list->allocated + 64));

    // Better a list with a part of the files than no list
    if (entry == NULL)
      return;

    list->entry = entry;
    list->allocated += 64;
  }

  entry = &list->entry[list->num];
  entry->name = (char *)malloc(strlen(name) + 1);

  if (entry->name == NULL)
    return;

  strcpy(entry->name, name);
  entry->size = size;
  entry->is_favorite = 0;
  entry->type = type;
  list->num++;
}

static void free_file_list(FileList *list)
{
  u32 i;

  for (i = 0; i < list->num; i++)
    free(list->entry[i].name);

  free(list->entry);
  memset(list, 0, sizeof(FileList));
}

static int sort_file_entries(const void *a, const void *b)
{
  const FileEntry *entry_a = (const FileEntry *)a;
  const FileEntry *entry_b = (const FileEntry *)b;

  if (entry_a->type != entry_b->type)
    return (int)entry_a->type - (int)entry_b->type;

  return strcasecmp(entry_a->name, entry_b->name);
}

static u32 is_root_directory(const char *path)
{
  const char *root = strstr(path, ":/");

  return (root == NULL) || (strlen(root) == 2);
}

// path ends in '/'

static void get_last_folder(const char *path, char *folder)
{
  const u32 length = strlen(path) - 1;
  u32 start = length;

  while ((start > 0) && (path[start - 1] != '/'))
    start--;

  if ((length - start) < MAX_FILE)
  {
    memcpy(folder, path + start, length - start);
    folder[length - start] = 0;
  }
}

// Read the current directory. Returns -1 if it is not possible.

static s32 read_file_list(FileList *list, const char *path, const char **wildcards, u32 is_rom)
{
  SceIoDirent file;
  SceUID directory;
  u32 i;

  if (is_root_directory(path) == 0)
    add_file_entry(list, "..", 0, ENTRY_PARENT);

  scePowerLock(0);
  directory = sceIoDopen(path);

  if (!FILE_CHECK_VALID(directory))
  {
    scePowerUnlock(0);
    return -1;
  }

  memset(&file, 0, sizeof(file));

  while (sceIoDread(directory, &file) > 0)
  {
    const char *ext = strrchr(file.d_name, '.');

    if (file.d_name[0] == '.')
      continue;

    if (FIO_S_ISDIR(file.d_stat.st_mode) != 0)
    {
      // The covers are not for playing
      if ((is_rom == 0) || (strcasecmp(file.d_name, COVER_FOLDER) != 0))
        add_file_entry(list, file.d_name, 0, ENTRY_FOLDER);
    }
    else if (ext != NULL)
    {
      for (i = 0; wildcards[i] != NULL; i++)
      {
        if (strcasecmp(ext, wildcards[i]) == 0)
        {
          add_file_entry(list, file.d_name, (u32)file.d_stat.st_size, ENTRY_FILE);
          break;
        }
      }
    }
  }

  sceIoDclose(directory);
  scePowerUnlock(0);

  qsort(list->entry, list->num, sizeof(FileEntry), sort_file_entries);
  return 0;
}

static int sort_games_by_name(const void *a, const void *b)
{
  const char *name_a = strrchr(((const FileEntry *)a)->name, '/');
  const char *name_b = strrchr(((const FileEntry *)b)->name, '/');

  if ((name_a == NULL) || (name_b == NULL))
    return 0;

  return strcasecmp(name_a, name_b);
}

static void read_game_list(FileList *list, u32 tab)
{
  u32 i;

  free_file_list(list);

  if (tab == TAB_RECENT)
  {
    for (i = 0; i < num_recent_games; i++)
      add_file_entry(list, recent_games[i], 0, ENTRY_GAME);
  }
  else
  {
    for (i = 0; i < num_favorite_games; i++)
      add_file_entry(list, favorite_games[i], 0, ENTRY_GAME);

    qsort(list->entry, list->num, sizeof(FileEntry), sort_games_by_name);
  }
}

// The whole path of a game. Returns 0 if the entry is not one.

static u32 get_game_path(const FileEntry *entry, const char *folder, char *path)
{
  if (entry->type == ENTRY_GAME)
    folder = "";
  else if (entry->type != ENTRY_FILE)
    return 0;

  return snprintf(path, MAX_PATH, "%s%s", folder, entry->name) < MAX_PATH;
}

static void mark_favorite_games(FileList *list, const char *folder)
{
  char path[MAX_PATH];
  u32 i;

  for (i = 0; (i < list->num); i++)
    list->entry[i].is_favorite = (num_favorite_games != 0) &&
     (get_game_path(&list->entry[i], folder, path) != 0) && (is_favorite_game(path) != 0);
}

static void remove_recent_game(u32 index)
{
  for (; (index + 1) < num_recent_games; index++)
    strcpy(recent_games[index], recent_games[index + 1]);

  recent_games[--num_recent_games][0] = '\0';
  save_recent_games();
}

static u32 file_exists(const char *path)
{
  SceIoStat status;

  memset(&status, 0, sizeof(status));
  return sceIoGetstat(path, &status) >= 0;
}

// What is known about a file, for the panel

static void get_file_info(const FileEntry *entry, u32 is_rom, char *title, char *text)
{
  const char *name = strrchr(entry->name, '/');
  char path[MAX_PATH];
  SceIoStat status;
  u32 size = entry->size;
  u32 length;

  name = (name != NULL) ? (name + 1) : entry->name;
  length = strlen(name);
  title[0] = text[0] = 0;

  if (entry->type == ENTRY_PARENT)
  {
    strcpy(title, MSG[MSG_BROWSER_PARENT]);
    return;
  }

  if ((is_rom != 0) && (entry->type != ENTRY_FOLDER) && (strrchr(name, '.') != NULL))
    length = strrchr(name, '.') - name;

  // The end of a long name goes to the next line
  snprintf(title, 39, "%.*s", (int)length, name);

  if (length > 38)
    snprintf(text, 41, "%.*s\n", (int)((length > 76) ? 38 : (length - 38)), name + 38);

  if (entry->type == ENTRY_FOLDER)
  {
    strcat(text, MSG[MSG_BROWSER_FOLDER]);
    return;
  }

  // Only the path is known
  if (entry->type == ENTRY_GAME)
  {
    memset(&status, 0, sizeof(status));

    if (sceIoGetstat(entry->name, &status) < 0)
    {
      strcat(text, MSG[MSG_BROWSER_MISSING]);
      return;
    }

    size = (u32)status.st_size;
  }

  if (size != 0)
  {
    char size_text[24];

    if (size >= (1024 * 1024))
      snprintf(size_text, sizeof(size_text), "%d MB", (int)((size + (512 * 1024)) >> 20));
    else
      snprintf(size_text, sizeof(size_text), "%d KB", (int)((size + 1023) >> 10));

    strcat(text, size_text);
    strcat(text, "\n");
  }

  if (is_rom != 0)
  {
    snprintf(path, sizeof(path), "%s%.*s.sav", dir_save, (int)length, name);
    strcat(text, MSG[(file_exists(path) != 0) ? MSG_BROWSER_SAVED : MSG_BROWSER_NOT_SAVED]);
  }
}

// So that nobody has to know its name

void create_cover_folder(void)
{
  char path[MAX_PATH + 8];

  sprintf(path, "%s" COVER_FOLDER, dir_roms);

  // It does nothing if the folder is there already
  sceIoMkdir(path, 0777);
}

// The cover of a game: name.png, in the folder Imgs that is next to it, next to the game
// itself, or in the Imgs of the main folder of games. The game can be a path or a file of
// the current directory.

static u32 load_cover(const char *game, u16 *screen, u32 (*must_stop)(void))
{
  u32 result;
  const char *name = strrchr(game, '/');
  const char *ext = strrchr(game, '.');
  char path[MAX_PATH];
  u32 folder_length;
  u32 name_length;

  name = (name != NULL) ? (name + 1) : game;
  folder_length = name - game;
  name_length = (ext > name) ? (u32)(ext - name) : strlen(name);

  if ((folder_length + name_length + 10) > MAX_PATH)
    return 0;

  sprintf(path, "%.*s" COVER_FOLDER "/%.*s.png", (int)folder_length, game, (int)name_length, name);

  result = load_png_image(path, screen, COLOR_BG, must_stop);

  if (result != 0)
    return result;

  sprintf(path, "%.*s.png", (int)(folder_length + name_length), game);
  result = load_png_image(path, screen, COLOR_BG, must_stop);

  if ((result != 0) || ((strlen(dir_roms) + name_length + 10) > MAX_PATH))
    return result;

  sprintf(path, "%s" COVER_FOLDER "/%.*s.png", dir_roms, (int)name_length, name);
  return load_png_image(path, screen, COLOR_BG, must_stop);
}

// The covers of the last games, and of the ones next to the selected one, that are loaded
// when nothing else is happening so they are ready before they are needed.

#define MAX_COVERS 5
#define COVER_FREE_MEMORY (256 * 1024)

typedef enum
{
  COVER_EMPTY,
  COVER_LOADED,
  COVER_MISSING
} COVER_STATE_TYPE;

typedef struct
{
  u16 *screen;
  u32 index;              // in the list
  COVER_STATE_TYPE state;
} CoverSlot;

static u32 cover_buttons;

// Stop loading if a button is pressed, or the list would not move until the end

static u32 is_new_button_pressed(void)
{
  SceCtrlData ctrl_data;

  sceCtrlPeekBufferPositive(&ctrl_data, 1);

  // The state of the memory stick and others are not buttons
  return ((ctrl_data.Buttons & 0xFFFF) & ~cover_buttons) != 0;
}

static u32 init_covers(CoverSlot *cover)
{
  u32 count;

  for (count = 0; count < MAX_COVERS; count++)
  {
    void *test = NULL;

    cover[count].screen = (u16 *)malloc(GBA_SCREEN_SIZE);
    cover[count].state = COVER_EMPTY;

    // One is enough if there is not much memory
    if ((cover[count].screen != NULL) && (count != 0))
      test = malloc(COVER_FREE_MEMORY);

    if ((cover[count].screen == NULL) || ((count != 0) && (test == NULL)))
    {
      free(cover[count].screen);
      cover[count].screen = NULL;
      break;
    }

    free(test);
  }

  return count;
}

static CoverSlot *find_cover(CoverSlot *cover, u32 count, u32 index)
{
  u32 i;

  for (i = 0; i < count; i++)
  {
    if ((cover[i].state != COVER_EMPTY) && (cover[i].index == index))
      return &cover[i];
  }

  return NULL;
}

// Load the cover of an entry instead of the one that is further from the selected one

static void load_cover_slot(CoverSlot *cover, u32 count, const FileList *list, u32 index, u32 selected)
{
  const FileEntry *entry = &list->entry[index];
  CoverSlot *slot = &cover[0];
  SceCtrlData ctrl_data;
  s32 distance = -1;
  u32 result = 0;
  u32 i;

  for (i = 0; i < count; i++)
  {
    const s32 slot_distance = (cover[i].state == COVER_EMPTY) ? 0x7FFFFFFF : abs((s32)cover[i].index - (s32)selected);

    if (slot_distance > distance)
    {
      distance = slot_distance;
      slot = &cover[i];
    }
  }

  slot->state = COVER_EMPTY;

  if ((entry->type == ENTRY_GAME) || (entry->type == ENTRY_FILE))
  {
    sceCtrlPeekBufferPositive(&ctrl_data, 1);
    cover_buttons = ctrl_data.Buttons;
    result = load_cover(entry->name, slot->screen, is_new_button_pressed);
  }

  if (result == COVER_STOPPED)
    return;

  slot->index = index;
  slot->state = (result != 0) ? COVER_LOADED : COVER_MISSING;
}

// What to load now: the selected one, or one that is near it if it is ready already. If the
// selected one has no cover the others may not have it either, and looking for a file that
// is not there also takes a while. Returns 0 if there is nothing.

static u32 get_cover_to_load(CoverSlot *cover, u32 count, u32 num, u32 selected, u32 *index)
{
  static const s8 near[MAX_COVERS] = { 0, 1, -1, 2, -2 };
  const CoverSlot *slot;
  u32 i;

  for (i = 0; i < count; i++)
  {
    slot = find_cover(cover, count, selected);

    if ((slot != NULL) && (slot->state == COVER_MISSING))
      return 0;

    *index = selected + near[i];

    if ((*index < num) && (find_cover(cover, count, *index) == NULL))
      return 1;
  }

  return 0;
}

/*----- Loading a game -----*/

#define LOADING_X     MENU_CENTER_X(GBA_SCREEN_WIDTH)
#define LOADING_Y     36
#define LOADING_BAR_Y 222
#define MENU_CENTER_X(width) ((PSP_SCREEN_WIDTH - (width)) / 2)

static u16 *loading_cover = NULL;
static COVER_STATE_TYPE loading_cover_state = COVER_EMPTY;

// The browser already has the cover of the game, or knows that there is none

static void keep_loading_cover(CoverSlot *slot)
{
  if (slot == NULL)
    return;

  loading_cover_state = slot->state;

  if (slot->state == COVER_LOADED)
  {
    loading_cover = slot->screen;
    slot->screen = NULL;
  }
}

void free_loading_screen(void)
{
  free(loading_cover);
  loading_cover = NULL;
  loading_cover_state = COVER_EMPTY;
}

static void draw_loading_text(const char *text, u16 y, u16 color)
{
  print_string(text, MENU_CENTER_X(print_width(text) * FONTWIDTH), y, color, BG_NO_FILL);
}

static void draw_loading_screen(const char *title)
{
  char time_str[40];
  char batt_str[40];
  u16 color_batt = COLOR_BATT_NORMAL;

  update_status_string(time_str, batt_str, &color_batt);
  draw_menu_frame("", time_str, batt_str, color_batt);

  draw_box_fill(LOADING_X - 1, LOADING_Y - 1, LOADING_X + GBA_SCREEN_WIDTH, LOADING_Y + GBA_SCREEN_HEIGHT, COLOR_BAR);

  if (loading_cover != NULL)
  {
    blit_to_screen(loading_cover, GBA_SCREEN_WIDTH, GBA_SCREEN_HEIGHT, LOADING_X, LOADING_Y);
  }
  else
  {
    print_string("     @ @", X_POS_CENTER, 98, COLOR15_GREEN, BG_NO_FILL);
    print_string("    (   )", X_POS_CENTER, 108, COLOR15_GREEN, BG_NO_FILL);
    print_string("   _) (_", X_POS_CENTER, 118, COLOR15_GREEN, BG_NO_FILL);
  }

  draw_loading_text(title, 204, COLOR_TITLE);
  draw_loading_text(MSG[MSG_LOADING_ROM], 233, COLOR_DIM_TEXT);
  draw_loading_progress(0, 1);
}

void show_loading_screen(const char *game)
{
  const char *name = strrchr(game, '/');
  const char *ext = strrchr(game, '.');
  char title[60];
  u32 length;

  name = (name != NULL) ? (name + 1) : game;
  length = (ext > name) ? (u32)(ext - name) : strlen(name);
  snprintf(title, sizeof(title), "%.*s", (int)length, name);

  if (loading_cover_state == COVER_EMPTY)
  {
    loading_cover = (u16 *)malloc(GBA_SCREEN_SIZE);

    if ((loading_cover != NULL) && (load_cover(game, loading_cover, NULL) == 0))
    {
      free(loading_cover);
      loading_cover = NULL;
    }
  }

  // In the two buffers, so that only the bar has to be drawn later
  draw_loading_screen(title);
  flip_screen(1);
  draw_loading_screen(title);
}

void draw_loading_progress(u32 done, u32 total)
{
  const u32 width = ((u64)done * GBA_SCREEN_WIDTH) / total;

  draw_box_fill(LOADING_X, LOADING_BAR_Y, LOADING_X + GBA_SCREEN_WIDTH - 1, LOADING_BAR_Y + 4, COLOR_PANEL);

  if (width != 0)
    draw_box_fill(LOADING_X, LOADING_BAR_Y, LOADING_X + width - 1, LOADING_BAR_Y + 4, COLOR_ACCENT);
}

static void draw_file_browser(const FileList *list, u32 selected, u32 first, const char *path, const char *title, const char *info, u16 *cover, u32 is_folder_mode, u32 is_rom)
{
  static char time_str[40];
  static char batt_str[40];
  static u16 color_batt = COLOR_BATT_NORMAL;
  static u32 counter = 0;
  const char *confirm = (option_button_mapping == 0) ? KEY_CIRCLE : KEY_CROSS;
  const char *cancel  = (option_button_mapping == 0) ? KEY_CROSS : KEY_CIRCLE;
  char text[MAX_PATH + 8];
  const char *tab_name[BROWSER_TABS] = { MSG[MSG_KEY_GAMES], MSG[MSG_BROWSER_RECENT], MSG[MSG_BROWSER_FAVORITES] };
  const u32 rows = (is_rom != 0) ? BROWSER_ROWS_WITH_TABS : BROWSER_ROWS;
  const u16 list_y = MENU_LIST_Y + ((is_rom != 0) ? MENU_TABS_HEIGHT : 0);
  const FILE_ENTRY_TYPE type = (list->num != 0) ? list->entry[selected].type : ENTRY_FILE;
  u32 length = strlen(path);
  u16 x = 10;
  u32 i;

  if ((counter++ % 30) == 0)
    update_status_string(time_str, batt_str, &color_batt);

  // The end of the path is the interesting part
  if ((is_rom != 0) && (browser_tab != TAB_GAMES))
    snprintf(text, sizeof(text), "/ %s", tab_name[browser_tab]);
  else if (length > 30)
    snprintf(text, sizeof(text), "/ ..%s", path + (length - 28));
  else
    snprintf(text, sizeof(text), "/ %s", path);

  draw_menu_frame(text, time_str, batt_str, color_batt);

  if (is_rom != 0)
    draw_menu_tabs(tab_name, BROWSER_TABS, browser_tab);

  for (i = 0; (i < rows) && ((first + i) < list->num); i++)
  {
    const FileEntry *entry = &list->entry[first + i];
    const u16 y = list_y + (i * MENU_ROW_HEIGHT);
    const u32 is_selected = ((first + i) == selected);

    const char *name = (entry->type == ENTRY_GAME) ? strrchr(entry->name, '/') : NULL;

    snprintf(text, sizeof(text), "%s%s", (entry->is_favorite != 0) ? KEY_STAR " " : "", (name != NULL) ? (name + 1) : entry->name);

    if ((is_rom != 0) && ((entry->type == ENTRY_GAME) || (entry->type == ENTRY_FILE)))
    {
      char *ext = strrchr(text, '.');

      if (ext != NULL)
        *ext = 0;
    }

    draw_menu_row(y, text, NULL, ((entry->type == ENTRY_PARENT) || (entry->type == ENTRY_FOLDER)) ? ROW_FOLDER : ROW_PLAIN, is_selected);
  }

  if (list->num == 0)
    print_string(MSG[(is_rom == 0) || (browser_tab == TAB_GAMES) ? MSG_BROWSER_EMPTY :
     ((browser_tab == TAB_RECENT) ? MSG_BROWSER_NO_RECENT : MSG_BROWSER_NO_FAVORITES)], MENU_LIST_X + 8, list_y, COLOR_DIM_TEXT, BG_NO_FILL);

  if (cover != NULL)
    blit_to_screen(cover, GBA_SCREEN_WIDTH, GBA_SCREEN_HEIGHT, MENU_IMAGE_X, MENU_IMAGE_Y);

  draw_menu_scroll_bar(list_y, first, rows, list->num);
  draw_menu_info(title, info);

  x = draw_menu_key(x, confirm, MSG[((type == ENTRY_PARENT) || (type == ENTRY_FOLDER)) ? MSG_KEY_OPEN : MSG_KEY_SELECT]);

  if ((is_rom != 0) && (list->num != 0) && ((type == ENTRY_GAME) || (type == ENTRY_FILE)))
    x = draw_menu_key(x, KEY_TRIANGLE, MSG[MSG_KEY_FAVORITE]);

  if ((is_rom == 0) || (browser_tab == TAB_GAMES))
    x = draw_menu_key(x, KEY_SQUARE, MSG[MSG_KEY_PARENT]);

  x = draw_menu_key(x, cancel, MSG[(is_folder_mode != 0) ? MSG_KEY_USE_FOLDER : MSG_KEY_BACK]);
  x = draw_menu_key(x, (is_rom != 0) ? KEY_LEFT_RIGHT : "L R", MSG[MSG_KEY_PAGE]);

  // PSP controller - hold
  if (get_pad_input(PSP_CTRL_HOLD) != 0)
    print_string(FONT_KEY_ICON, 404, 257, COLOR15_YELLOW, BG_NO_FILL);
}

// Choose a file with one of the extensions of wildcards. Without extensions, the current
// directory at the end is what the user chose. Returns 0 if there is a file, or -1.

s32 load_file(const char **wildcards, char *result, char *default_dir_name)
{
  FileList folder_list = { NULL, 0, 0 };
  FileList game_list = { NULL, 0, 0 };
  char path[MAX_PATH] = "";
  char game_path[MAX_PATH];
  char title[80];
  char info[160];
  char last_folder[MAX_FILE] = "";
  const u32 is_folder_mode = (wildcards == NULL) || (wildcards[0] == NULL);
  u32 is_rom = 0;
  s32 return_value = 1;
  CoverSlot cover[MAX_COVERS];
  CoverSlot *kept_cover = NULL;
  u32 cover_count = 0;
  const u32 old_tab = browser_tab;
  u32 folder_selected = 0;
  u32 must_read_folder = 1;
  u32 rows = BROWSER_ROWS;
  u32 i;

  for (i = 0; (is_folder_mode == 0) && (wildcards[i] != NULL); i++)
  {
    if (strcasecmp(wildcards[i], ".gba") == 0)
      is_rom = 1;
  }

  if (default_dir_name != NULL)
    chdir(default_dir_name);

  if (is_rom != 0)
  {
    rows = BROWSER_ROWS_WITH_TABS;
    load_favorite_games();

    if (((browser_tab == TAB_RECENT) && (num_recent_games == 0)) || ((browser_tab == TAB_FAVORITES) && (num_favorite_games == 0)))
      browser_tab = TAB_GAMES;

    // Without memory there are no covers
    cover_count = init_covers(cover);
  }

  if (cover_count != 0)
    set_cpu_clock(PSP_CLOCK_333);

  while (return_value == 1)
  {
    const u32 is_folder_tab = (is_rom == 0) || (browser_tab == TAB_GAMES);
    FileList *list = (is_folder_tab != 0) ? &folder_list : &game_list;
    u32 selected = 0;
    u32 first = 0;
    u32 described = ~0u;
    u32 idle_frames = 0;
    u32 repeat = 1;

    if ((is_folder_tab != 0) && (must_read_folder != 0))
    {
      must_read_folder = 0;
      free_file_list(list);

      if (getcwd(path, MAX_PATH - 1) == NULL)
      {
        return_value = -1;
        break;
      }

      if ((path[0] == 0) || (path[strlen(path) - 1] != '/'))
        strcat(path, "/");

      if (read_file_list(list, path, wildcards, is_rom) < 0)
      {
        return_value = -1;
        break;
      }

      // The folder that we come from, or something that is not the way back
      for (i = 0; (i < list->num) && (last_folder[0] != 0); i++)
      {
        if ((list->entry[i].type == ENTRY_FOLDER) && (strcasecmp(list->entry[i].name, last_folder) == 0))
          selected = i;
      }

      if ((selected == 0) && (list->num > 1) && (list->entry[0].type == ENTRY_PARENT))
      {
        selected = 1;

        // Better a game, if there are some
        for (i = 1; (i < list->num) && (is_rom != 0) && (last_folder[0] == 0); i++)
        {
          if (list->entry[i].type == ENTRY_FILE)
          {
            selected = i;
            break;
          }
        }
      }

      last_folder[0] = 0;
    }
    else if (is_folder_tab != 0)
    {
      // The same list as before
      selected = folder_selected;
    }
    else
    {
      read_game_list(list, browser_tab);
    }

    if (is_rom != 0)
      mark_favorite_games(list, path);

    if (selected >= rows)
      first = selected - (rows / 2);

    title[0] = info[0] = 0;

    // They were of another list
    for (i = 0; i < cover_count; i++)
      cover[i].state = COVER_EMPTY;

    while (repeat != 0)
    {
      FileEntry *entry;
      const CoverSlot *slot;
      GUI_ACTION_TYPE action;
      u32 page;

      if ((described != selected) && (list->num != 0))
      {
        get_file_info(&list->entry[selected], is_rom, title, info);
        described = selected;
        idle_frames = 0;
      }

      // Not while the list is moving, because it takes a while
      if ((list->num != 0) && (++idle_frames >= COVER_IDLE_FRAMES))
      {
        u32 index;

        if (get_cover_to_load(cover, cover_count, list->num, selected, &index) != 0)
          load_cover_slot(cover, cover_count, list, index, selected);
      }

      slot = find_cover(cover, cover_count, selected);

      draw_file_browser(list, selected, first, path, title, info,
       ((slot != NULL) && (slot->state == COVER_LOADED)) ? slot->screen : NULL, is_folder_mode, is_rom);

      __draw_volume_status(1);
      flip_screen(1);

      action = get_gui_input();

      switch (action)
      {
        case CURSOR_DOWN:
          if (list->num != 0)
            selected = (selected + 1) % list->num;
          break;

        case CURSOR_UP:
          if (list->num != 0)
            selected = (selected + list->num - 1) % list->num;
          break;

        case CURSOR_LTRIGGER:
        case CURSOR_RTRIGGER:
          if (is_rom != 0)
          {
            if (is_folder_tab != 0)
              folder_selected = selected;

            browser_tab = (browser_tab + ((action == CURSOR_RTRIGGER) ? 1 : (BROWSER_TABS - 1))) % BROWSER_TABS;
            repeat = 0;
            break;
          }

          if (action == CURSOR_LTRIGGER)
          {
            selected = (selected > (rows - 1)) ? (selected - (rows - 1)) : 0;
            break;
          }

          // fall through

        case CURSOR_RIGHT:
          page = selected + (rows - 1);
          selected = (page < list->num) ? page : ((list->num != 0) ? (list->num - 1) : 0);
          break;

        case CURSOR_LEFT:
          selected = (selected > (rows - 1)) ? (selected - (rows - 1)) : 0;
          break;

        case CURSOR_SELECT:
          if (list->num == 0)
            break;

          entry = &list->entry[selected];

          if (entry->type == ENTRY_FILE)
          {
            strcpy(result, entry->name);
            return_value = 0;
          }
          else if (entry->type == ENTRY_GAME)
          {
            if (file_exists(entry->name) != 0)
            {
              strcpy(result, entry->name);
              return_value = 0;
            }
            else if (browser_tab == TAB_RECENT)
            {
              // It is not there anymore: read the list again without it
              remove_recent_game(selected);
            }
            else
            {
              // Only the user removes a favorite. The file may come back.
              break;
            }
          }
          else
          {
            if (entry->type == ENTRY_PARENT)
              get_last_folder(path, last_folder);

            chdir(entry->name);
            must_read_folder = 1;
          }

          if (return_value == 0)
            kept_cover = find_cover(cover, cover_count, selected);

          repeat = 0;
          break;

        case CURSOR_BACK:
          if ((is_folder_tab != 0) && (is_root_directory(path) == 0))
          {
            get_last_folder(path, last_folder);
            chdir("..");
            must_read_folder = 1;
            repeat = 0;
          }
          break;

        case CURSOR_EXIT:
          return_value = -1;
          repeat = 0;
          break;

        case CURSOR_FAVORITE:
          // It stays in the list, so that a mistake can be undone
          if ((is_rom != 0) && (list->num != 0) && (get_game_path(&list->entry[selected], path, game_path) != 0))
          {
            change_favorite_game(game_path);
            mark_favorite_games(list, path);
          }
          break;

        case CURSOR_DEFAULT:
        case CURSOR_NONE:
          break;
      }

      // Keep the selected file in the screen
      if (selected < first)
        first = selected;
      else if (selected >= (first + rows))
        first = selected - (rows - 1);
    }

  }

  free_file_list(&folder_list);
  free_file_list(&game_list);

  if (browser_tab != old_tab)
    save_picture_config_file();

  if (cover_count != 0)
    set_cpu_clock(PSP_CLOCK_222);

  if (return_value == 0)
    keep_loading_cover(kept_cover);

  for (i = 0; i < cover_count; i++)
    free(cover[i].screen);

  return return_value;
}


static void get_savestate_info(char *filename, u16 *snapshot, char *timestamp)
{
  SceUID savestate_file;
  char savestate_path[MAX_PATH];

  sprintf(savestate_path, "%s%s", dir_state, filename);

  scePowerLock(0);

  FILE_OPEN(savestate_file, savestate_path, READ);

  if (FILE_CHECK_VALID(savestate_file))
  {
    u64 savestate_tick_utc;
    u64 savestate_tick_local;

    ScePspDateTime savestate_time = { 0 };

    if (snapshot != NULL)
      FILE_READ(savestate_file, snapshot, GBA_SCREEN_SIZE);
    else
      FILE_SEEK(savestate_file, GBA_SCREEN_SIZE, SEEK_SET);

    FILE_READ_VARIABLE(savestate_file, savestate_tick_utc);

    FILE_CLOSE(savestate_file);

    sceRtcConvertUtcToLocalTime(&savestate_tick_utc, &savestate_tick_local);
    sceRtcSetTick(&savestate_time, &savestate_tick_local);
    int day_of_week = sceRtcGetDayOfWeek(savestate_time.year, savestate_time.month, savestate_time.day);

    get_timestamp_string(timestamp, MSG_STATE_MENU_DATE_FMT_0, &savestate_time, day_of_week);
  }
  else
  {
    if (snapshot != NULL)
    {
      memset(snapshot, 0, GBA_SCREEN_SIZE);
		print_string_ext(MSG[MSG_STATE_MENU_STATE_NONE], X_POS_CENTER, 74, COLOR15_WHITE, BG_NO_FILL, snapshot, GBA_SCREEN_WIDTH);
    }

    sprintf(timestamp, "%s", MSG[(date_format == 0) ? MSG_STATE_MENU_DATE_NONE_0 : MSG_STATE_MENU_DATE_NONE_1]);
  }

  scePowerUnlock(0);
}

static void get_savestate_filename(u32 slot, char *name_buffer)
{
  char savestate_ext[16];

  sprintf(savestate_ext, "_%d.svs", (int)slot);
  change_ext(gamepak_filename, name_buffer, savestate_ext);
}


void action_loadstate(void)
{
  char savestate_filename[MAX_FILE];

  // No game loaded — nothing to load into
  if (gamepak_filename[0] == '\0') return;

  // Free overlay memory to ensure enough RAM for load operation
  pause_overlay_for_saveload();
  
  get_savestate_filename(savestate_slot, savestate_filename);
  load_state(savestate_filename);
  
  // Restore overlay after load completes
  resume_overlay_after_saveload();
}

void action_savestate(void)
{
  char savestate_filename[MAX_FILE];
  u16 *current_screen;

  // No game loaded — nothing to save
  if (gamepak_filename[0] == '\0') return;

  // Guard: ensure save directory is accessible before attempting save
  // A missing or unwritable dir_state is a common cause of blue screen crashes
  if (dir_state[0] != '\0') {
    SceUID test_dir = sceIoDopen(dir_state);
    if (test_dir < 0) {
      // Try to create it; if that also fails, bail out gracefully
      if (sceIoMkdir(dir_state, 0777) < 0) {
        return;  // Can't save — silent fail is better than a crash
      }
    } else {
      sceIoDclose(test_dir);
    }
  }

  current_screen = copy_screen();
  if (!current_screen) return;  // Allocation failure — avoid NULL dereference crash

  // Free overlay memory to ensure enough RAM for save operation
  pause_overlay_for_saveload();
  
  get_savestate_filename(savestate_slot, savestate_filename);
  save_state(savestate_filename, current_screen);

  free(current_screen);
  
  // Restore overlay after save completes
  resume_overlay_after_saveload();
}


// Save a single key=value line to dir.ini, updating if already present.
// Non-nested static function — safe to call from nested functions on PSP/MIPS.
static void save_dir_ini_entry(const char *ini_key, const char *new_dir)
{
  char ini_path[MAX_PATH];
  sprintf(ini_path, "%sdir.ini", main_path);

  // Read existing lines (max 16)
  char lines[16][256];
  int nlines = 0;
  FILE *f = fopen(ini_path, "r");
  if (f) {
    while (nlines < 15 && fgets(lines[nlines], 256, f))
      nlines++;
    fclose(f);
  }

  // Update matching key or append
  u8 found = 0;
  char line[256], var[256], val[256];
  for (int k = 0; k < nlines; k++) {
    // parse_config_line() cuts the line it is given, so work on a copy
    strcpy(line, lines[k]);
    if (parse_config_line(line, var, val) != -1 &&
        strcasecmp(var, ini_key) == 0) {
      snprintf(lines[k], 256, "%s = %s\n", ini_key, new_dir);
      found = 1;
      break;
    }
  }
  if (!found && nlines < 15)
    snprintf(lines[nlines++], 256, "%s = %s\n", ini_key, new_dir);

  f = fopen(ini_path, "w");
  if (f) {
    for (int k = 0; k < nlines; k++)
      fputs(lines[k], f);
    fclose(f);
  }
}

/*-----------------------------------------------------------------------------
  Menu
-----------------------------------------------------------------------------*/

// Nothing here is a function inside another one: a pointer to such a function needs
// code in the stack, that crashes the PSP now and then.

typedef enum
{
  ACTION_NONE,
  ACTION_LOAD_STATE,
  ACTION_SAVE_STATE,
  ACTION_STATE_SLOT,
  ACTION_STATE_FILE,
  ACTION_LOAD_GAME,
  ACTION_RETURN,
  ACTION_RESET,
  ACTION_QUIT,
  ACTION_LOAD_CHEATS,
  ACTION_CAPTURE,
  ACTION_DEFAULTS,
  ACTION_DIR_ROMS,
  ACTION_DIR_SAVE,
  ACTION_DIR_STATE,
  ACTION_DIR_CHEAT,
  ACTION_DIR_SNAP
} MENU_ACTION;

typedef struct _MenuType MenuType;

typedef struct
{
  const char *text;           // with the format of the value, if it has one
  u32 help;
  u32 *value;
  s32 min;
  u32 num_values;
  u32 step;
  u32 is_centered;            // show the steps from the middle: -20 to +20, 0 is normal
  const char **value_names;   // NULL if the value is a number
  void (*changed)(void);
  MenuType *sub_menu;
  MENU_ACTION action;
  u32 new_group;              // draw a line above
} MenuOptionType;

struct _MenuType
{
  MenuOptionType *options;
  u32 num_options;
};

#define CHOICE(text, help, value, names, changed)                             \
  { MSG[text], help, value, 0, sizeof(names) / sizeof(names[0]), 1, 0, names, changed, NULL, ACTION_NONE, 0 }
#define NUMBER(text, help, value, max, changed)                               \
  { MSG[text], help, value, 0, (max) + 1, 1, 0, NULL, changed, NULL, ACTION_NONE, 0 }
#define SLIDER(text, help, value, min, max, step, changed)                    \
  { MSG[text], help, (u32 *)value, min, (((max) - (min)) / (step)) + 1, step, 0, NULL, changed, NULL, ACTION_NONE, 0 }
#define LEVEL(text, help, value, min, max, step, changed)                    \
  { MSG[text], help, (u32 *)value, min, (((max) - (min)) / (step)) + 1, step, 1, NULL, changed, NULL, ACTION_NONE, 0 }
#define SUBMENU(text, help, menu)                                             \
  { MSG[text], help, NULL, 0, 0, 1, 0, NULL, NULL, &menu, ACTION_NONE, 0 }
#define ACTION(text, help, action)                                            \
  { MSG[text], help, NULL, 0, 0, 1, 0, NULL, NULL, NULL, action, 0 }

#define MENU_OPTIONS_MAX 16
#define MENU_LEVELS_MAX  8

static MenuOptionType main_options[MENU_OPTIONS_MAX];
static MenuOptionType picture_options[MENU_OPTIONS_MAX];
static MenuOptionType balance_options[MENU_OPTIONS_MAX];
static MenuOptionType speed_options[MENU_OPTIONS_MAX];
static MenuOptionType controls_options[MENU_OPTIONS_MAX];
static MenuOptionType buttons_options[MENU_OPTIONS_MAX];
static MenuOptionType analog_options[MENU_OPTIONS_MAX];
static MenuOptionType shortcuts_options[MENU_OPTIONS_MAX];
static MenuOptionType saving_options[MENU_OPTIONS_MAX];
static MenuOptionType states_options[MENU_OPTIONS_MAX];
static MenuOptionType cheats_options[MENU_OPTIONS_MAX];
static MenuOptionType overlay_options[MENU_OPTIONS_MAX];
static MenuOptionType system_options[MENU_OPTIONS_MAX];
static MenuOptionType folders_options[MENU_OPTIONS_MAX];

static MenuType main_menu     = { main_options, 0 };
static MenuType picture_menu  = { picture_options, 0 };
static MenuType balance_menu  = { balance_options, 0 };
static MenuType speed_menu    = { speed_options, 0 };
static MenuType controls_menu = { controls_options, 0 };
static MenuType buttons_menu  = { buttons_options, 0 };
static MenuType analog_menu   = { analog_options, 0 };
static MenuType shortcuts_menu = { shortcuts_options, 0 };
static MenuType saving_menu   = { saving_options, 0 };
static MenuType states_menu   = { states_options, 0 };
static MenuType cheats_menu   = { cheats_options, 0 };
static MenuType overlay_menu  = { overlay_options, 0 };
static MenuType system_menu   = { system_options, 0 };
static MenuType folders_menu  = { folders_options, 0 };

static struct
{
  MenuType *menu;
  u32 option;
} menu_level[MENU_LEVELS_MAX];

static u32 menu_depth;
static u32 menu_just_opened;

static u32 menu_repeat;
static u32 menu_has_changes;        // of the options
static u32 menu_return_value;
static u32 menu_has_no_game;

static u32 menu_language;
static u32 menu_state_action;       // 0 = load, 1 = save
static u32 menu_picture_preset;
static u32 menu_picture_size;
static u32 menu_preview_is_old;
static const char *menu_notice;     // instead of the help, until the next button

static u16 *current_screen = NULL;  // what the game was showing
static u16 *source_screen  = NULL;  // the same without the color options
static u16 *preview_screen = NULL;  // state or picture preview
static s32 preview_slot;            // the state in preview_screen, or -1

static char menu_game_title[MAX_FILE];
static char state_text[10][44];
static char cheat_text[MAX_CHEATS][100];
static char folder_text[5][100];
static char filename_buffer[MAX_PATH];

/*----- Picture options -----*/

// From the one that most people want to the one that needs another option

typedef enum
{
  PICTURE_SIZE_FULL,
  PICTURE_SIZE_150,
  PICTURE_SIZE_ORIGINAL,
  PICTURE_SIZE_STRETCH,
  PICTURE_SIZE_4_3,
  PICTURE_SIZE_FILL,
  PICTURE_SIZE_CUSTOM,
  PICTURE_SIZES
} PICTURE_SIZE;

static const struct
{
  u8 scale;
  u8 aspect_ratio;
} picture_size[PICTURE_SIZES] =
{
  { SCALED_USER,   0 },
  { SCALED_X15_GU, 0 },
  { SCALED_NONE,   0 },
  { SCALED_NONE,   2 },
  { SCALED_NONE,   3 },
  { SCALED_NONE,   1 },
  { SCALED_USER,   0 }
};

// A preset also puts the levels of the colors in their place, except brightness
typedef struct
{
  u8 filter;
  u8 grid;
  u8 frame_blend;
  u8 color;
  u8 brightness;
} PicturePreset;

// The first one is for any other combination. The screens of the consoles have the
// grid that can be seen in them, and more brightness to make up for its lines.
static const PicturePreset picture_preset[] =
{
  { 0, 0, 0, 0, 0 },
  { FILTER_SHARP_BILINEAR, 0, 2, COLOR_PROFILE_OFF, 100 },
  { FILTER_SHARP_BILINEAR, 2, 2, COLOR_PROFILE_GBA, 108 },
  { FILTER_SHARP_BILINEAR, 1, 2, COLOR_PROFILE_SP, 108 },
  { FILTER_SHARP_BILINEAR, 1, 2, COLOR_PROFILE_MICRO, 110 },
  { FILTER_BILINEAR,       0, 0, COLOR_PROFILE_OFF, 100 }
};

#define PICTURE_PRESETS (sizeof(picture_preset) / sizeof(picture_preset[0]))

static void update_picture_menu(void)
{
  const u32 are_levels_normal = (option_contrast == COLOR_LEVEL_DEFAULT) && (option_saturation == COLOR_LEVEL_DEFAULT) &&
   (option_temperature == 0) && (option_color_r == COLOR_LEVEL_DEFAULT) && (option_color_g == COLOR_LEVEL_DEFAULT) &&
   (option_color_b == COLOR_LEVEL_DEFAULT);
  u32 i;

  if (option_aspect_ratio != 0)
    menu_picture_size = (option_aspect_ratio == 1) ? PICTURE_SIZE_FILL : ((option_aspect_ratio == 2) ? PICTURE_SIZE_STRETCH : PICTURE_SIZE_4_3);
  else if (option_screen_scale == SCALED_NONE)
    menu_picture_size = PICTURE_SIZE_ORIGINAL;
  else if (option_screen_scale != SCALED_USER)
    menu_picture_size = PICTURE_SIZE_150;
  else if ((option_screen_mag != SCREEN_MAG_FULL) || (menu_picture_size != PICTURE_SIZE_CUSTOM))
    menu_picture_size = (option_screen_mag == SCREEN_MAG_FULL) ? PICTURE_SIZE_FULL : PICTURE_SIZE_CUSTOM;

  menu_picture_preset = 0;

  for (i = 1; i < PICTURE_PRESETS; i++)
  {
    if ((option_screen_filter == picture_preset[i].filter) && (option_grid == picture_preset[i].grid) &&
        (option_frame_blend == picture_preset[i].frame_blend) && (option_color_profile == picture_preset[i].color) &&
        (option_brightness == picture_preset[i].brightness) && (are_levels_normal != 0))
      menu_picture_preset = i;
  }

  menu_preview_is_old = 1;
}

static void picture_preset_changed(void)
{
  const PicturePreset *preset = &picture_preset[menu_picture_preset];

  if (menu_picture_preset == 0)
    return;

  option_screen_filter    = preset->filter;
  option_grid             = preset->grid;
  option_frame_blend      = preset->frame_blend;
  option_color_profile    = preset->color;
  reset_color_levels();
  option_brightness       = preset->brightness;

  update_color_table();
  update_picture_menu();
}

static void picture_size_changed(void)
{
  option_aspect_ratio = picture_size[menu_picture_size].aspect_ratio;

  if (option_aspect_ratio == 0)
    option_screen_scale = picture_size[menu_picture_size].scale;

  if (menu_picture_size == PICTURE_SIZE_FULL)
    option_screen_mag = SCREEN_MAG_FULL;

  update_picture_menu();
}

static void picture_zoom_changed(void)
{
  option_aspect_ratio = 0;
  option_screen_scale = SCALED_USER;
  menu_picture_size = PICTURE_SIZE_CUSTOM;
  update_picture_menu();
}

/*----- Picture of a game -----*/

// A game can have its own picture options. While it is in use, the ones of all the games
// wait here. The light of the screen is always the same for all.

typedef struct
{
  u32 id;
  u32 is_used;
  u32 option[14];
} PictureSettings;

#define GAME_PICTURE_ID 0x31504754  // TGP1

static u32 * const picture_option[14] =
{
  &option_screen_scale, &option_screen_mag, &option_screen_filter, &option_aspect_ratio, &option_grid,
  &option_frame_blend, &option_color_profile, &option_brightness, &option_contrast, &option_saturation,
  (u32 *)&option_temperature, &option_color_r, &option_color_g, &option_color_b
};

static PictureSettings all_games_picture;
static PictureSettings game_picture;
static u32 picture_scope = 0;     // 0 = all games, 1 = this game
static u32 has_game_picture = 0;

static void copy_picture_options(PictureSettings *settings)
{
  u32 i;

  for (i = 0; i < 14; i++)
    settings->option[i] = *picture_option[i];
}

static void set_picture_options(const PictureSettings *settings)
{
  u32 i;

  for (i = 0; i < 14; i++)
    *picture_option[i] = settings->option[i];

  // They can come from a damaged file
  option_screen_scale  %= 4;
  option_screen_filter %= 4;
  option_aspect_ratio  %= 4;
  option_grid          %= GRID_MAX + 1;
  option_frame_blend   %= 3;

  if ((option_screen_mag < 50) || (option_screen_mag > 200))
    option_screen_mag = SCREEN_MAG_FULL;

  check_color_options();
  update_color_table();
}

static void picture_scope_changed(void)
{
  if (gamepak_filename[0] == 0)
  {
    picture_scope = 0;
    menu_notice = MSG[MSG_NO_GAME];
    return;
  }

  if (picture_scope != 0)
  {
    copy_picture_options(&all_games_picture);

    // It starts with the ones of all, or with the ones that it had
    if (has_game_picture != 0)
      set_picture_options(&game_picture);
  }
  else
  {
    copy_picture_options(&game_picture);
    has_game_picture = 1;
    set_picture_options(&all_games_picture);
  }

  update_picture_menu();
}

static void get_game_picture_path(char *path)
{
  char filename[MAX_FILE];

  change_ext(gamepak_filename, filename, ".pic");
  sprintf(path, "%s%s", dir_cfg, filename);
}

static void save_game_picture(void)
{
  char path[MAX_PATH];
  SceUID file;

  if (picture_scope != 0)
  {
    copy_picture_options(&game_picture);
    has_game_picture = 1;
  }

  if ((gamepak_filename[0] == 0) || (has_game_picture == 0))
    return;

  game_picture.id = GAME_PICTURE_ID;
  game_picture.is_used = picture_scope;

  get_game_picture_path(path);
  FILE_OPEN(file, path, WRITE);

  if (FILE_CHECK_VALID(file))
  {
    FILE_WRITE(file, &game_picture, sizeof(game_picture));
    FILE_CLOSE(file);
  }
}

// Also puts back the options of all the games if the last one had its own

static void load_game_picture(void)
{
  char path[MAX_PATH];
  SceUID file;

  if (picture_scope != 0)
    set_picture_options(&all_games_picture);

  picture_scope = 0;
  has_game_picture = 0;

  get_game_picture_path(path);
  FILE_OPEN(file, path, READ);

  if (!FILE_CHECK_VALID(file))
    return;

  memset(&game_picture, 0, sizeof(game_picture));
  FILE_READ(file, &game_picture, sizeof(game_picture));
  FILE_CLOSE(file);

  if (game_picture.id != GAME_PICTURE_ID)
    return;

  has_game_picture = 1;

  if (game_picture.is_used != 0)
  {
    copy_picture_options(&all_games_picture);
    set_picture_options(&game_picture);
    picture_scope = 1;
  }
}

static void picture_colors_changed(void)
{
  update_color_table();
  update_picture_menu();
}

static void backlight_changed(void)
{
  if (update_backlight() == 0)
    menu_notice = MSG[MSG_NOTICE_BACKLIGHT];
}

static void restore_defaults(void)
{
  picture_scope = 0;
  has_game_picture = 0;

  if (gamepak_filename[0] != 0)
  {
    char path[MAX_PATH];

    get_game_picture_path(path);
    sceIoRemove(path);
  }

  menu_picture_size          = PICTURE_SIZE_FULL;
  option_screen_scale        = SCALED_USER;
  option_screen_mag          = SCREEN_MAG_FULL;
  option_screen_filter       = FILTER_SHARP_BILINEAR;
  psp_fps_debug              = 0;
  option_frameskip_type      = FRAMESKIP_SMART;
  option_frameskip_value     = 3;
  option_clock_speed         = PSP_CLOCK_AUTO;
  option_sound_volume        = 10;
  option_stack_optimize      = 1;
  option_sprite_limit        = 0;
  option_boot_mode           = 0;
  option_update_backup       = 1;
  option_screen_capture_format = 0;
  option_enable_analog       = 0;
  option_analog_sensitivity  = 4;
  option_language            = 1;
  option_aspect_ratio        = 0;
  option_compatibility_mode  = 0;
  option_frame_blend         = 2;
  option_grid                = GRID_DEFAULT;
  option_button_mapping      = 0;
  option_shortcuts           = 1;
  option_shortcut_triangle   = SHORTCUT_FAST_FORWARD;
  option_shortcut_square     = SHORTCUT_FPS;
  option_resume_on_boot      = 0;
  option_auto_save_state     = 0;

  set_default_colors();
  update_color_table();

  option_backlight = BACKLIGHT_SYSTEM;
  update_backlight();
  update_picture_menu();
}

/*----- Options -----*/

static void update_cheats_menu(void)
{
  u32 i;

  for (i = 0; i < MAX_CHEATS; i++)
  {
    if (i >= num_cheats)
      snprintf(cheat_text[i], sizeof(cheat_text[i]), MSG[MSG_CHEAT_EMPTY], (int)(i + 1));
    else
      snprintf(cheat_text[i], sizeof(cheat_text[i]), "%2d. %s", (int)(i + 1), cheats[i].cheat_name);
  }

  for (i = 0; i < 10; i++)
  {
    const u32 cheat = (10 * menu_cheat_page) + i;

    cheats_options[i].text  = cheat_text[cheat];
    cheats_options[i].value = (cheat < num_cheats) ? &(cheats[cheat].cheat_active) : NULL;
  }
}

static void update_folders_menu(void)
{
  const char *folder[5] = { dir_roms, dir_save, dir_state, dir_cheat, dir_snap };
  u32 i;

  for (i = 0; i < 5; i++)
  {
    const u32 length = strlen(folder[i]);
    const u32 is_long = (length > 18);

    snprintf(folder_text[i], sizeof(folder_text[i]), "%s : %s%s", MSG[MSG_FOLDER_ROMS + i],
     (is_long != 0) ? ".." : "", folder[i] + ((is_long != 0) ? (length - 18) : 0));
    folders_options[i].text = folder_text[i];
  }
}

#define SET_MENU(name, ...)                                                   \
{                                                                             \
  const MenuOptionType list[] = { __VA_ARGS__ };                              \
  memcpy(name##_options, list, sizeof(list));                                 \
  name##_menu.num_options = sizeof(list) / sizeof(list[0]);                   \
}                                                                             \

// The texts are the ones of the current language, so do this again if it changes

static void build_menus(void)
{
  static const char *yes_no[2], *on_off[2], *scope[2], *frame_blend[3], *grid[4], *filter[4], *color[COLOR_PROFILE_COUNT];
  static const char *size[PICTURE_SIZES], *preset[PICTURE_PRESETS], *frameskip[4], *backup[2], *language[2];
  static const char *button[20], *shortcut[SHORTCUTS];
  static const char *backlight[BACKLIGHT_MAX + 1] = { NULL, "1", "2", "3", "4", "5", "6", "7", "8", "9", "10" };
  static const char *confirm_button[] = { KEY_CIRCLE, KEY_CROSS };
  static const char *clock_speed[] = { "222 MHz", "266 MHz", "300 MHz", "333 MHz", "Auto" };
  static const char *image_format[] = { "PNG", "BMP" };
  static const char *volume[] = { "0%", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%" };
  u32 i;

  #define SET_NAMES(names, first)                                             \
  for (i = 0; i < (sizeof(names) / sizeof(names[0])); i++)                    \
    names[i] = MSG[first + i];                                                \

  SET_NAMES(yes_no, MSG_NO)
  SET_NAMES(on_off, MSG_OFF)
  SET_NAMES(scope, MSG_SCOPE_ALL)
  SET_NAMES(frame_blend, MSG_BLEND_OFF)
  SET_NAMES(grid, MSG_GRID_OFF)
  SET_NAMES(filter, MSG_FILTER_OFF)
  SET_NAMES(color, MSG_COLOR_OFF)
  SET_NAMES(size, MSG_SIZE_FULL)
  SET_NAMES(preset, MSG_PRESET_CUSTOM)
  SET_NAMES(frameskip, MSG_FRAMESKIP_AUTO)
  SET_NAMES(backup, MSG_BACKUP_EXIT)
  SET_NAMES(language, MSG_LANGUAGE_SPANISH)
  SET_NAMES(button, MSG_BUTTON_UP)

  shortcut[SHORTCUT_FAST_FORWARD] = MSG[MSG_BUTTON_FAST_FORWARD];
  shortcut[SHORTCUT_FPS]          = MSG[MSG_BUTTON_FPS];
  shortcut[SHORTCUT_LOAD_STATE]   = MSG[MSG_BUTTON_LOAD_STATE];
  shortcut[SHORTCUT_SAVE_STATE]   = MSG[MSG_BUTTON_SAVE_STATE];
  shortcut[SHORTCUT_MENU]         = MSG[MSG_BUTTON_MENU];
  shortcut[SHORTCUT_NONE]         = MSG[MSG_BUTTON_NONE];

  backlight[0] = MSG[MSG_BACKLIGHT_SYSTEM];

  SET_MENU(main,
    ACTION(MSG_MENU_CONTINUE, MSG_HELP_CONTINUE, ACTION_RETURN),
    NUMBER(MSG_MENU_LOAD_STATE, MSG_HELP_LOAD_STATE, &savestate_slot, 9, NULL),
    NUMBER(MSG_MENU_SAVE_STATE, MSG_HELP_SAVE_STATE, &savestate_slot, 9, NULL),
    SUBMENU(MSG_MENU_STATES, MSG_HELP_STATES, states_menu),
    ACTION(MSG_MENU_LOAD_GAME, MSG_HELP_LOAD_GAME, ACTION_LOAD_GAME),
    SUBMENU(MSG_MENU_PICTURE, MSG_HELP_PICTURE, picture_menu),
    CHOICE(MSG_MENU_VOLUME, MSG_HELP_VOLUME, &option_sound_volume, volume, NULL),
    SUBMENU(MSG_MENU_SPEED, MSG_HELP_SPEED, speed_menu),
    SUBMENU(MSG_MENU_CONTROLS, MSG_HELP_CONTROLS, controls_menu),
    SUBMENU(MSG_MENU_SAVING, MSG_HELP_SAVING, saving_menu),
    SUBMENU(MSG_MENU_CHEATS, MSG_HELP_CHEATS, cheats_menu),
    SUBMENU(MSG_MENU_OVERLAY, MSG_HELP_OVERLAY, overlay_menu),
    SUBMENU(MSG_MENU_SYSTEM, MSG_HELP_SYSTEM, system_menu),
    ACTION(MSG_MENU_RESET, MSG_HELP_RESET, ACTION_RESET),
    ACTION(MSG_MENU_QUIT, MSG_HELP_QUIT, ACTION_QUIT))

  main_options[1].action = ACTION_LOAD_STATE;
  main_options[2].action = ACTION_SAVE_STATE;
  main_options[5].new_group = 1;
  main_options[13].new_group = 1;

  // Only in the games with a solar sensor, after the volume
  if (gpio_sensor == GPIO_SENSOR_SOLAR)
  {
    const MenuOptionType sun = NUMBER(MSG_MENU_SUN, MSG_HELP_SUN, &solar_sensor_level, SOLAR_LEVELS - 1, NULL);

    memmove(main_options + 8, main_options + 7, (main_menu.num_options - 7) * sizeof(MenuOptionType));
    main_options[7] = sun;
    main_menu.num_options++;
  }

  SET_MENU(picture,
    CHOICE(MSG_PICTURE_SCOPE, MSG_HELP_SCOPE, &picture_scope, scope, picture_scope_changed),
    CHOICE(MSG_PICTURE_PRESET, MSG_HELP_PRESET, &menu_picture_preset, preset, picture_preset_changed),
    CHOICE(MSG_PICTURE_SIZE, MSG_HELP_SIZE, &menu_picture_size, size, picture_size_changed),
    SLIDER(MSG_PICTURE_ZOOM, MSG_HELP_ZOOM, &option_screen_mag, 50, 200, 1, picture_zoom_changed),
    CHOICE(MSG_PICTURE_FILTER, MSG_HELP_FILTER, &option_screen_filter, filter, update_picture_menu),
    CHOICE(MSG_PICTURE_GRID, MSG_HELP_GRID, &option_grid, grid, update_picture_menu),
    CHOICE(MSG_PICTURE_BLEND, MSG_HELP_BLEND, &option_frame_blend, frame_blend, update_picture_menu),
    CHOICE(MSG_PICTURE_BACKLIGHT, MSG_HELP_BACKLIGHT, &option_backlight, backlight, backlight_changed),
    CHOICE(MSG_PICTURE_COLOR, MSG_HELP_COLOR, &option_color_profile, color, picture_colors_changed),
    LEVEL(MSG_PICTURE_BRIGHTNESS, MSG_HELP_BRIGHTNESS, &option_brightness, COLOR_LEVEL_MIN, COLOR_LEVEL_MAX, COLOR_LEVEL_STEP, picture_colors_changed),
    LEVEL(MSG_PICTURE_CONTRAST, MSG_HELP_CONTRAST, &option_contrast, COLOR_LEVEL_MIN, COLOR_LEVEL_MAX, COLOR_LEVEL_STEP, picture_colors_changed),
    LEVEL(MSG_PICTURE_SATURATION, MSG_HELP_SATURATION, &option_saturation, SATURATION_LEVEL_MIN, SATURATION_LEVEL_MAX, SATURATION_LEVEL_STEP, picture_colors_changed),
    LEVEL(MSG_PICTURE_TEMPERATURE, MSG_HELP_TEMPERATURE, &option_temperature, TEMPERATURE_MIN, TEMPERATURE_MAX, 1, picture_colors_changed),
    SUBMENU(MSG_PICTURE_BALANCE, MSG_HELP_BALANCE, balance_menu))

  picture_options[1].new_group = 1;
  picture_options[2].new_group = 1;
  picture_options[8].new_group = 1;

  SET_MENU(balance,
    LEVEL(MSG_BALANCE_RED, MSG_HELP_BALANCE, &option_color_r, COLOR_LEVEL_MIN, COLOR_LEVEL_MAX, COLOR_LEVEL_STEP, picture_colors_changed),
    LEVEL(MSG_BALANCE_GREEN, MSG_HELP_BALANCE, &option_color_g, COLOR_LEVEL_MIN, COLOR_LEVEL_MAX, COLOR_LEVEL_STEP, picture_colors_changed),
    LEVEL(MSG_BALANCE_BLUE, MSG_HELP_BALANCE, &option_color_b, COLOR_LEVEL_MIN, COLOR_LEVEL_MAX, COLOR_LEVEL_STEP, picture_colors_changed))

  SET_MENU(speed,
    CHOICE(MSG_SPEED_FRAMESKIP, MSG_HELP_FRAMESKIP, &option_frameskip_type, frameskip, NULL),
    NUMBER(MSG_SPEED_FRAMESKIP_VALUE, MSG_HELP_FRAMESKIP_VALUE, &option_frameskip_value, 9, NULL),
    CHOICE(MSG_SPEED_CLOCK, MSG_HELP_CLOCK, &option_clock_speed, clock_speed, NULL),
    CHOICE(MSG_SPEED_FPS, MSG_HELP_FPS, &psp_fps_debug, on_off, NULL),
    CHOICE(MSG_SPEED_COMPATIBILITY, MSG_HELP_COMPATIBILITY, &option_compatibility_mode, on_off, NULL),
    CHOICE(MSG_SPEED_STACK, MSG_HELP_STACK, &option_stack_optimize, on_off, NULL),
    CHOICE(MSG_SPEED_SPRITE_LIMIT, MSG_HELP_SPRITE_LIMIT, &option_sprite_limit, on_off, NULL))

  speed_options[4].new_group = 1;

  SET_MENU(controls,
    SUBMENU(MSG_CONTROLS_BUTTONS, MSG_HELP_BUTTONS, buttons_menu),
    SUBMENU(MSG_CONTROLS_SHORTCUTS, MSG_HELP_SHORTCUTS, shortcuts_menu),
    SUBMENU(MSG_CONTROLS_ANALOG, MSG_HELP_ANALOG, analog_menu),
    CHOICE(MSG_CONTROLS_CONFIRM, MSG_HELP_CONFIRM, &option_button_mapping, confirm_button, NULL))

  SET_MENU(shortcuts,
    CHOICE(MSG_SHORTCUTS_USE, MSG_HELP_SHORTCUTS_USE, &option_shortcuts, yes_no, NULL),
    CHOICE(MSG_SHORTCUTS_TRIANGLE, MSG_HELP_SHORTCUT, &option_shortcut_triangle, shortcut, NULL),
    CHOICE(MSG_SHORTCUTS_SQUARE, MSG_HELP_SHORTCUT, &option_shortcut_square, shortcut, NULL))

  shortcuts_options[1].new_group = 1;

  buttons_menu.num_options = 12;
  analog_menu.num_options = 6;

  for (i = 0; i < 16; i++)
  {
    MenuOptionType *option = (i < 12) ? &buttons_options[i] : &analog_options[i - 10];
    const MenuOptionType assignment = CHOICE(MSG_PAD_UP + i, MSG_HELP_ASSIGN,
     gamepad_config_map + ((i < 12) ? gamepad_config_line_to_button[i] : i), button, NULL);

    *option = assignment;
  }

  {
    const MenuOptionType list[] =
    {
      CHOICE(MSG_ANALOG_ENABLE, MSG_HELP_ANALOG_ENABLE, &option_enable_analog, yes_no, NULL),
      NUMBER(MSG_ANALOG_SENSITIVITY, MSG_HELP_ANALOG_SENSITIVITY, &option_analog_sensitivity, 9, NULL)
    };

    memcpy(analog_options, list, sizeof(list));
    analog_options[2].new_group = 1;
  }

  SET_MENU(saving,
    CHOICE(MSG_SAVING_RESUME, MSG_HELP_RESUME, &option_resume_on_boot, yes_no, NULL),
    CHOICE(MSG_SAVING_AUTO_STATE, MSG_HELP_AUTO_STATE, &option_auto_save_state, yes_no, NULL),
    CHOICE(MSG_SAVING_BACKUP, MSG_HELP_BACKUP, &option_update_backup, backup, NULL))

  states_menu.num_options = 11;

  for (i = 0; i < 10; i++)
  {
    const MenuOptionType slot = { state_text[i], MSG_HELP_STATE_SLOT, &menu_state_action, 0, 2, 1, 0, NULL, NULL, NULL, ACTION_STATE_SLOT, 0 };

    states_options[i] = slot;
  }

  {
    const MenuOptionType file = ACTION(MSG_STATES_FILE, MSG_HELP_STATES_FILE, ACTION_STATE_FILE);

    states_options[10] = file;
    states_options[10].new_group = 1;
  }

  cheats_menu.num_options = 12;

  for (i = 0; i < 10; i++)
  {
    const MenuOptionType cheat = { NULL, MSG_HELP_CHEAT, NULL, 0, 2, 1, 0, on_off, NULL, NULL, ACTION_NONE, 0 };

    cheats_options[i] = cheat;
  }

  {
    const MenuOptionType list[] =
    {
      NUMBER(MSG_CHEATS_PAGE, MSG_HELP_CHEATS_PAGE, &menu_cheat_page, MAX_CHEATS_PAGE - 1, update_cheats_menu),
      ACTION(MSG_CHEATS_FILE, MSG_HELP_CHEATS_FILE, ACTION_LOAD_CHEATS)
    };

    memcpy(cheats_options + 10, list, sizeof(list));
    cheats_options[10].new_group = 1;
  }

  update_cheats_menu();

  SET_MENU(overlay,
    CHOICE(MSG_OVERLAY_IMAGE, MSG_HELP_OVERLAY_IMAGE, &option_overlay_selected, overlay_name_options, overlay_changed),
    CHOICE(MSG_OVERLAY_ENABLE, MSG_HELP_OVERLAY_ENABLE, &option_overlay_enabled, on_off, overlay_enabled_changed),
    NUMBER(MSG_OVERLAY_X, MSG_HELP_OVERLAY_POSITION, &option_overlay_offset_x, 240, overlay_offset_changed),
    NUMBER(MSG_OVERLAY_Y, MSG_HELP_OVERLAY_POSITION, &option_overlay_offset_y, 112, overlay_offset_changed))

  overlay_options[0].num_values = num_overlays;

  SET_MENU(system,
    CHOICE(MSG_SYSTEM_LANGUAGE, MSG_HELP_LANGUAGE, &option_language, language, NULL),
    CHOICE(MSG_SYSTEM_BOOT_BIOS, MSG_HELP_BOOT_BIOS, &option_boot_mode, yes_no, NULL),
    SUBMENU(MSG_SYSTEM_FOLDERS, MSG_HELP_FOLDERS, folders_menu),
    CHOICE(MSG_SYSTEM_CAPTURE, MSG_HELP_CAPTURE, &option_screen_capture_format, image_format, NULL),
    ACTION(MSG_SYSTEM_DEFAULTS, MSG_HELP_DEFAULTS, ACTION_DEFAULTS))

  system_options[3].action = ACTION_CAPTURE;
  system_options[4].new_group = 1;

  SET_MENU(folders,
    ACTION(MSG_FOLDER_ROMS, MSG_HELP_FOLDER, ACTION_DIR_ROMS),
    ACTION(MSG_FOLDER_SAVE, MSG_HELP_FOLDER, ACTION_DIR_SAVE),
    ACTION(MSG_FOLDER_STATE, MSG_HELP_FOLDER, ACTION_DIR_STATE),
    ACTION(MSG_FOLDER_CHEAT, MSG_HELP_FOLDER, ACTION_DIR_CHEAT),
    ACTION(MSG_FOLDER_SNAP, MSG_HELP_FOLDER, ACTION_DIR_SNAP))

  update_folders_menu();
  menu_language = option_language;
}

/*----- Navigation -----*/

static void open_menu(MenuType *menu)
{
  if (menu_depth < (MENU_LEVELS_MAX - 1))
    menu_depth++;

  menu_level[menu_depth].menu = menu;
  menu_level[menu_depth].option = 0;
  menu_just_opened = 1;
}

static void close_menu(void)
{
  if (menu_depth != 0)
  {
    menu_depth--;
    menu_just_opened = 1;
  }
  else if (menu_has_no_game == 0)
  {
    menu_repeat = 0;
  }
}

/*----- Actions -----*/

static void free_menu_screens(void)
{
  free(preview_screen);
  free(source_screen);
  free(current_screen);
  preview_screen = source_screen = current_screen = NULL;
}

static void close_gamepak(void)
{
  // It is the same without a game, except for the options that were only of the last one
  if (picture_scope != 0)
  {
    set_picture_options(&all_games_picture);
    picture_scope = 0;
    update_picture_menu();
  }

  has_game_picture = 0;
  gamepak_filename[0] = 0;
  menu_game_title[0] = 0;
  menu_has_no_game = 1;

  memset(current_screen, 0x00, GBA_SCREEN_SIZE);
  print_string_ext(MSG[MSG_NO_GAME], X_POS_CENTER, 74, COLOR_TITLE, BG_NO_FILL, current_screen, GBA_SCREEN_WIDTH);

  // Black and white, the color options can stay
  if (source_screen != NULL)
    memcpy(source_screen, current_screen, GBA_SCREEN_SIZE);

  menu_preview_is_old = 1;
}

static void reopen_gamepak_file(void)
{
  u32 i;

  for (i = 0; i < 5; i++)
  {
    FILE_OPEN(gamepak_file_large, gamepak_filename_raw, READ);

    if (FILE_CHECK_VALID(gamepak_file_large))
      return;

    sceKernelDelayThread(500 * 1000);
  }

  free_menu_screens();
  error_msg(MSG[MSG_ERR_OPEN_GAMEPACK], CONFIRMATION_QUIT);
  quit();
}

static void read_state_text(u32 slot, u16 *screen)
{
  char date[40];

  get_savestate_filename(slot, filename_buffer);
  get_savestate_info(filename_buffer, screen, date);
  snprintf(state_text[slot], sizeof(state_text[slot]), "%d : %s", (int)slot, date);
}

static void load_game(void)
{
  const char *file_ext[] = { ".zip", ".gba", ".bin", ".agb", ".gbz", NULL };
  char full_game_path[MAX_PATH];

  save_game_config_file();

  if (menu_has_no_game == 0)
    update_backup_immediately();

  if (load_file(file_ext, filename_buffer, dir_roms) != 0)
    return;

  const s32 load_result = load_gamepak(filename_buffer);

  if (load_result < 0)
  {
    clear_screen(COLOR32_BLACK);
    error_msg(MSG[(load_result == LOAD_ERROR_ZIP_SIZE) ? MSG_ERR_ZIP_SIZE : MSG_ERR_LOAD_GAMEPACK], CONFIRMATION_CONT);
    close_gamepak();
    return;
  }

  // The path of a recent game is complete. The others are in the current directory.
  if ((filename_buffer[0] == '/') || (strstr(filename_buffer, ":/") != NULL))
  {
    strcpy(full_game_path, filename_buffer);
  }
  else if (getcwd(full_game_path, MAX_PATH) != NULL)
  {
    if (full_game_path[strlen(full_game_path) - 1] != '/')
      strcat(full_game_path, "/");

    strcat(full_game_path, filename_buffer);
  }
  else
  {
    sprintf(full_game_path, "%s/%s", dir_roms, filename_buffer);
  }

  add_recent_game(full_game_path);

  // Clear what the last game left before loading the state
  reset_gba();

  if (option_auto_save_state != 0)
    load_auto_resume_state();

  reg[CHANGED_PC_STATUS] = 1;
  menu_return_value = 1;
  menu_repeat = 0;
}

static void load_cheats(void)
{
  const char *file_ext[] = { ".cht", NULL };
  char load_filename[MAX_FILE];
  u32 i;

  if (load_file(file_ext, load_filename, dir_cheat) == -1)
    return;

  for (i = 0; i < MAX_CHEATS; i++)
  {
    cheats[i].cheat_active = 0;
    cheats[i].cheat_name[0] = '\0';
  }

  add_cheats(load_filename);
  update_cheats_menu();
}

static void choose_folder(char *folder, const char *ini_key)
{
  const char *no_ext[] = { NULL };
  char path[MAX_PATH];

  // Wherever the user ends is the folder
  load_file(no_ext, path, folder);

  if (getcwd(path, MAX_PATH) == NULL)
    return;

  if ((path[0] != 0) && (path[strlen(path) - 1] != '/'))
    strcat(path, "/");

  strcpy(folder, path);
  save_dir_ini_entry(ini_key, path);
  update_folders_menu();
}

static void save_screen_capture(void)
{
  if (menu_has_no_game != 0)
    return;

  scePowerLock(0);
  set_cpu_clock(PSP_CLOCK_333);

  if (option_screen_capture_format != 0)
  {
    get_snapshot_filename(filename_buffer, "bmp");
    save_bmp(filename_buffer, current_screen);
  }
  else
  {
    get_snapshot_filename(filename_buffer, "png");
    save_png(filename_buffer, current_screen);
  }

  set_cpu_clock(PSP_CLOCK_222);
  scePowerUnlock(0);

  menu_notice = MSG[MSG_NOTICE_CAPTURE];
}

static void run_state_action(u32 is_save)
{
  if (menu_has_no_game != 0)
    return;

  get_savestate_filename(savestate_slot, filename_buffer);

  if (is_save != 0)
    save_state(filename_buffer, current_screen);
  else
    load_state(filename_buffer);

  menu_return_value = 1;
  menu_repeat = 0;
}

static void run_menu_action(MENU_ACTION action)
{
  switch (action)
  {
    case ACTION_LOAD_STATE:
      if (menu_has_no_game == 0)
      {
        action_loadstate();
        menu_repeat = 0;
      }
      break;

    case ACTION_SAVE_STATE:
      if (menu_has_no_game == 0)
      {
        action_savestate();
        menu_repeat = 0;
      }
      break;

    case ACTION_STATE_SLOT:
      run_state_action(menu_state_action);
      break;

    case ACTION_STATE_FILE:
    {
      const char *file_ext[] = { ".svs", NULL };

      if ((load_file(file_ext, filename_buffer, dir_state) == 0) && (menu_has_no_game == 0))
      {
        load_state(filename_buffer);
        menu_return_value = 1;
        menu_repeat = 0;
      }
      break;
    }

    case ACTION_LOAD_GAME:
      load_game();
      break;

    case ACTION_RETURN:
      if (menu_has_no_game == 0)
        menu_repeat = 0;
      break;

    case ACTION_RESET:
      if (menu_has_no_game == 0)
      {
        reset_gba();
        reg[CHANGED_PC_STATUS] = 1;
        menu_return_value = 1;
        menu_repeat = 0;
      }
      break;

    case ACTION_QUIT:
      free_menu_screens();
      quit();
      break;

    case ACTION_LOAD_CHEATS:
      load_cheats();
      break;

    case ACTION_CAPTURE:
      save_screen_capture();
      break;

    case ACTION_DEFAULTS:
      restore_defaults();
      menu_has_changes = 1;
      break;

    case ACTION_DIR_ROMS:
      choose_folder(dir_roms, "rom_directory");
      create_cover_folder();
      break;

    case ACTION_DIR_SAVE:
      choose_folder(dir_save, "save_directory");
      break;

    case ACTION_DIR_STATE:
      choose_folder(dir_state, "save_state_directory");
      break;

    case ACTION_DIR_CHEAT:
      choose_folder(dir_cheat, "cheat_directory");
      break;

    case ACTION_DIR_SNAP:
      choose_folder(dir_snap, "snapshot_directory");
      break;

    case ACTION_NONE:
      break;
  }
}

/*----- Drawing -----*/

static void draw_analog_pad_range(void)
{
  #define PAD_RANGE (255 >> 1)
  #define BASE_X (MENU_IMAGE_X + ((GBA_SCREEN_WIDTH  - PAD_RANGE) >> 1))
  #define BASE_Y (MENU_IMAGE_Y + ((GBA_SCREEN_HEIGHT - PAD_RANGE) >> 1))

  SceCtrlData ctrl_data;
  char print_buffer[40];
  u32 near = 20 + (option_analog_sensitivity * 10);
  u32 far = 255 - near;
  u32 lx, ly;

  sceCtrlPeekBufferPositive(&ctrl_data, 1);
  lx = ctrl_data.Lx;
  ly = ctrl_data.Ly;

  draw_box_alpha(MENU_IMAGE_X, MENU_IMAGE_Y, MENU_IMAGE_X + GBA_SCREEN_WIDTH - 1, MENU_IMAGE_Y + GBA_SCREEN_HEIGHT - 1, 0xBF000000);

  sprintf(print_buffer, "X %3d  Y %3d", (int)lx, (int)ly);
  print_string(print_buffer, MENU_IMAGE_X + 6, MENU_IMAGE_Y + 2, COLOR15_WHITE, BG_NO_FILL);

  if (lx < near)
    print_string(FONT_CURSOR_LEFT, BASE_X - (FONTWIDTH << 1), BASE_Y + ((PAD_RANGE - FONTHEIGHT) >> 1), COLOR15_WHITE, BG_NO_FILL);

  if (lx > far)
    print_string(FONT_CURSOR_RIGHT, BASE_X + PAD_RANGE, BASE_Y + ((PAD_RANGE - FONTHEIGHT) >> 1), COLOR15_WHITE, BG_NO_FILL);

  if (ly < near)
    print_string(FONT_CURSOR_UP, BASE_X + (PAD_RANGE >> 1) - FONTWIDTH, BASE_Y - FONTHEIGHT, COLOR15_WHITE, BG_NO_FILL);

  if (ly > far)
    print_string(FONT_CURSOR_DOWN, BASE_X + (PAD_RANGE >> 1) - FONTWIDTH, BASE_Y + PAD_RANGE, COLOR15_WHITE, BG_NO_FILL);

  lx >>= 1;
  ly >>= 1;
  near >>= 1;
  far >>= 1;

  draw_box_line(BASE_X, BASE_Y, BASE_X + PAD_RANGE, BASE_Y + PAD_RANGE, COLOR15_WHITE);

  // dead zone
  draw_box_alpha(BASE_X + near, BASE_Y + near, BASE_X + far, BASE_Y + far, 0x5F000000 | 255);
  draw_box_line(BASE_X + near, BASE_Y + near, BASE_X + far, BASE_Y + far, COLOR_ACCENT);

  // pointer
  draw_box_line(BASE_X + lx - 2, BASE_Y + ly - 2, BASE_X + lx + 2, BASE_Y + ly + 2, COLOR15_WHITE);
  draw_hline(BASE_X + lx - 5, BASE_X + lx + 5, BASE_Y + ly, COLOR15_WHITE);
  draw_vline(BASE_X + lx, BASE_Y + ly - 5, BASE_Y + ly + 5, COLOR15_WHITE);
}

// The picture at the right: the game, a state, or the game with the options of now.
// Can use the whole draw buffer, so call it before drawing the menu.

static u16 *update_menu_image(MenuType *menu, MenuOptionType *option)
{
  if ((option->action == ACTION_STATE_SLOT) || (option->action == ACTION_LOAD_STATE) || (option->action == ACTION_SAVE_STATE))
  {
    if (preview_slot != (s32)savestate_slot)
    {
      read_state_text(savestate_slot, preview_screen);
      preview_slot = savestate_slot;
      menu_preview_is_old = 1;
    }

    return preview_screen;
  }

  if (((menu == &picture_menu) || (menu == &balance_menu)) && (source_screen != NULL))
  {
    if (menu_preview_is_old != 0)
    {
      draw_screen_with_options(source_screen, preview_screen);
      preview_slot = -1;
      menu_preview_is_old = 0;
    }

    return preview_screen;
  }

  return current_screen;
}

// "Name : value" are two texts. Returns the value, or NULL.

static char *split_option_text(char *text)
{
  char *value = strstr(text, " : ");
  u32 length;

  if (value == NULL)
    return NULL;

  *value = 0;

  for (length = strlen(text); (length > 0) && (text[length - 1] == ' '); length--)
    text[length - 1] = 0;

  return value + 3;
}

static void draw_menu_path(char *path, u32 size)
{
  u32 length = snprintf(path, size, "/ %s", MSG[MSG_MENU_TITLE]);
  u32 i;

  for (i = 0; (i < menu_depth) && (length < size); i++)
    length += snprintf(path + length, size - length, " / %s", menu_level[i].menu->options[menu_level[i].option].text);
}

// The options that are harder to understand explain the value that they have

static const char *get_option_help(const MenuOptionType *option)
{
  if (option->help == MSG_HELP_CLOCK)
    return MSG[(*(option->value) == PSP_CLOCK_AUTO) ? MSG_HELP_CLOCK_AUTO : MSG_HELP_CLOCK];

  if ((option->help == MSG_HELP_SCOPE) || (option->help == MSG_HELP_FRAMESKIP) || (option->help == MSG_HELP_SIZE) || (option->help == MSG_HELP_BLEND))
    return MSG[option->help + *(option->value)];

  if ((option->help == MSG_HELP_SHORTCUT) && (*(option->value) == SHORTCUT_FAST_FORWARD))
    return MSG[MSG_HELP_SHORTCUT_FAST];

  return MSG[option->help];
}

static void draw_menu(MenuType *menu, u32 selected, u16 *image, const char *time_str, const char *batt_str, u16 color_batt)
{
  MenuOptionType *option = menu->options;
  char text[160];
  char title[80];
  const char *confirm = (option_button_mapping == 0) ? KEY_CIRCLE : KEY_CROSS;
  const char *cancel  = (option_button_mapping == 0) ? KEY_CROSS : KEY_CIRCLE;
  u16 y = MENU_LIST_Y;
  u16 x = 10;
  u32 i;

  draw_menu_path(text, sizeof(text));
  draw_menu_frame(text, time_str, batt_str, color_batt);

  title[0] = 0;

  for (i = 0; i < menu->num_options; i++, option++)
  {
    char slot_text[24];
    char level_text[12];
    const char *label = text;
    char *value;

    if (option->new_group != 0)
    {
      draw_menu_separator(y + 2);
      y += MENU_GROUP_GAP;
    }

    // The names of cheats and the dates of states have no format
    snprintf(text, sizeof(text), "%s", option->text);

    if ((menu != &cheats_menu) || (i >= 10))
    {
      if ((option->value != NULL) && (option->value_names != NULL))
        snprintf(text, sizeof(text), option->text, option->value_names[*(option->value)]);
      else if (option->is_centered != 0)
      {
        const s32 level = (((s32)*(option->value) - option->min) / (s32)option->step) - (s32)(option->num_values / 2);

        snprintf(level_text, sizeof(level_text), (level != 0) ? "%+d" : "%d", (int)level);
        snprintf(text, sizeof(text), option->text, level_text);
      }
      else if ((option->value != NULL) && (menu != &states_menu))
        snprintf(text, sizeof(text), option->text, *(option->value));

      value = split_option_text(text);
    }
    else
    {
      value = (option->value != NULL) ? (char *)option->value_names[*(option->value)] : NULL;
    }

    if ((menu == &states_menu) && (i < 10) && (i == selected))
    {
      snprintf(slot_text, sizeof(slot_text), "%s %d", MSG[(menu_state_action != 0) ? MSG_SAVE : MSG_LOAD], (int)i);
      label = slot_text;
    }

    if (i == selected)
      snprintf(title, sizeof(title), "%s", label);

    draw_menu_row(y, label, value, (option->sub_menu != NULL) ? ROW_SUBMENU : ((option->value != NULL) ? ROW_CHOICE : ROW_PLAIN), i == selected);
    y += MENU_ROW_HEIGHT;
  }

  option = &menu->options[selected];

  if (menu_notice != NULL)
    snprintf(title, sizeof(title), "%s", menu_notice);

  draw_menu_image(image);

  if (menu == &analog_menu)
    draw_analog_pad_range();

  if ((option->action == ACTION_LOAD_STATE) || (option->action == ACTION_SAVE_STATE))
  {
    // With the date of the state
    char *date;

    snprintf(title, sizeof(title), "%s", state_text[savestate_slot]);
    date = split_option_text(title);
    snprintf(text, sizeof(text), "%s\n%s", MSG[option->help], (date != NULL) ? date : "");
    draw_menu_info((menu_has_no_game == 0) ? menu_game_title : MSG[MSG_NO_GAME], text);
  }
  else if ((option->action == ACTION_RETURN) && (menu_has_no_game == 0))
  {
    draw_menu_info(menu_game_title, MSG[option->help]);
  }
  else
  {
    draw_menu_info(title, (menu_notice != NULL) ? "" : get_option_help(option));
  }

  if (option->value != NULL)
    x = draw_menu_key(x, KEY_LEFT_RIGHT, MSG[MSG_KEY_CHANGE]);

  if (option->sub_menu != NULL)
    x = draw_menu_key(x, confirm, MSG[MSG_KEY_OPEN]);
  else if (option->action != ACTION_NONE)
    x = draw_menu_key(x, confirm, MSG[MSG_KEY_SELECT]);

  if (((menu == &picture_menu) || (menu == &balance_menu)) && (source_screen != NULL))
    x = draw_menu_key(x, KEY_SQUARE, MSG[MSG_KEY_FULL_SCREEN]);

  if (menu_depth != 0)
  {
    x = draw_menu_key(x, cancel, MSG[MSG_KEY_BACK]);
  }
  else
  {
    if (menu_has_no_game == 0)
      x = draw_menu_key(x, cancel, MSG[MSG_KEY_RETURN]);

    x = draw_menu_key(x, "L", MSG[MSG_KEY_GAMES]);
    x = draw_menu_key(x, "R", MSG[MSG_KEY_STATES]);
  }

  // PSP controller - hold
  if (get_pad_input(PSP_CTRL_HOLD) != 0)
    print_string(FONT_KEY_ICON, 404, 257, COLOR15_YELLOW, BG_NO_FILL);
}

static void change_option(MenuOptionType *option, s32 step)
{
  s32 position;

  if (option->value == NULL)
    return;

  position = ((s32)*(option->value) - option->min) / (s32)option->step;
  position += step;

  // Long lists stop at the ends. The rest go round.
  if ((position < 0) || (position >= (s32)option->num_values))
  {
    if ((option->value_names == NULL) && (option->num_values > 10))
      return;

    position = (position + option->num_values) % option->num_values;
  }

  *(option->value) = option->min + (position * option->step);
  menu_has_changes = 1;

  if (option->changed != NULL)
    option->changed();
}

u32 menu(void)
{
  char time_str[40];
  char batt_str[40];
  u16 color_batt_life = COLOR_BATT_NORMAL;
  u32 counter = 0;
  u32 i;

  menu_repeat = 1;
  menu_has_changes = 0;
  menu_return_value = 0;
  menu_has_no_game = 0;
  menu_state_action = 0;
  menu_notice = NULL;
  menu_depth = 0;
  menu_just_opened = 1;
  menu_level[0].menu = &main_menu;
  menu_level[0].option = 0;
  preview_slot = -1;

  // The recent games of the browser need this one
  build_menus();
  update_picture_menu();

  sound_pause = 1;

  current_screen = copy_screen();

  // Before the rest, while there is more memory
  if (option_auto_save_state != 0)
    save_auto_resume_state(current_screen);

  preview_screen = (u16 *)safe_malloc(GBA_SCREEN_SIZE);
  source_screen  = copy_screen_without_color_options(current_screen);

  if (gamepak_filename[0] == 0)
  {
    close_gamepak();
    menu_level[0].option = 4;   // choose a game
  }
  else
  {
    change_ext(gamepak_filename, menu_game_title, "");
  }

  for (i = 0; i < 10; i++)
    read_state_text(i, NULL);

  if (FILE_CHECK_VALID(gamepak_file_large))
  {
    FILE_CLOSE(gamepak_file_large);
    gamepak_file_large = -2;
  }

  video_resolution_large();
  set_cpu_clock(PSP_CLOCK_222);

  while (menu_repeat != 0)
  {
    MenuType *menu = menu_level[menu_depth].menu;
    u32 *selected = &menu_level[menu_depth].option;
    MenuOptionType *option;
    GUI_ACTION_TYPE action;
    u16 *image;

    if (option_language != menu_language)
    {
      build_menus();

      for (i = 0; i < 10; i++)
        read_state_text(i, NULL);

      if (menu_has_no_game != 0)
        close_gamepak();
    }

    if (menu_just_opened != 0)
    {
      menu_just_opened = 0;
      menu_preview_is_old = 1;

      if (menu == &states_menu)
      {
        menu_state_action = 0;
        *selected = savestate_slot;
      }
    }

    if ((menu == &states_menu) && (*selected < 10))
      savestate_slot = *selected;

    option = &menu->options[*selected];
    image = update_menu_image(menu, option);

    if ((counter % 30) == 0)
      update_status_string(time_str, batt_str, &color_batt_life);
    counter++;

    draw_menu(menu, *selected, image, time_str, batt_str, color_batt_life);

    __draw_volume_status(1);
    flip_screen(1);

    action = get_gui_input();

    if (action != CURSOR_NONE)
      menu_notice = NULL;

    switch (action)
    {
      case CURSOR_DOWN:
        *selected = (*selected + 1) % menu->num_options;
        break;

      case CURSOR_UP:
        *selected = (*selected + menu->num_options - 1) % menu->num_options;
        break;

      case CURSOR_RIGHT:
        change_option(option, 1);
        break;

      case CURSOR_LEFT:
        change_option(option, -1);
        break;

      case CURSOR_RTRIGGER:
        if (menu == &main_menu)
        {
          *selected = 3;
          open_menu(&states_menu);
        }
        break;

      case CURSOR_LTRIGGER:
        if (menu == &main_menu)
          load_game();
        else if (menu == &cheats_menu)
          load_cheats();
        break;

      case CURSOR_EXIT:
        close_menu();
        break;

      case CURSOR_SELECT:
        if (option->sub_menu != NULL)
          open_menu(option->sub_menu);
        else
          run_menu_action(option->action);
        break;

      case CURSOR_BACK:
        // See the picture as it will be in the game, while the button is down
        if (((menu == &picture_menu) || (menu == &balance_menu)) && (source_screen != NULL))
        {
          draw_screen_with_options(source_screen, NULL);
          flip_screen(1);

          while (get_pad_input(PSP_CTRL_SQUARE) != 0)
            sceDisplayWaitVblankStart();
        }
        break;

      case CURSOR_DEFAULT:
      case CURSOR_FAVORITE:
      case CURSOR_NONE:
        break;
    }
  }

  scePowerLock(0);

  if (gamepak_file_large == -2)
    reopen_gamepak_file();

  while (get_pad_input(0x0001FFFF) != 0);

  free_menu_screens();

  // Not only when leaving ToadGBA, because the PSP can be turned off before
  if (menu_has_changes != 0)
    save_config_file();

  set_sound_volume();
  set_cpu_clock(option_clock_speed);

  sceDisplayWaitVblankStart();
  video_resolution_small();

  sound_pause = 0;

  scePowerUnlock(0);

  return menu_return_value;
}


/*-----------------------------------------------------------------------------
  Status bar
-----------------------------------------------------------------------------*/

static void update_status_string(char *time_str, char *batt_str, u16 *color_batt)
{
  ScePspDateTime current_time = { 0 };

  u32 i = 0;
  int batt_life_per;
  int batt_life_time;

  static const char batt_icon[4][4] =
  {
    FONT_BATTERY0 "\0", // empty
    FONT_BATTERY1 "\0",
    FONT_BATTERY2 "\0",
    FONT_BATTERY3 "\0", // full
  };

  sceRtcGetCurrentClockLocalTime(&current_time);
  int day_of_week = sceRtcGetDayOfWeek(current_time.year, current_time.month, current_time.day);

  get_timestamp_string(time_str, MSG_MENU_DATE_FMT_0, &current_time, day_of_week);


  batt_life_per = scePowerGetBatteryLifePercent();

  if (batt_life_per < 0)
  {
    sprintf(batt_str, "%3s --%%", batt_icon[0]);
  }
  else
  {
    if (batt_life_per > 66)      i = 3;
    else if (batt_life_per > 33) i = 2;
    else if (batt_life_per >  9) i = 1;
    else                         i = 0;

    sprintf(batt_str, "%3s%3d%%", batt_icon[i], batt_life_per);
  }

  if (scePowerIsPowerOnline() == 1)
  {
    sprintf(batt_str, "%s%s", batt_str, MSG[MSG_CHARGE]);
  }
  else
  {
    batt_life_time = scePowerGetBatteryLifeTime();

    if (batt_life_time < 0)
      sprintf(batt_str, "%s%s", batt_str, "[--:--]");
    else
      sprintf(batt_str, "%s[%2d:%02d]", batt_str, (batt_life_time / 60) % 100, batt_life_time % 60);
  }

  if (scePowerIsBatteryCharging() == 1)
  {
    *color_batt = COLOR_BATT_CHARG;
  }
  else
  {
    if (scePowerIsLowBattery() == 1)
      *color_batt = COLOR_BATT_LOW;
    else
      *color_batt = COLOR_BATT_NORMAL;
  }
}

static void get_timestamp_string(char *buffer, u16 msg_id, ScePspDateTime *msg_time, int day_of_week)
{
  const char *week_str[] =
  {
    MSG[MSG_DAYW_0], MSG[MSG_DAYW_1], MSG[MSG_DAYW_2], MSG[MSG_DAYW_3], MSG[MSG_DAYW_4], MSG[MSG_DAYW_5], MSG[MSG_DAYW_6], ""
  };

  switch (date_format)
  {
    case 0: // DATE_FORMAT_YYYYMMDD
      sprintf(buffer, MSG[msg_id + 0], msg_time->year, msg_time->month, msg_time->day, week_str[day_of_week], msg_time->hour, msg_time->minute, msg_time->second, (msg_time->microsecond / 1000));
      break;
    case 1: // DATE_FORMAT_MMDDYYYY
      sprintf(buffer, MSG[msg_id + 1], msg_time->month, msg_time->day, msg_time->year, week_str[day_of_week], msg_time->hour, msg_time->minute, msg_time->second, (msg_time->microsecond / 1000));
      break;
    case 2: // DATE_FORMAT_DDMMYYYY
      sprintf(buffer, MSG[msg_id + 1], msg_time->day, msg_time->month, msg_time->year, week_str[day_of_week], msg_time->hour, msg_time->minute, msg_time->second, (msg_time->microsecond / 1000));
      break;
  }
}


/*-----------------------------------------------------------------------------
  Save Config Files
-----------------------------------------------------------------------------*/

// Until v1.1-b32 every game saved 333 MHz, that was the default, without anybody choosing
// it. Now that is Auto. This number, that old versions ignore, tells the new values.
#define CLOCK_CONFIG_CHOSEN 20

static u32 read_clock_speed(u32 value)
{
  if (value == PSP_CLOCK_333)
    return PSP_CLOCK_AUTO;

  return value % 5;
}

static s32 save_game_config_file(void)
{
  SceUID game_config_file;
  char game_config_path[MAX_PATH];
  char game_config_filename[MAX_FILE];
  s32 return_value = -1;

  if (gamepak_filename[0] == 0)
    return return_value;

  save_game_picture();

  change_ext(gamepak_filename, game_config_filename, ".cfg");
  sprintf(game_config_path, "%s%s", dir_cfg, game_config_filename);

  scePowerLock(0);

  FILE_OPEN(game_config_file, game_config_path, WRITE);

  if (FILE_CHECK_VALID(game_config_file))
  {
    u32 i;
    u32 file_options[GPSP_GAME_CONFIG_NUM];

    file_options[0]  = option_screen_scale;
    file_options[1]  = option_screen_mag;
    file_options[2]  = option_screen_filter;
    file_options[3] = option_frameskip_type;
    file_options[4] = option_frameskip_value;
    file_options[5] = option_clock_speed + CLOCK_CONFIG_CHOSEN;
    // The versions before v1.2 read the volume in the same way, and ignore the rest.
    // 0: never chosen (off), 1: off in v1.2-b1, 2: on
    file_options[6]  = option_sound_volume + ((option_sprite_limit != 0) ? (2 * 11) : 0);

    for (i = 0; i < 16; i++)
    {
      file_options[7 + i] = gamepad_config_map[i];
    }

    FILE_WRITE_ARRAY(game_config_file, file_options);
    FILE_CLOSE(game_config_file);

    return_value = 0;
  }

  scePowerUnlock(0);

  return return_value;
}

s32 save_config_file(void)
{
  SceUID config_file;
  char config_path[MAX_PATH];

  s32 ret_value = -1;

  save_game_config_file();

  // The options of a game are only in its file
  if (picture_scope != 0)
    set_picture_options(&all_games_picture);

  sprintf(config_path, "%s%s", main_path, GPSP_CONFIG_FILENAME);

  scePowerLock(0);

  FILE_OPEN(config_file, config_path, WRITE);

  if (FILE_CHECK_VALID(config_file))
  {
    u32 i;
    u32 file_options[GPSP_CONFIG_NUM];

    file_options[0]  = option_screen_scale;
    file_options[1]  = option_screen_mag;
    file_options[2]  = option_screen_filter;
    file_options[3] = psp_fps_debug;
    file_options[4] = option_frameskip_type;
    file_options[5] = option_frameskip_value;
    file_options[6] = option_clock_speed + CLOCK_CONFIG_CHOSEN;
    file_options[7]  = option_sound_volume;
    file_options[8]  = option_stack_optimize;
    file_options[9]  = option_boot_mode;
    file_options[10]  = option_update_backup;
    file_options[11]  = option_screen_capture_format;
    file_options[12]  = option_enable_analog;
    file_options[13]  = option_analog_sensitivity;
    file_options[14]  = option_language;
    // The colors are in another file. Here go the normal values of the old versions.
    file_options[15]  = 0;
    file_options[16]  = option_overlay_enabled;
    file_options[17]  = option_overlay_selected;
    file_options[18]  = option_overlay_offset_x;
    file_options[19]  = option_overlay_offset_y;
    file_options[20]  = option_aspect_ratio;
    file_options[21]  = option_compatibility_mode;
    file_options[22]  = option_button_mapping;
    file_options[23]  = option_resume_on_boot;
    file_options[24]  = option_auto_save_state;
    file_options[25]  = 4;
    file_options[26]  = 4;
    file_options[27]  = 8;
    file_options[28]  = 8;
    file_options[29]  = (option_frame_blend == 2) ? FRAME_BLEND_CONFIG_AUTO :
                        (option_frame_blend == 1) ? FRAME_BLEND_CONFIG_ON : 0; // was sharpness
    file_options[30]  = option_grid;
    file_options[31]  = 4;
    file_options[32]  = 4;
    file_options[33]  = 4;

    for (i = 0; i < 16; i++)
    {
      file_options[34 + i] = gamepad_config_map[i];
    }

    FILE_WRITE_ARRAY(config_file, file_options);
    FILE_CLOSE(config_file);

    ret_value = save_picture_config_file();
  }

  if (picture_scope != 0)
    set_picture_options(&game_picture);

  scePowerUnlock(0);

  return ret_value;
}


/*-----------------------------------------------------------------------------
  Load Config Files
-----------------------------------------------------------------------------*/

s32 load_game_config_file(void)
{
  SceUID game_config_file;
  char game_config_filename[MAX_FILE];
  char game_config_path[MAX_PATH];

  load_game_picture();

  change_ext(gamepak_filename, game_config_filename, ".cfg");
  sprintf(game_config_path, "%s%s", dir_cfg, game_config_filename);

  FILE_OPEN(game_config_file, game_config_path, READ);

  if (FILE_CHECK_VALID(game_config_file))
  {
    u32 file_size = file_length(game_config_path);

    // Sanity check: File size must be the right size
    if (file_size == (GPSP_GAME_CONFIG_NUM * 4))
    {
      u32 i;
      u32 file_options[file_size / 4];
      s32 menu_button = -1;

      FILE_READ_ARRAY(game_config_file, file_options);

      // The first three were the size and the filter. Now they are in the .pic file, and
      // only if the user wants them to be of this game.
      option_frameskip_type  = file_options[3] % 4;  // Auto, Manual, Off, Smart
      option_frameskip_value = file_options[4];
      option_clock_speed     = read_clock_speed(file_options[5]);
      option_sound_volume   = file_options[6] % 11;
      option_sprite_limit   = ((file_options[6] / 11) % 3) == 2;

      for (i = 0; i < 16; i++)
      {
        gamepad_config_map[i] = file_options[7 + i] % (BUTTON_ID_NONE + 1);

        if (gamepad_config_map[i] == BUTTON_ID_MENU)
          menu_button = i;
      }

      if ((enable_home_menu == 0) && (menu_button == -1))
        gamepad_config_map[0] = BUTTON_ID_MENU;

      if (option_frameskip_value > 3)
        option_frameskip_value = 3;

	  u32 j;
      for(j = 0; j < MAX_CHEATS; j++)
      {
        cheats[j].cheat_active = 0;
        cheats[j].cheat_name[0] = '\0';
      }

      FILE_CLOSE(game_config_file);

      return 0;
    }
  }

  option_frameskip_type = FRAMESKIP_SMART;
  option_frameskip_value = 3;
  option_clock_speed = PSP_CLOCK_AUTO;
  option_sprite_limit = 0;

  return -1;
}

/*-----------------------------------------------------------------------------
  Colors and light of the screen

  They have their own file, because the versions before v1.1-b19 only accept the size
  of theirs. In them red and blue were swapped and the colors were not used until the
  menu was opened, so what they saved is not worth converting.
-----------------------------------------------------------------------------*/

#define PICTURE_CONFIG_FILENAME "picture.cfg"
#define PICTURE_CONFIG_ID       0x32434754  // TGC2
#define PICTURE_CONFIG_ID_B19   0x31434754  // TGC1
#define PICTURE_CONFIG_NUM      16

static s32 save_picture_config_file(void)
{
  u32 options[PICTURE_CONFIG_NUM] =
  {
    PICTURE_CONFIG_ID, option_color_profile, option_brightness, option_contrast, option_saturation,
    (u32)option_temperature, option_color_r, option_color_g, option_color_b, option_backlight,
    // These are not of the picture. 0 is what the old versions saved.
    (option_shortcuts == 0), option_shortcut_triangle + 1, option_shortcut_square + 1, browser_tab
  };
  char path[MAX_PATH];
  SceUID file;

  sprintf(path, "%s%s", main_path, PICTURE_CONFIG_FILENAME);
  FILE_OPEN(file, path, WRITE);

  if (!FILE_CHECK_VALID(file))
    return -1;

  FILE_WRITE(file, options, sizeof(options));
  FILE_CLOSE(file);

  return 0;
}

void load_picture_config_file(void)
{
  u32 options[PICTURE_CONFIG_NUM];
  char path[MAX_PATH];
  SceUID file;

  set_default_colors();
  sprintf(path, "%s%s", main_path, PICTURE_CONFIG_FILENAME);
  FILE_OPEN(file, path, READ);

  if (FILE_CHECK_VALID(file))
  {
    memset(options, 0, sizeof(options));
    FILE_READ(file, options, sizeof(options));
    FILE_CLOSE(file);

    // In v1.1-b19 Balanced was the default, and it was saved without anybody choosing it
    if ((options[0] == PICTURE_CONFIG_ID_B19) && (options[1] == COLOR_PROFILE_BALANCED))
      options[1] = COLOR_PROFILE_OFF;

    if ((options[0] == PICTURE_CONFIG_ID) || (options[0] == PICTURE_CONFIG_ID_B19))
    {
      option_color_profile = options[1];
      option_brightness    = options[2];
      option_contrast      = options[3];
      option_saturation    = options[4];
      option_temperature   = (s32)options[5];
      option_color_r       = options[6];
      option_color_g       = options[7];
      option_color_b       = options[8];
      option_backlight     = (options[9] <= BACKLIGHT_MAX) ? options[9] : BACKLIGHT_SYSTEM;
      option_shortcuts     = (options[10] == 0);

      if ((options[11] != 0) && (options[11] <= SHORTCUTS))
        option_shortcut_triangle = options[11] - 1;

      if ((options[12] != 0) && (options[12] <= SHORTCUTS))
        option_shortcut_square = options[12] - 1;

      browser_tab = options[13] % BROWSER_TABS;
    }
  }

  check_color_options();
  update_color_table();
}


s32 load_config_file(void)
{
  SceUID config_file;
  char config_path[MAX_PATH];

  sprintf(config_path, "%s%s", main_path, GPSP_CONFIG_FILENAME);

  FILE_OPEN(config_file, config_path, READ);

  if (FILE_CHECK_VALID(config_file))
  {
    u32 file_size = file_length(config_path);

    // Sanity check: File size must be the right size
    if (file_size == (GPSP_CONFIG_NUM * 4))
    {
      u32 i;
      u32 file_options[file_size / 4];
      s32 menu_button = -1;

      FILE_READ_ARRAY(config_file, file_options);

      option_screen_scale   = file_options[0] % 4;
      option_screen_mag     = file_options[1] % 201;
      option_screen_filter  = file_options[2] % 4;
      psp_fps_debug       = file_options[3] % 2;
      option_frameskip_type  = file_options[4] % 4;  // Auto, Manual, Off, Smart
      option_frameskip_value = file_options[5];
      option_clock_speed     = read_clock_speed(file_options[6]);
      option_sound_volume   = file_options[7] % 11;
      option_stack_optimize = file_options[8] % 2;
      option_boot_mode      = file_options[9] % 2;
      option_update_backup  = file_options[10] % 2;
      option_screen_capture_format = file_options[11] % 2;
      option_enable_analog  = file_options[12] % 2;
      option_analog_sensitivity = file_options[13] % 10;
      option_language = file_options[14] % 2;  // 0 = Spanish (it was Japanese), 1 = English
      option_overlay_enabled = file_options[16] % 2;  // 0 = Off, 1 = On
      option_overlay_selected = file_options[17] % 10;  // 0-9 overlay selection
      option_overlay_offset_x = file_options[18] % 241;  // 0-240 X offset
      option_overlay_offset_y = file_options[19] % 113;  // 0-112 Y offset
      option_aspect_ratio = file_options[20] % 4;  // 0-3 aspect ratio
      option_compatibility_mode = file_options[21] % 2;  // 0 = Fast, 1 = Accurate
      option_button_mapping = file_options[22] % 2;  // 0 = X/O, 1 = O/X
      option_resume_on_boot = file_options[23] % 2;  // 0 = Off, 1 = On
      option_auto_save_state = file_options[24] % 2; // 0 = Off, 1 = On
      // Slot 29 held the sharpness in old versions, so only accept our own value
      option_frame_blend = (file_options[29] == FRAME_BLEND_CONFIG_AUTO) ? 2 :
                           (file_options[29] == FRAME_BLEND_CONFIG_ON);
      option_grid       = file_options[30] % (GRID_MAX       + 1);

      // Update memory timing when loading config
      set_compatibility_mode(option_compatibility_mode);

      for (i = 0; i < 16; i++)
      {
        gamepad_config_map[i] = file_options[34 + i] % (BUTTON_ID_NONE + 1);

        if (gamepad_config_map[i] == BUTTON_ID_MENU)
          menu_button = i;
      }

      if ((enable_home_menu == 0) && (menu_button == -1))
        gamepad_config_map[0] = BUTTON_ID_MENU;

      FILE_CLOSE(config_file);
    }

    return 0;
  }

  option_screen_scale = SCALED_USER;
  option_screen_mag = SCREEN_MAG_FULL;
  option_screen_filter = FILTER_SHARP_BILINEAR;
  psp_fps_debug = 0;
  option_sound_volume = 10;
  option_stack_optimize = 1;
  option_boot_mode = 0;
  option_update_backup = 1;		//auto
  option_screen_capture_format = 0;
  option_enable_analog = 0;
  option_analog_sensitivity = 4;
  option_language = 1;  // Default to English
  option_grid       = GRID_DEFAULT;
  option_frame_blend = 2;
  option_button_mapping = 0;  // Default to X/O mapping
  option_resume_on_boot = 0;  // Default to Off
  option_auto_save_state = 0; // Default to Off

  return -1;
}


// Returns 1 if the directory exists and holds at least one entry.
static u8 dir_has_entries(const char *path)
{
  SceIoDirent entry;
  u8 found = 0;
  SceUID dir = sceIoDopen(path);

  if (dir < 0)
    return 0;

  memset(&entry, 0, sizeof(entry));
  while (found == 0 && sceIoDread(dir, &entry) > 0)
  {
    if (strcmp(entry.d_name, ".") != 0 && strcmp(entry.d_name, "..") != 0)
      found = 1;
    memset(&entry, 0, sizeof(entry));
  }

  sceIoDclose(dir);
  return found;
}

// Up to v1.0.43, a dir.ini line ending in LF lost the last character of its value
// ("save" was used as "sav"). If that directory holds files, keep using it, so that
// existing saves and states stay visible. path must end in '/'.
static void use_truncated_directory(char *path)
{
  char old_path[256];
  u32 len = strlen(path);

  if (len < 3 || len >= sizeof(old_path) || path[len - 3] == '/')
    return;

  strcpy(old_path, path);
  strcpy(&old_path[len - 2], "/");

  if (dir_has_entries(old_path) != 0)
    strcpy(path, old_path);
}

s32 load_dir_cfg(char *file_name)
{
  char current_line[256];
  char current_variable[256];
  char current_value[256];

  const char item_roms[]  = "rom_directory";
  const char item_save[]  = "save_directory";
  const char item_state[] = "save_state_directory";
  const char item_cfg[]   = "game_config_directory";
  const char item_snap[]  = "snapshot_directory";
  const char item_cheat[]  = "cheat_directory";
  const char item_overlay[] = "overlay_directory";

  FILE *dir_config;
  SceUID check_dir = -1;

  char str_buf[256];
  u32 str_line = 7;

  auto void add_launch_directory(void);
  auto void set_directory(char *dir_name, const char *item_name);
  auto void check_directory(char *dir_name, const char *item_name);

  void add_launch_directory(void)
  {
    if (strchr(current_value, ':') == NULL)
    {
      strcpy(str_buf, current_value);
      sprintf(current_value, "%s%s", main_path, str_buf);
    }

    if (current_value[strlen(current_value) - 1] != '/')
    {
      strcat(current_value, "/");
    }
  }

  void set_directory(char *dir_name, const char *item_name)
  {
    if (strcasecmp(current_variable, item_name) == 0)
    {
      if ((check_dir = sceIoDopen(current_value)) >= 0)
      {
        strcpy(dir_name, current_value);
        sceIoDclose(check_dir);
      }
      else
      {
        // Directory doesn't exist — try to create it silently
        sceIoMkdir(current_value, 0777);
        if ((check_dir = sceIoDopen(current_value)) >= 0)
        {
          strcpy(dir_name, current_value);
          sceIoDclose(check_dir);
        }
        else
        {
          // Still can't access — fall back silently to main_path
          strcpy(dir_name, main_path);
          if (strcasecmp(item_name, "overlay_directory") == 0)
            strcat(dir_name, "overlays/");
        }
      }
    }
  }

  void check_directory(char *dir_name, const char *item_name)
  {
    if (dir_name[0] == 0)
    {
      strcpy(dir_name, main_path);
      if (strcasecmp(item_name, "overlay_directory") == 0)
        strcat(dir_name, "overlays/");
      sceIoMkdir(dir_name, 0777);
    }
  }

  dir_roms[0]  = 0;
  dir_save[0]  = 0;
  dir_state[0] = 0;
  dir_cfg[0]   = 0;
  dir_snap[0]  = 0;
  dir_cheat[0]  = 0;
  dir_overlay[0] = 0;

  dir_config = fopen(file_name, "r");

  if (dir_config != NULL)
  {
    while (fgets(current_line, 256, dir_config))
    {
      u8 lf_only = (strchr(current_line, '\n') != NULL) && (strchr(current_line, '\r') == NULL);

      if (parse_config_line(current_line, current_variable, current_value) != -1 &&
          current_value[0] != 0)
      {
        u8 has_slash = (current_value[strlen(current_value) - 1] == '/');

        add_launch_directory();

        if (lf_only != 0 && has_slash == 0)
          use_truncated_directory(current_value);

        set_directory(dir_roms,  item_roms);
        set_directory(dir_save,  item_save);
        set_directory(dir_state, item_state);
        set_directory(dir_cfg,   item_cfg);
        set_directory(dir_snap,  item_snap);
        set_directory(dir_cheat, item_cheat);
        set_directory(dir_overlay, item_overlay);
      }
    }

    fclose(dir_config);

    check_directory(dir_roms,  item_roms);
    check_directory(dir_save,  item_save);
    check_directory(dir_state, item_state);
    check_directory(dir_cfg,   item_cfg);
    check_directory(dir_snap,  item_snap);
    check_directory(dir_cheat, item_cheat);
    
    // Always ensure overlay directory is set properly
    if (dir_overlay[0] == 0) {
      strcpy(dir_overlay, main_path);
      strcat(dir_overlay, "overlays/");
    }
    
    check_directory(dir_overlay, item_overlay);

    return 0;
  }

  // set launch directory
  strcpy(dir_roms,  main_path);
  strcpy(dir_save,  main_path);
  strcpy(dir_state, main_path);
  strcpy(dir_cfg,   main_path);
  strcpy(dir_snap,  main_path);
  strcpy(dir_cheat, main_path);
  strcpy(dir_overlay, main_path);
  strcat(dir_overlay, "overlays/");
  
  // Ensure overlay directory exists or fallback gracefully
  if (dir_overlay[0] == 0) {
    strcpy(dir_overlay, main_path);
    strcat(dir_overlay, "overlays/");
  }
  
  return -1;
}


/*-----------------------------------------------------------------------------
  Screen Capture
-----------------------------------------------------------------------------*/

static void get_snapshot_filename(char *name, const char *ext)
{
  char filename[MAX_FILE];
  char timestamp[80];

  ScePspDateTime current_time = { 0 };

  change_ext(gamepak_filename, filename, "_");

  sceRtcGetCurrentClockLocalTime(&current_time);
  get_timestamp_string(timestamp, MSG_SS_DATE_FMT_0, &current_time, 7);

  sprintf(name, "%s%s%s.%s", dir_snap, filename, timestamp, ext);
}

static void save_bmp(const char *path, u16 *screen_image)
{
  const u8 ALIGN_DATA header[] =
  {
     'B',  'M', 0x36, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x36, 0x00, 0x00, 0x00, 0x28, 0x00,
    0x00, 0x00,  240, 0x00, 0x00, 0x00,  160, 0x00, 0x00, 0x00, 0x01, 0x00, 0x18, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00
  };

  SceUID ss;

  u32 x, y;
  u16 color;
  u16 *src_ptr;
  u8  *bmp_data, *dest_ptr;

  bmp_data = (u8 *)malloc(GBA_SCREEN_WIDTH * GBA_SCREEN_HEIGHT * 3);

  if (bmp_data == NULL)
  {
    clear_screen(COLOR32_BLACK);
    error_msg(MSG[MSG_ERR_MALLOC], CONFIRMATION_CONT);
    return;
  }

  dest_ptr = bmp_data;

  for (y = 0; y < GBA_SCREEN_HEIGHT; y++)
  {
    src_ptr = &screen_image[(GBA_SCREEN_HEIGHT - y - 1) * GBA_SCREEN_WIDTH];

    for (x = 0; x < GBA_SCREEN_WIDTH; x++)
    {
      color = src_ptr[x];

      *dest_ptr++ = (u8)COL15_GET_B8(color);
      *dest_ptr++ = (u8)COL15_GET_G8(color);
      *dest_ptr++ = (u8)COL15_GET_R8(color);
    }
  }

  FILE_OPEN(ss, path, WRITE);

  if (FILE_CHECK_VALID(ss))
  {
    FILE_WRITE_VARIABLE(ss, header);
    FILE_WRITE(ss, bmp_data, GBA_SCREEN_WIDTH * GBA_SCREEN_HEIGHT * 3);
    FILE_CLOSE(ss);
  }

  free(bmp_data);
}


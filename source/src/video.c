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
#include "volume_icon.c"

static u8 gpu_tex_is_2x      = 0;     // 1 when GPU texture is pointing at scale2x_buffer

// The colors that are drawn (see update_screen_palette)
static u16 __attribute__((aligned(64))) screen_palette[512];

// Global function pointers
void (*update_screen)(void);
int (*__draw_volume_status)(int draw);


#define render_scanline_dest_normal         u16
#define render_scanline_dest_alpha          u32
#define render_scanline_dest_alpha_obj      u32
#define render_scanline_dest_color16        u16
#define render_scanline_dest_direct         u16
#define render_scanline_dest_direct_add     u16
#define render_scanline_dest_color32        u32
#define render_scanline_dest_partial_obj    u32
#define render_scanline_dest_partial_alpha  u32
#define render_scanline_dest_copy_tile      u16
#define render_scanline_dest_copy_bitmap    u16

#define TEXTURE_SIZE (256 * 256 * 2)
#define VOLICON_OFFSET (GBA_SCREEN_HEIGHT + 32)

#define SLICE (64)
#define VERTEX_COUNT (2 * ((u16)(GBA_SCREEN_WIDTH / SLICE) + ((GBA_SCREEN_WIDTH % SLICE) ? 1 : 0)))


s32 ALIGN_DATA affine_reference_x[2];
s32 ALIGN_DATA affine_reference_y[2];

// The renderers use the state that the line had when it ended, not the current one.
#define LINE_REGISTERS (REG_BLDY + 2)

static u16 ALIGN_DATA line_registers[LINE_REGISTERS];
static s32 line_affine_x[2];
static s32 line_affine_y[2];

#define io_registers line_registers
#define affine_reference_x line_affine_x
#define affine_reference_y line_affine_y


static u32 ALIGN_PSPDATA display_list[512];
static u32 ALIGN_PSPDATA display_list_blend[512];
static u32 ALIGN_PSPDATA display_list_pass1[256];
static u32 ALIGN_PSPDATA display_list_grid[256];
static u32 ALIGN_PSPDATA display_list_0[256];
static u32 ALIGN_PSPDATA display_list_s2x[256];      // Sharp Bilinear: scale2x_buffer → framebuffer

static u16 *screen_texture = (u16 *)(0x4000000 + (PSP_FRAME_SIZE * 2));

// Sharp Bilinear output buffer in VRAM, right after screen_texture (256*256*2 bytes).
// Stride = 512 so GU can treat it as a 512×512 power-of-2 texture.
// Content: 480×320 pixels (GBA 240×160 scaled ×2 in both axes).
#define SCALE2X_LINE_SIZE  512
#define SCALE2X_W          (GBA_SCREEN_WIDTH  * 2)   // 480
#define SCALE2X_H          (GBA_SCREEN_HEIGHT * 2)   // 320
static u16 *scale2x_buffer = (u16 *)(0x4000000 + (PSP_FRAME_SIZE * 2) + (256 * 256 * 2));
// VRAM-relative offset of scale2x_buffer for sceGuDrawBuffer (GE uses offsets from VRAM base).
#define SCALE2X_VRAM_OFFSET  (PSP_FRAME_SIZE * 2 + TEXTURE_SIZE)

// Frame blending buffers in VRAM, right after scale2x_buffer. Same layout as
// screen_texture, but only the 160 lines in use.
#define BLEND_SIZE              (GBA_LINE_SIZE * GBA_SCREEN_HEIGHT * 2)
#define BLEND_MIX_VRAM_OFFSET   (SCALE2X_VRAM_OFFSET + SCALE2X_LINE_SIZE * SCALE2X_H * 2)
#define BLEND_LAST_VRAM_OFFSET  (BLEND_MIX_VRAM_OFFSET + BLEND_SIZE) // even frames, then odd ones
static u16 *blend_mix_texture  = (u16 *)(0x4000000 + BLEND_MIX_VRAM_OFFSET);

// Grid — the dark lines between the pixels of the GBA screen, see apply_grid_overlay_gu().
// The levels are in main.h.

// Current display rectangle — set once per mode-change in generate_display_list_2x_for_rect
// so apply_grid_overlay_gu() knows where to draw screen-space lines.
static u32 cur_disp_dx = 0;
static u32 cur_disp_dy = 0;
static u32 cur_disp_dw = PSP_SCREEN_WIDTH;
static u32 cur_disp_dh = PSP_SCREEN_HEIGHT;

// A strip, one pixel wide, for each column and for each row of the PSP screen. As they do
// not change with every frame, they are only calculated when the screen mode changes.
typedef struct { u32 color; float x, y, z; } GridVertex;
static ALIGN_PSPDATA GridVertex grid_vertices[2 * (1 + PSP_SCREEN_WIDTH + PSP_SCREEN_HEIGHT)];

void *disp_frame;
void *draw_frame;


typedef struct
{
  u16 u, v;
  u16 x, y, z;
} Vertex;

typedef struct
{
  u16 color;
  u16 x, y, z;
} VertexLineCol16;

typedef struct
{
  u32 color;
  u16 x, y, z;
} VertexLineCol32;


// Map widths and heights
const u16 ALIGN_DATA map_widths[] = { 256, 512, 256, 512 };
// const u16 ALIGN_DATA map_heights[] = { 256, 256, 512, 512 };

const u8 ALIGN_DATA obj_width_table[] =
{
  8, 16, 32, 64, 16, 32, 32, 64, 8, 8, 16, 32
};

const u8 ALIGN_DATA obj_height_table[] =
{
  8, 16, 32, 64, 8, 8, 16, 32, 16, 32, 32, 64
};

u8 ALIGN_DATA obj_priority_list[160][5][128];
u8 ALIGN_DATA obj_priority_count[160][5];
u8 ALIGN_DATA obj_alpha_count[160];

// Where an OBJ is over another one that comes before it and has less priority, the second
// takes the priority of the first, even in the transparent pixels. These are the parts of
// those OBJs that have to be drawn again, in the layer of the other one.

#define MAX_RAISED_OBJ 16

typedef struct
{
  u8 obj_num;
  u8 raised_by;
  u8 start;
  u8 end;
} RaisedObj;

static RaisedObj ALIGN_DATA raised_obj_list[160][MAX_RAISED_OBJ];
static u8 ALIGN_DATA raised_obj_count[160];

// In each line, the first OBJ that the GBA does not have time to draw (128 if it draws all)
static u8 ALIGN_DATA obj_limit[160];

// Cycles that the GBA has to draw the OBJs of a line. The second one is when the program
// wants to use OAM in H-Blank (bit 5 of DISPCNT).
#define OBJ_CYCLES         1210
#define OBJ_CYCLES_HBLANK  954


u8 ALIGN_DATA layer_order[16];
u32 layer_count;

// Cache for tile base calculations to avoid redundant computations
u8* tile_base_cache[4] = {NULL, NULL, NULL, NULL};
u16 tile_base_bg_control[4] = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};


const u8 ALIGN_DATA active_layers[8] =
{
  0x1F, 0x17, 0x1C, 0x14, 0x14, 0x14, 0x00, 0x00
};


void set_gba_resolution(void);
static void generate_display_list(float mag);
static void generate_display_list_stretch(void);
static void generate_display_list_2x_for_rect(u32 dx, u32 dy, u32 dw, u32 dh);
static void bitbilt_gu(void);
static void bitbilt_sw(void);

static void *psp_vram_addr(void *frame, u32 x, u32 y); // un-cached

static void load_volume_icon(int devkit_version);
static void draw_volume(int volume);


static void render_scanline_text_base_normal(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_text_transparent_normal(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_text_base_color16(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_text_transparent_color16(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_text_base_color32(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_text_transparent_color32(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_text_base_alpha(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_text_transparent_alpha(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_text_transparent_direct(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_text_transparent_direct_add(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_affine_transparent_direct(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_affine_transparent_direct_add(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_affine_base_normal(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_affine_transparent_normal(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_affine_base_color16(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_affine_transparent_color16(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_affine_base_color32(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_affine_transparent_color32(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_affine_base_alpha(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_affine_transparent_alpha(u32 layer, u32 start, u32 end, void *scanline);
static void render_scanline_bitmap_mode3_normal(u32 start, u32 end, void *scanline);
static void render_scanline_bitmap_mode4_normal(u32 start, u32 end, void *scanline);
static void render_scanline_bitmap_mode5_normal(u32 start, u32 end, void *scanline);
static void render_scanline_obj_normal_1D(u32 priority, u32 start, u32 end, render_scanline_dest_normal *scanline);
static void render_scanline_obj_normal_2D(u32 priority, u32 start, u32 end, render_scanline_dest_normal *scanline);
static void render_scanline_obj_color16_1D(u32 priority, u32 start, u32 end, render_scanline_dest_color16 *scanline);
static void render_scanline_obj_color16_2D(u32 priority, u32 start, u32 end, render_scanline_dest_color16 *scanline);
static void render_scanline_obj_color32_1D(u32 priority, u32 start, u32 end, render_scanline_dest_color32 *scanline);
static void render_scanline_obj_color32_2D(u32 priority, u32 start, u32 end, render_scanline_dest_color32 *scanline);
static void render_scanline_obj_alpha_obj_1D(u32 priority, u32 start, u32 end, render_scanline_dest_alpha_obj *scanline);
static void render_scanline_obj_alpha_obj_2D(u32 priority, u32 start, u32 end, render_scanline_dest_alpha_obj *scanline);
static void render_scanline_obj_partial_alpha_1D(u32 priority, u32 start, u32 end, render_scanline_dest_partial_alpha *scanline);
static void render_scanline_obj_partial_alpha_2D(u32 priority, u32 start, u32 end, render_scanline_dest_partial_alpha *scanline);
static void render_scanline_obj_copy_tile_1D(u32 priority, u32 start, u32 end, render_scanline_dest_copy_tile *scanline);
static void render_scanline_obj_copy_tile_2D(u32 priority, u32 start, u32 end, render_scanline_dest_copy_tile *scanline);
static void render_scanline_obj_copy_bitmap_1D(u32 priority, u32 start, u32 end, render_scanline_dest_copy_bitmap *scanline);
static void render_scanline_obj_copy_bitmap_2D(u32 priority, u32 start, u32 end, render_scanline_dest_copy_bitmap *scanline);
static void fill_line_normal(u16 color, render_scanline_dest_normal *dest_ptr, u32 start, u32 end);
static void fill_line_alpha(u16 color, render_scanline_dest_alpha *dest_ptr, u32 start, u32 end);
static void fill_line_color16(u16 color, render_scanline_dest_color16 *dest_ptr, u32 start, u32 end);
static void fill_line_color32(u16 color, render_scanline_dest_color32 *dest_ptr, u32 start, u32 end);
static void expand_blend(u32 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end, u16 bldcnt);
static void expand_darken(u16 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end, u16 bldcnt);
static void expand_brighten(u16 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end, u16 bldcnt);
static void expand_darken_partial_alpha(u32 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end, u16 bldcnt);
static void expand_brighten_partial_alpha(u32 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end, u16 bldcnt);
static void render_scanline_tile(u16 *scanline, u16 dispcnt);
static void render_scanline_bitmap(u16 *scanline, u16 dispcnt);
static void render_scanline_window_tile(u16 *scanline, u16 dispcnt);
static void render_scanline_window_bitmap(u16 *scanline, u16 dispcnt);

static void render_scanline_conditional_tile(u32 start, u32 end, u16 *scanline, u8 enable_flags, u16 dispcnt, u16 bldcnt, TileLayerRenderStruct *layer_renderers);
static void render_scanline_conditional_bitmap(u32 start, u32 end, u16 *scanline, u8 enable_flags, u16 dispcnt, u16 bldcnt, BitmapLayerRenderStruct *layer_renderers);

static void order_obj(u8 video_mode, s32 obj_cycles);
static void order_layers(u8 layer_flags);


#define tile_lookup_palette_full(palette, source)                             \
  current_pixel = palette[source]                                             \

#define tile_lookup_palette(palette, source)                                  \
  current_pixel = palette[source]                                             \

#define tile_expand_base_normal_mode4(index)                                  \
  if (current_pixel != 0)                                                     \
  {                                                                           \
    tile_lookup_palette(palette, current_pixel);                              \
    dest_ptr[index] = current_pixel;                                          \
  }                                                                           \

#define tile_expand_base_normal(index)                                        \
  tile_lookup_palette(palette, current_pixel);                                \
  dest_ptr[index] = current_pixel;                                            \

#define tile_expand_transparent_normal(index)                                 \
  tile_expand_base_normal(index)                                              \

#define tile_expand_copy(index)                                               \
  dest_ptr[index] = copy_ptr[index]                                           \

#define advance_dest_ptr_base(delta)                                          \
  dest_ptr += delta                                                           \

#define advance_dest_ptr_transparent(delta)                                   \
  advance_dest_ptr_base(delta)                                                \

#define advance_dest_ptr_copy(delta)                                          \
  advance_dest_ptr_base(delta);                                               \
  copy_ptr += delta;                                                          \


#define color_combine_mask_a(layer)                                           \
  ((pIO_REG(REG_BLDCNT) >> layer) & 0x01)                                     \

// For color blending operations, will create a mask that has in bit
// 10 if the layer is target B, and bit 9 if the layer is target A.

#define color_combine_mask(layer)                                             \
  ((color_combine_mask_a(layer) | ((pIO_REG(REG_BLDCNT) >> (layer + 7)) & 0x02)) << 9) \

// For alpha blending renderers, draw the palette index (9bpp) and
// layer bits rather than the raw RGB. For the base this should write to
// the 32bit location directly.

#define tile_expand_base_alpha(index)                                         \
  dest_ptr[index] = current_pixel | pixel_combine                             \

#define tile_expand_base_bg(index)                                            \
  dest_ptr[index] = bg_combine                                                \


// For layered (transparent) writes this should shift the "stack" and write
// to the bottom. This will preserve the topmost pixel and the most recent
// one.

#define tile_expand_transparent_alpha(index)                                  \
  dest_ptr[index] = (dest_ptr[index] << 16) | current_pixel | pixel_combine   \

// OBJ should only shift if the top isn't already OBJ
#define tile_expand_transparent_alpha_obj(index)                              \
  dest = dest_ptr[index];                                                     \
  if ((dest & 0x00000100) != 0)                                               \
  {                                                                           \
    dest_ptr[index] = (dest & 0xFFFF0000) | current_pixel | pixel_combine;    \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    dest_ptr[index] = (dest << 16) | current_pixel | pixel_combine;           \
  }                                                                           \


// The same in lines where only some OBJs have transparency. All of them are a single
// layer, so one with transparency that is drawn over one without it is blended with the BG
// below both. To keep that BG without blending the OBJs that have no transparency, for
// these the target B bit of the BG is moved to the next one (no_blend is 1).
#define tile_expand_transparent_partial_obj(index)                            \
  dest = dest_ptr[index];                                                     \
  dest = ((dest & 0x00000100) != 0) ? (dest & 0xFFFF0000) : (dest << 16);     \
  dest_ptr[index] = (dest & 0xF3FFFFFF) | (((dest | (dest >> 1)) & 0x04000000) << no_blend) |\
   current_pixel | pixel_combine;                                             \


// For color effects that don't need to preserve the previous layer.
// The color32 version should be used with 32bit wide dest_ptr so as to be
// compatible with alpha combine on top of it.

#define tile_expand_base_color16(index)                                       \
  dest_ptr[index] = current_pixel | pixel_combine                             \

#define tile_expand_transparent_color16(index)                                \
  tile_expand_base_color16(index)                                             \

#define tile_expand_base_color32(index)                                       \
  tile_expand_base_color16(index)                                             \

#define tile_expand_transparent_color32(index)                                \
  tile_expand_base_color16(index)                                             \


// Blend with the color that is already in the scanline. The intermediate values
// are the same as in blend_saturate_pixel.

#define tile_expand_transparent_direct(index)                                 \
  pixel_bottom = dest_ptr[index];                                             \
  pixel_bottom = (pixel_bottom | (pixel_bottom << 16)) & 0x03E07C1F;          \
  pixel_top = (blend_palette[current_pixel] + (pixel_bottom * blend_b)) >> 4; \
  if ((pixel_top & 0x04008020) != 0)                                          \
  {                                                                           \
    if ((pixel_top & 0x04000000) != 0)                                        \
      pixel_top |= 0x03E00000;                                                \
    if ((pixel_top & 0x00008000) != 0)                                        \
      pixel_top |= 0x00007C00;                                                \
    if ((pixel_top & 0x00000020) != 0)                                        \
      pixel_top |= 0x0000001F;                                                \
  }                                                                           \
  pixel_top &= 0x03E07C1F;                                                    \
  dest_ptr[index] = (pixel_top >> 16) | pixel_top;                            \


// The same when the target B keeps all its brightness, as games do with lights and
// flashes: blend_palette has the final amount to add, and nothing is multiplied.

#define tile_expand_transparent_direct_add(index)                             \
  pixel_bottom = dest_ptr[index];                                             \
  pixel_bottom = (pixel_bottom | (pixel_bottom << 16)) & 0x03E07C1F;          \
  pixel_top = blend_palette[current_pixel] + pixel_bottom;                    \
  if ((pixel_top & 0x04008020) != 0)                                          \
  {                                                                           \
    if ((pixel_top & 0x04000000) != 0)                                        \
      pixel_top |= 0x03E00000;                                                \
    if ((pixel_top & 0x00008000) != 0)                                        \
      pixel_top |= 0x00007C00;                                                \
    if ((pixel_top & 0x00000020) != 0)                                        \
      pixel_top |= 0x0000001F;                                                \
    pixel_top &= 0x03E07C1F;                                                  \
  }                                                                           \
  dest_ptr[index] = (pixel_top >> 16) | pixel_top;                            \


// Operations for isolation 8bpp pixels within 32bpp pixel blocks.

#define tile_8bpp_pixel_op_mask(op_param)                                     \
  current_pixel = current_pixels & 0xFF                                       \

#define tile_8bpp_pixel_op_shift_mask(shift)                                  \
  current_pixel = (current_pixels >> shift) & 0xFF                            \

#define tile_8bpp_pixel_op_shift(shift)                                       \
  current_pixel = current_pixels >> shift                                     \

#define tile_8bpp_pixel_op_none(shift)                                        \

// Base should always draw raw in 8bpp mode; color 0 will be drawn where
// color 0 is.

#define tile_8bpp_draw_base_normal(index)                                     \
  tile_expand_base_normal(index)                                              \

#define tile_8bpp_draw_base_alpha(index)                                      \
  if (current_pixel != 0)                                                     \
  {                                                                           \
    tile_expand_base_alpha(index);                                            \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    tile_expand_base_bg(index);                                               \
  }                                                                           \


#define tile_8bpp_draw_base_color16(index)                                    \
  tile_8bpp_draw_base_alpha(index)                                            \

#define tile_8bpp_draw_base_color32(index)                                    \
  tile_8bpp_draw_base_alpha(index)                                            \


#define tile_8bpp_draw_base(index, op, op_param, alpha_op)                    \
  tile_8bpp_pixel_op_##op(op_param);                                          \
  tile_8bpp_draw_base_##alpha_op(index);                                      \

// Transparent (layered) writes should only replace what is there if the
// pixel is not transparent (zero)

#define tile_8bpp_draw_transparent(index, op, op_param, alpha_op)             \
  tile_8bpp_pixel_op_##op(op_param);                                          \
  if (current_pixel != 0)                                                     \
  {                                                                           \
    tile_expand_transparent_##alpha_op(index);                                \
  }                                                                           \

#define tile_8bpp_draw_copy(index, op, op_param, alpha_op)                    \
  tile_8bpp_pixel_op_##op(op_param);                                          \
  if (current_pixel != 0)                                                     \
  {                                                                           \
    tile_expand_copy(index);                                                  \
  }                                                                           \

// Get the current tile from the map in 8bpp mode

#define get_tile_8bpp()                                                       \
  current_tile = *map_ptr;                                                    \
  tile_ptr = tile_base + ((current_tile & 0x3FF) * 64);                       \


// Draw half of a tile in 8bpp mode, for base renderer

#define tile_8bpp_draw_four_noflip(index, combine_op, alpha_op)               \
  tile_8bpp_draw_##combine_op(index + 0, mask,        0, alpha_op);           \
  tile_8bpp_draw_##combine_op(index + 1, shift_mask,  8, alpha_op);           \
  tile_8bpp_draw_##combine_op(index + 2, shift_mask, 16, alpha_op);           \
  tile_8bpp_draw_##combine_op(index + 3, shift,      24, alpha_op);           \


// Like the above, but draws the half-tile horizontally flipped

#define tile_8bpp_draw_four_flip(index, combine_op, alpha_op)                 \
  tile_8bpp_draw_##combine_op(index + 3, mask,        0, alpha_op);           \
  tile_8bpp_draw_##combine_op(index + 2, shift_mask,  8, alpha_op);           \
  tile_8bpp_draw_##combine_op(index + 1, shift_mask, 16, alpha_op);           \
  tile_8bpp_draw_##combine_op(index + 0, shift,      24, alpha_op);           \

#define tile_8bpp_draw_four_base(index, alpha_op, flip_op)                    \
  tile_8bpp_draw_four_##flip_op(index, base, alpha_op)                        \


// Draw half of a tile in 8bpp mode, for transparent renderer; as an
// optimization the entire thing is checked against zero (in transparent
// capable renders it is more likely for the pixels to be transparent than
// opaque)

#define tile_8bpp_draw_four_transparent(index, alpha_op, flip_op)             \
  if (current_pixels != 0)                                                    \
  {                                                                           \
    tile_8bpp_draw_four_##flip_op(index, transparent, alpha_op);              \
  }                                                                           \

#define tile_8bpp_draw_four_copy(index, alpha_op, flip_op)                    \
  if (current_pixels != 0)                                                    \
  {                                                                           \
    tile_8bpp_draw_four_##flip_op(index, copy, alpha_op);                     \
  }                                                                           \

// Helper macro for drawing 8bpp tiles clipped against the edge of the screen

#define partial_tile_8bpp(combine_op, alpha_op)                               \
  for (i = 0; i < partial_tile_run; i++)                                      \
  {                                                                           \
    tile_8bpp_draw_##combine_op(0, mask, 0, alpha_op);                        \
    current_pixels >>= 8;                                                     \
    advance_dest_ptr_##combine_op(1);                                         \
  }                                                                           \


// Draws 8bpp tiles clipped against the left side of the screen,
// partial_tile_offset indicates how much clipped in it is, partial_tile_run
// indicates how much it should draw.

#define partial_tile_right_noflip_8bpp(combine_op, alpha_op)                  \
  if (partial_tile_offset >= 4)                                               \
  {                                                                           \
    current_pixels = *((u32 *)(tile_ptr + 4)) >> ((partial_tile_offset - 4) * 8); \
    partial_tile_8bpp(combine_op, alpha_op);                                  \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    partial_tile_run -= 4;                                                    \
    current_pixels = *((u32 *)tile_ptr) >> (partial_tile_offset * 8);         \
    partial_tile_8bpp(combine_op, alpha_op);                                  \
    current_pixels = *((u32 *)(tile_ptr + 4));                                \
    tile_8bpp_draw_four_##combine_op(0, alpha_op, noflip);                    \
    advance_dest_ptr_##combine_op(4);                                         \
  }                                                                           \


// Draws 8bpp tiles clipped against both the left and right side of the
// screen, IE, runs of less than 8 - partial_tile_offset.

#define partial_tile_mid_noflip_8bpp(combine_op, alpha_op)                    \
  if (partial_tile_offset >= 4)                                               \
  {                                                                           \
    current_pixels = *((u32 *)(tile_ptr + 4)) >> ((partial_tile_offset - 4) * 8); \
    partial_tile_8bpp(combine_op, alpha_op);                                  \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    current_pixels = *((u32 *)tile_ptr) >> (partial_tile_offset * 8);         \
    if ((partial_tile_offset + partial_tile_run) > 4)                         \
    {                                                                         \
      u32 old_run = partial_tile_run;                                         \
      partial_tile_run = 4 - partial_tile_offset;                             \
      partial_tile_8bpp(combine_op, alpha_op);                                \
      partial_tile_run = old_run - partial_tile_run;                          \
      current_pixels = *((u32 *)(tile_ptr + 4));                              \
      partial_tile_8bpp(combine_op, alpha_op);                                \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      partial_tile_8bpp(combine_op, alpha_op);                                \
    }                                                                         \
  }                                                                           \


// Draws 8bpp tiles clipped against the right side of the screen,
// partial_tile_run indicates how much there is to draw.

#define partial_tile_left_noflip_8bpp(combine_op, alpha_op)                   \
  if (partial_tile_run >= 4)                                                  \
  {                                                                           \
    current_pixels = *((u32 *)tile_ptr);                                      \
    tile_8bpp_draw_four_##combine_op(0, alpha_op, noflip);                    \
    advance_dest_ptr_##combine_op(4);                                         \
    tile_ptr += 4;                                                            \
    partial_tile_run -= 4;                                                    \
  }                                                                           \
  current_pixels = *((u32 *)(tile_ptr));                                      \
  partial_tile_8bpp(combine_op, alpha_op);                                    \


// Draws a non-clipped (complete) 8bpp tile.

#define tile_noflip_8bpp(combine_op, alpha_op)                                \
  current_pixels = *((u32 *)tile_ptr);                                        \
  tile_8bpp_draw_four_##combine_op(0, alpha_op, noflip);                      \
  current_pixels = *((u32 *)(tile_ptr + 4));                                  \
  tile_8bpp_draw_four_##combine_op(4, alpha_op, noflip);                      \


// Like the above versions but draws flipped tiles.

#define partial_tile_flip_8bpp(combine_op, alpha_op)                          \
  for (i = 0; i < partial_tile_run; i++)                                      \
  {                                                                           \
    tile_8bpp_draw_##combine_op(0, shift, 24, alpha_op);                      \
    current_pixels <<= 8;                                                     \
    advance_dest_ptr_##combine_op(1);                                         \
  }                                                                           \

#define partial_tile_right_flip_8bpp(combine_op, alpha_op)                    \
  if (partial_tile_offset >= 4)                                               \
  {                                                                           \
    current_pixels = *((u32 *)tile_ptr) << ((partial_tile_offset - 4) * 8);   \
    partial_tile_flip_8bpp(combine_op, alpha_op);                             \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    partial_tile_run -= 4;                                                    \
    current_pixels = *((u32 *)(tile_ptr + 4)) << ((partial_tile_offset - 4) * 8); \
    partial_tile_flip_8bpp(combine_op, alpha_op);                             \
    current_pixels = *((u32 *)tile_ptr);                                      \
    tile_8bpp_draw_four_##combine_op(0, alpha_op, flip);                      \
    advance_dest_ptr_##combine_op(4);                                         \
  }                                                                           \

#define partial_tile_mid_flip_8bpp(combine_op, alpha_op)                      \
  if (partial_tile_offset >= 4)                                               \
  {                                                                           \
    current_pixels = *((u32 *)tile_ptr) << ((partial_tile_offset - 4) * 8);   \
    partial_tile_flip_8bpp(combine_op, alpha_op);                             \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    current_pixels = *((u32 *)(tile_ptr + 4)) << ((partial_tile_offset - 4) * 8); \
                                                                              \
    if ((partial_tile_offset + partial_tile_run) > 4)                         \
    {                                                                         \
      u32 old_run = partial_tile_run;                                         \
      partial_tile_run = 4 - partial_tile_offset;                             \
      partial_tile_flip_8bpp(combine_op, alpha_op);                           \
      partial_tile_run = old_run - partial_tile_run;                          \
      current_pixels = *((u32 *)(tile_ptr));                                  \
      partial_tile_flip_8bpp(combine_op, alpha_op);                           \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      partial_tile_flip_8bpp(combine_op, alpha_op);                           \
    }                                                                         \
  }                                                                           \

#define partial_tile_left_flip_8bpp(combine_op, alpha_op)                     \
  if (partial_tile_run >= 4)                                                  \
  {                                                                           \
    current_pixels = *((u32 *)(tile_ptr + 4));                                \
    tile_8bpp_draw_four_##combine_op(0, alpha_op, flip);                      \
    advance_dest_ptr_##combine_op(4);                                         \
    tile_ptr -= 4;                                                            \
    partial_tile_run -= 4;                                                    \
  }                                                                           \
  current_pixels = *((u32 *)(tile_ptr + 4));                                  \
  partial_tile_flip_8bpp(combine_op, alpha_op);                               \

#define tile_flip_8bpp(combine_op, alpha_op)                                  \
  current_pixels = *((u32 *)(tile_ptr + 4));                                  \
  tile_8bpp_draw_four_##combine_op(0, alpha_op, flip);                        \
  current_pixels = *((u32 *)tile_ptr);                                        \
  tile_8bpp_draw_four_##combine_op(4, alpha_op, flip);                        \


// Operations for isolating 4bpp tiles in a 32bit block

#define tile_4bpp_pixel_op_mask(op_param)                                     \
  current_pixel = current_pixels & 0x0F                                       \

#define tile_4bpp_pixel_op_shift_mask(shift)                                  \
  current_pixel = (current_pixels >> shift) & 0x0F                            \

#define tile_4bpp_pixel_op_shift(shift)                                       \
  current_pixel = current_pixels >> shift                                     \

#define tile_4bpp_pixel_op_none(op_param)                                     \

// Draws a single 4bpp pixel as base, normal renderer; checks to see if the
// pixel is zero because if so the current palette should not be applied.
// These ifs can be replaced with a lookup table, may or may not be superior
// this way, should be benchmarked. The lookup table would be from 0-255
// identity map except for multiples of 16, which would map to 0.

#define tile_4bpp_draw_base_normal(index)                                     \
  if (current_pixel != 0)                                                     \
  {                                                                           \
    current_pixel |= current_palette;                                         \
    tile_expand_base_normal(index);                                           \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    tile_expand_base_normal(index);                                           \
  }                                                                           \


#define tile_4bpp_draw_base_alpha(index)                                      \
  if (current_pixel != 0)                                                     \
  {                                                                           \
    current_pixel |= current_palette;                                         \
    tile_expand_base_alpha(index);                                            \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    tile_expand_base_bg(index);                                               \
  }                                                                           \

#define tile_4bpp_draw_base_color16(index)                                    \
  tile_4bpp_draw_base_alpha(index)                                            \

#define tile_4bpp_draw_base_color32(index)                                    \
  tile_4bpp_draw_base_alpha(index)                                            \


#define tile_4bpp_draw_base(index, op, op_param, alpha_op)                    \
  tile_4bpp_pixel_op_##op(op_param);                                          \
  tile_4bpp_draw_base_##alpha_op(index);                                      \


// Draws a single 4bpp pixel as layered, if not transparent.

#define tile_4bpp_draw_transparent(index, op, op_param, alpha_op)             \
  tile_4bpp_pixel_op_##op(op_param);                                          \
  if (current_pixel != 0)                                                     \
  {                                                                           \
    current_pixel |= current_palette;                                         \
    tile_expand_transparent_##alpha_op(index);                                \
  }                                                                           \

#define tile_4bpp_draw_copy(index, op, op_param, alpha_op)                    \
  tile_4bpp_pixel_op_##op(op_param);                                          \
  if (current_pixel != 0)                                                     \
  {                                                                           \
    current_pixel |= current_palette;                                         \
    tile_expand_copy(index);                                                  \
  }                                                                           \


// Draws eight background pixels in transparent mode, for alpha or normal
// renderers.

#define tile_4bpp_draw_eight_base_zero(value)                                 \
  dest_ptr[0] = value;                                                        \
  dest_ptr[1] = value;                                                        \
  dest_ptr[2] = value;                                                        \
  dest_ptr[3] = value;                                                        \
  dest_ptr[4] = value;                                                        \
  dest_ptr[5] = value;                                                        \
  dest_ptr[6] = value;                                                        \
  dest_ptr[7] = value;                                                        \


// Draws eight background pixels for the alpha renderer, basically color zero
// with the background flag high.

#define tile_4bpp_draw_eight_base_zero_alpha()                                \
  tile_4bpp_draw_eight_base_zero(bg_combine)                                  \

#define tile_4bpp_draw_eight_base_zero_color16()                              \
  tile_4bpp_draw_eight_base_zero_alpha()                                      \

#define tile_4bpp_draw_eight_base_zero_color32()                              \
  tile_4bpp_draw_eight_base_zero_alpha()                                      \


// Draws eight background pixels for the normal renderer, just a bunch of
// zeros.

#define tile_4bpp_draw_eight_base_zero_normal()                               \
  current_pixel = palette[0];                                                 \
  tile_4bpp_draw_eight_base_zero(current_pixel);                              \


// Draws eight 4bpp pixels.

#define tile_4bpp_draw_eight_noflip(combine_op, alpha_op)                     \
  tile_4bpp_draw_##combine_op(0, mask,        0, alpha_op);                   \
  tile_4bpp_draw_##combine_op(1, shift_mask,  4, alpha_op);                   \
  tile_4bpp_draw_##combine_op(2, shift_mask,  8, alpha_op);                   \
  tile_4bpp_draw_##combine_op(3, shift_mask, 12, alpha_op);                   \
  tile_4bpp_draw_##combine_op(4, shift_mask, 16, alpha_op);                   \
  tile_4bpp_draw_##combine_op(5, shift_mask, 20, alpha_op);                   \
  tile_4bpp_draw_##combine_op(6, shift_mask, 24, alpha_op);                   \
  tile_4bpp_draw_##combine_op(7, shift,      28, alpha_op);                   \


// Draws eight 4bpp pixels in reverse order (for hflip).

#define tile_4bpp_draw_eight_flip(combine_op, alpha_op)                       \
  tile_4bpp_draw_##combine_op(7, mask,        0, alpha_op);                   \
  tile_4bpp_draw_##combine_op(6, shift_mask,  4, alpha_op);                   \
  tile_4bpp_draw_##combine_op(5, shift_mask,  8, alpha_op);                   \
  tile_4bpp_draw_##combine_op(4, shift_mask, 12, alpha_op);                   \
  tile_4bpp_draw_##combine_op(3, shift_mask, 16, alpha_op);                   \
  tile_4bpp_draw_##combine_op(2, shift_mask, 20, alpha_op);                   \
  tile_4bpp_draw_##combine_op(1, shift_mask, 24, alpha_op);                   \
  tile_4bpp_draw_##combine_op(0, shift,      28, alpha_op);                   \


// Tiles without any transparent pixel are very common, and they do not need to check
// every pixel. The color is taken directly from the palette of the tile: ins replaces
// the bits of the address that select one of its 16 colors.

#define tile_4bpp_is_opaque()                                                 \
  (((current_pixels - 0x11111111) & ~current_pixels & 0x88888888) == 0)       \

#define tile_4bpp_draw_opaque_pixel(index, shift)                             \
  __asm__("ins %0, %1, 1, 4" : "+r" (color_ptr) : "r" (current_pixels >> shift)); \
  dest_ptr[index] = *color_ptr;                                               \

#define tile_4bpp_draw_opaque_noflip()                                        \
  tile_4bpp_draw_opaque_pixel(0,  0);                                         \
  tile_4bpp_draw_opaque_pixel(1,  4);                                         \
  tile_4bpp_draw_opaque_pixel(2,  8);                                         \
  tile_4bpp_draw_opaque_pixel(3, 12);                                         \
  tile_4bpp_draw_opaque_pixel(4, 16);                                         \
  tile_4bpp_draw_opaque_pixel(5, 20);                                         \
  tile_4bpp_draw_opaque_pixel(6, 24);                                         \
  tile_4bpp_draw_opaque_pixel(7, 28);                                         \

#define tile_4bpp_draw_opaque_flip()                                          \
  tile_4bpp_draw_opaque_pixel(7,  0);                                         \
  tile_4bpp_draw_opaque_pixel(6,  4);                                         \
  tile_4bpp_draw_opaque_pixel(5,  8);                                         \
  tile_4bpp_draw_opaque_pixel(4, 12);                                         \
  tile_4bpp_draw_opaque_pixel(3, 16);                                         \
  tile_4bpp_draw_opaque_pixel(2, 20);                                         \
  tile_4bpp_draw_opaque_pixel(1, 24);                                         \
  tile_4bpp_draw_opaque_pixel(0, 28);                                         \

#define tile_4bpp_draw_visible_normal(combine_op, flip_op)                    \
  if (tile_4bpp_is_opaque())                                                  \
  {                                                                           \
    u16 *color_ptr = palette + current_palette;                               \
    tile_4bpp_draw_opaque_##flip_op();                                        \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    tile_4bpp_draw_eight_##flip_op(combine_op, normal);                       \
  }                                                                           \

#define tile_4bpp_draw_visible_alpha(combine_op, flip_op)                     \
  tile_4bpp_draw_eight_##flip_op(combine_op, alpha)                           \

#define tile_4bpp_draw_visible_color16(combine_op, flip_op)                   \
  tile_4bpp_draw_eight_##flip_op(combine_op, color16)                         \

#define tile_4bpp_draw_visible_color32(combine_op, flip_op)                   \
  tile_4bpp_draw_eight_##flip_op(combine_op, color32)                         \

#define tile_4bpp_draw_visible_direct(combine_op, flip_op)                    \
  tile_4bpp_draw_eight_##flip_op(combine_op, direct)                          \

#define tile_4bpp_draw_visible_direct_add(combine_op, flip_op)                \
  tile_4bpp_draw_eight_##flip_op(combine_op, direct_add)                      \

#define tile_4bpp_draw_visible_partial_obj(combine_op, flip_op)               \
  tile_4bpp_draw_eight_##flip_op(combine_op, partial_obj)                     \

#define tile_4bpp_draw_visible_alpha_obj(combine_op, flip_op)                 \
  tile_4bpp_draw_eight_##flip_op(combine_op, alpha_obj)                       \

#define tile_4bpp_draw_visible_partial_alpha(combine_op, flip_op)             \
  tile_4bpp_draw_eight_##flip_op(combine_op, partial_alpha)                   \


// Draws eight 4bpp pixels in base mode, checks if all are zero, if so draws
// the appropriate background pixels.

#define tile_4bpp_draw_eight_base(alpha_op, flip_op)                          \
  if (current_pixels != 0)                                                    \
  {                                                                           \
    tile_4bpp_draw_visible_##alpha_op(base, flip_op);                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    tile_4bpp_draw_eight_base_zero_##alpha_op();                              \
  }                                                                           \


// Draws eight 4bpp pixels in transparent (layered) mode, checks if all are
// zero and if so draws nothing.

#define tile_4bpp_draw_eight_transparent(alpha_op, flip_op)                   \
  if (current_pixels != 0)                                                    \
  {                                                                           \
    tile_4bpp_draw_visible_##alpha_op(transparent, flip_op);                  \
  }                                                                           \


#define tile_4bpp_draw_eight_copy(alpha_op, flip_op)                          \
  if (current_pixels != 0)                                                    \
  {                                                                           \
    tile_4bpp_draw_eight_##flip_op(copy, alpha_op);                           \
  }                                                                           \

// Gets the current tile in 4bpp mode, also getting the current palette and
// the pixel block.

#define get_tile_4bpp()                                                       \
  current_tile = *map_ptr;                                                    \
  current_palette = (current_tile >> 12) << 4;                                \
  tile_ptr = tile_base + ((current_tile & 0x3FF) * 32);                       \


// Helper macro for drawing clipped 4bpp tiles.

#define partial_tile_4bpp(combine_op, alpha_op)                               \
  for (i = 0; i < partial_tile_run; i++)                                      \
  {                                                                           \
    tile_4bpp_draw_##combine_op(0, mask, 0, alpha_op);                        \
    current_pixels >>= 4;                                                     \
    advance_dest_ptr_##combine_op(1);                                         \
  }                                                                           \


// Draws a 4bpp tile clipped against the left edge of the screen.
// partial_tile_offset is how far in it's clipped, partial_tile_run is
// how many to draw.

#define partial_tile_right_noflip_4bpp(combine_op, alpha_op)                  \
  current_pixels = *((u32 *)tile_ptr) >> (partial_tile_offset * 4);           \
  partial_tile_4bpp(combine_op, alpha_op);                                    \


// Draws a 4bpp tile clipped against both edges of the screen, same as right.

#define partial_tile_mid_noflip_4bpp(combine_op, alpha_op)                    \
  partial_tile_right_noflip_4bpp(combine_op, alpha_op)                        \


// Draws a 4bpp tile clipped against the right edge of the screen.
// partial_tile_offset is how many to draw.

#define partial_tile_left_noflip_4bpp(combine_op, alpha_op)                   \
  current_pixels = *((u32 *)tile_ptr);                                        \
  partial_tile_4bpp(combine_op, alpha_op);                                    \


// Draws a complete 4bpp tile row (not clipped)
#define tile_noflip_4bpp(combine_op, alpha_op)                                \
  current_pixels = *((u32 *)tile_ptr);                                        \
  tile_4bpp_draw_eight_##combine_op(alpha_op, noflip);                        \


// Like the above, but draws flipped tiles.

#define partial_tile_flip_4bpp(combine_op, alpha_op)                          \
  for (i = 0; i < partial_tile_run; i++)                                      \
  {                                                                           \
    tile_4bpp_draw_##combine_op(0, shift, 28, alpha_op);                      \
    current_pixels <<= 4;                                                     \
    advance_dest_ptr_##combine_op(1);                                         \
  }                                                                           \

#define partial_tile_right_flip_4bpp(combine_op, alpha_op)                    \
  current_pixels = *((u32 *)tile_ptr) << (partial_tile_offset * 4);           \
  partial_tile_flip_4bpp(combine_op, alpha_op);                               \

#define partial_tile_mid_flip_4bpp(combine_op, alpha_op)                      \
  partial_tile_right_flip_4bpp(combine_op, alpha_op)                          \

#define partial_tile_left_flip_4bpp(combine_op, alpha_op)                     \
  current_pixels = *((u32 *)tile_ptr);                                        \
  partial_tile_flip_4bpp(combine_op, alpha_op)                                \

#define tile_flip_4bpp(combine_op, alpha_op)                                  \
  current_pixels = *((u32 *)tile_ptr);                                        \
  tile_4bpp_draw_eight_##combine_op(alpha_op, flip);                          \


// Draws a single (partial or complete) tile from the tilemap, flipping
// as necessary.

#define single_tile_map(tile_type, combine_op, color_depth, alpha_op)         \
  get_tile_##color_depth();                                                   \
  if ((current_tile & 0x800) != 0)                                            \
  {                                                                           \
    tile_ptr += vertical_pixel_flip;                                          \
  }                                                                           \
                                                                              \
  if ((current_tile & 0x400) != 0)                                            \
  {                                                                           \
    tile_type##_flip_##color_depth(combine_op, alpha_op);                     \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    tile_type##_noflip_##color_depth(combine_op, alpha_op);                   \
  }                                                                           \


// Draws multiple sequential tiles from the tilemap, hflips and vflips as
// necessary.

#define multiple_tile_map(combine_op, color_depth, alpha_op)                  \
  for (i = 0; i < tile_run; i++)                                             \
  {                                                                           \
    single_tile_map(tile, combine_op, color_depth, alpha_op);                 \
    advance_dest_ptr_##combine_op(8);                                         \
    map_ptr++;                                                                \
  }                                                                           \

// Draws a partial tile from a tilemap clipped against the left edge of the
// screen.

#define partial_tile_right_map(combine_op, color_depth, alpha_op)             \
  single_tile_map(partial_tile_right, combine_op, color_depth, alpha_op);     \
  map_ptr++;                                                                  \

// Draws a partial tile from a tilemap clipped against both edges of the
// screen.

#define partial_tile_mid_map(combine_op, color_depth, alpha_op)               \
  single_tile_map(partial_tile_mid, combine_op, color_depth, alpha_op)        \

// Draws a partial tile from a tilemap clipped against the right edge of the
// screen.

#define partial_tile_left_map(combine_op, color_depth, alpha_op)              \
  single_tile_map(partial_tile_left, combine_op, color_depth, alpha_op)       \


// Byte lengths of complete tiles and tile rows in 4bpp and 8bpp.

#define tile_size_4bpp 32
#define tile_size_8bpp 64

#define tile_width_4bpp 4
#define tile_width_8bpp 8


// Advances a non-flipped 4bpp obj to the next tile.

#define obj_advance_noflip_4bpp()                                             \
  obj_tile_offset += tile_size_4bpp                                           \

// Advances a non-flipped 8bpp obj to the next tile.

#define obj_advance_noflip_8bpp()                                             \
  obj_tile_offset += tile_size_8bpp                                           \

// Advances a flipped 4bpp obj to the next tile.

#define obj_advance_flip_4bpp()                                               \
  obj_tile_offset -= tile_size_4bpp                                           \

// Advances a flipped 8bpp obj to the next tile.

#define obj_advance_flip_8bpp()                                               \
  obj_tile_offset -= tile_size_8bpp                                           \


// Draws multiple sequential tiles from an obj, flip_op determines if it should
// be flipped or not (set to flip or noflip)

#ifdef PSP_SPRITE_OPTIMIZATIONS
#define multiple_tile_obj(combine_op, color_depth, alpha_op, flip_op)         \
  if (tile_run >= 4) {                               \
    /* Unrolled loop for better performance on sprite-heavy games */         \
    u32 unroll_count = tile_run >> 2;                                         \
    u32 remainder = tile_run & 3;                                             \
    for (i = 0; i < unroll_count; i++) {                                     \
      obj_tile_offset &= 0x7FFF;                                             \
      tile_ptr = obj_tile_base + obj_tile_offset;                             \
      tile_##flip_op##_##color_depth(combine_op, alpha_op);                   \
      obj_advance_##flip_op##_##color_depth();                               \
      advance_dest_ptr_##combine_op(8);                                       \
      obj_tile_offset &= 0x7FFF;                                             \
      tile_ptr = obj_tile_base + obj_tile_offset;                             \
      tile_##flip_op##_##color_depth(combine_op, alpha_op);                   \
      obj_advance_##flip_op##_##color_depth();                               \
      advance_dest_ptr_##combine_op(8);                                       \
      obj_tile_offset &= 0x7FFF;                                             \
      tile_ptr = obj_tile_base + obj_tile_offset;                             \
      tile_##flip_op##_##color_depth(combine_op, alpha_op);                   \
      obj_advance_##flip_op##_##color_depth();                               \
      advance_dest_ptr_##combine_op(8);                                       \
      obj_tile_offset &= 0x7FFF;                                             \
      tile_ptr = obj_tile_base + obj_tile_offset;                             \
      tile_##flip_op##_##color_depth(combine_op, alpha_op);                   \
      obj_advance_##flip_op##_##color_depth();                               \
      advance_dest_ptr_##combine_op(8);                                       \
    }                                                                         \
    for (i = 0; i < remainder; i++) {                                         \
      obj_tile_offset &= 0x7FFF;                                             \
      tile_ptr = obj_tile_base + obj_tile_offset;                             \
      tile_##flip_op##_##color_depth(combine_op, alpha_op);                   \
      obj_advance_##flip_op##_##color_depth();                               \
      advance_dest_ptr_##combine_op(8);                                       \
    }                                                                         \
  } else {                                                                    \
    for (i = 0; i < tile_run; i++)                                            \
    {                                                                         \
      obj_tile_offset &= 0x7FFF;                                             \
      tile_ptr = obj_tile_base + obj_tile_offset;                             \
      tile_##flip_op##_##color_depth(combine_op, alpha_op);                   \
      obj_advance_##flip_op##_##color_depth();                               \
      advance_dest_ptr_##combine_op(8);                                       \
    }                                                                         \
  }
#else
#define multiple_tile_obj(combine_op, color_depth, alpha_op, flip_op)         \
  for (i = 0; i < tile_run; i++)                                              \
  {                                                                           \
    obj_tile_offset &= 0x7FFF;                                                \
    tile_ptr = obj_tile_base + obj_tile_offset;                               \
    tile_##flip_op##_##color_depth(combine_op, alpha_op);                     \
    obj_advance_##flip_op##_##color_depth();                                  \
    advance_dest_ptr_##combine_op(8);                                         \
  }
#endif                                                                           \


// Draws an obj's tile clipped against the left side of the screen

#define partial_tile_right_obj(combine_op, color_depth, alpha_op, flip_op)    \
  obj_tile_offset &= 0x7FFF;                                                  \
  tile_ptr = obj_tile_base + obj_tile_offset;                                 \
  partial_tile_right_##flip_op##_##color_depth(combine_op, alpha_op);         \
  obj_advance_##flip_op##_##color_depth();                                    \

// Draws an obj's tile clipped against both sides of the screen

#define partial_tile_mid_obj(combine_op, color_depth, alpha_op, flip_op)      \
  obj_tile_offset &= 0x7FFF;                                                  \
  tile_ptr = obj_tile_base + obj_tile_offset;                                 \
  partial_tile_mid_##flip_op##_##color_depth(combine_op, alpha_op);           \

// Draws an obj's tile clipped against the right side of the screen

#define partial_tile_left_obj(combine_op, color_depth, alpha_op, flip_op)     \
  obj_tile_offset &= 0x7FFF;                                                  \
  tile_ptr = obj_tile_base + obj_tile_offset;                                 \
  partial_tile_left_##flip_op##_##color_depth(combine_op, alpha_op);          \


// Extra variables specific for 8bpp/4bpp tile renderers.

#define tile_extra_variables_8bpp()                                           \

#define tile_extra_variables_4bpp()                                           \
  u32 current_palette                                                         \


// Render a single scanline of text tiles

#define tile_render(color_depth, combine_op, alpha_op)                        \
{                                                                             \
  u32 vertical_pixel_offset = (vertical_offset & 7) * tile_width_##color_depth; \
  u32 vertical_pixel_flip = ((tile_size_##color_depth - tile_width_##color_depth) - vertical_pixel_offset) - vertical_pixel_offset; \
  tile_extra_variables_##color_depth();                                       \
  /* DISABLED tile base caching - causes water transparency issues */         \
  u8 *tile_base = vram + ((((bg_control >> 2) & 0x03) << 14) + vertical_pixel_offset); \
  u32 pixel_run = 256 - (horizontal_offset & 0xFF);                          \
  u32 current_tile;                                                           \
                                                                              \
  map_base += (((vertical_offset & 0xFF) >> 3) << 5);                         \
  partial_tile_offset = (horizontal_offset & 7);                              \
                                                                              \
  if (pixel_run >= end)                                                       \
  {                                                                           \
    if (partial_tile_offset != 0)                                             \
    {                                                                         \
      partial_tile_run = 8 - partial_tile_offset;                             \
      if (end < partial_tile_run)                                             \
      {                                                                       \
        partial_tile_run = end;                                               \
        partial_tile_mid_map(combine_op, color_depth, alpha_op);              \
        return;                                                               \
      }                                                                       \
      else                                                                    \
      {                                                                       \
        end -= partial_tile_run;                                              \
        partial_tile_right_map(combine_op, color_depth, alpha_op);            \
      }                                                                       \
    }                                                                         \
                                                                              \
    tile_run = end >> 3;                                                      \
    multiple_tile_map(combine_op, color_depth, alpha_op);                     \
                                                                              \
    partial_tile_run = end & 7;                                               \
                                                                              \
    if (partial_tile_run != 0)                                                \
    {                                                                         \
      partial_tile_left_map(combine_op, color_depth, alpha_op);               \
    }                                                                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    if (partial_tile_offset != 0)                                             \
    {                                                                         \
      partial_tile_run = 8 - partial_tile_offset;                             \
      partial_tile_right_map(combine_op, color_depth, alpha_op);              \
    }                                                                         \
                                                                              \
    tile_run = (pixel_run - partial_tile_run) >> 3;                            \
    multiple_tile_map(combine_op, color_depth, alpha_op);                     \
    map_ptr = second_ptr;                                                     \
    end -= pixel_run;                                                         \
    tile_run = end >> 3;                                                      \
    multiple_tile_map(combine_op, color_depth, alpha_op);                     \
                                                                              \
    partial_tile_run = end & 7;                                               \
    if (partial_tile_run != 0)                                                \
    {                                                                         \
      partial_tile_left_map(combine_op, color_depth, alpha_op);               \
    }                                                                         \
  }                                                                           \
}                                                                             \


// If rendering a scanline that is not a target A then there's no point in
// keeping what's underneath it because it can't blend with it.

#define render_scanline_skip_alpha(bg_type, combine_op)                       \
  if ((pixel_combine & 0x00000200) == 0)                                      \
  {                                                                           \
    render_scanline_##bg_type##_##combine_op##_color32(layer, start, end, scanline); \
    return;                                                                   \
  }                                                                           \


#define render_scanline_extra_variables_base_normal(bg_type)                  \
  u16 *palette = screen_palette                                               \

#define render_scanline_extra_variables_base_alpha(bg_type)                   \
  u32 bg_combine = color_combine_mask(5);                                     \
  u32 pixel_combine = color_combine_mask(layer) | (bg_combine << 16);         \
  render_scanline_skip_alpha(bg_type, base);                                  \

#define render_scanline_extra_variables_base_color()                          \
  u32 bg_combine = color_combine_mask(5);                                     \
  u32 pixel_combine = color_combine_mask(layer);                              \

#define render_scanline_extra_variables_base_color16(bg_type)                 \
  render_scanline_extra_variables_base_color()                                \

#define render_scanline_extra_variables_base_color32(bg_type)                 \
  render_scanline_extra_variables_base_color()                                \


#define render_scanline_extra_variables_transparent_normal(bg_type)           \
  render_scanline_extra_variables_base_normal(bg_type)                        \

#define render_scanline_extra_variables_transparent_alpha(bg_type)            \
  u32 pixel_combine = color_combine_mask(layer);                              \
  render_scanline_skip_alpha(bg_type, transparent);                           \

#define render_scanline_extra_variables_transparent_color()                   \
  u32 pixel_combine = color_combine_mask(layer)                               \

#define render_scanline_extra_variables_transparent_color16(bg_type)          \
  render_scanline_extra_variables_transparent_color()                         \

#define render_scanline_extra_variables_transparent_color32(bg_type)          \
  render_scanline_extra_variables_transparent_color()                         \

// Colors of the BG palette, expanded and multiplied by the weight of the target A.
// Only calculated again if the palette, the weight or the use changes. With is_add
// they are also divided, ready to be added.

static u32 ALIGN_DATA blend_palette[256];

typedef u32 __attribute__((may_alias)) PixelPair;

static u32 blend_palette_is_old = 1;

// The palette with the color options, and without the bit that the screen does not use.
// The game can not change its palette without drawing the pending lines before, so this
// is only looked at once for each group of lines, and costs nothing for each pixel.

static void update_screen_palette(void)
{
  static u32 ALIGN_DATA last_palette[256];
  static u32 last_table_version = 0;
  const PixelPair *source = (const PixelPair *)palette_ram;
  PixelPair *dest = (PixelPair *)screen_palette;
  const u32 is_new_table = (color_table_version != last_table_version);
  u32 i;

  if (is_color_table_used == 0)
  {
    for (i = 0; i < 256; i++)
      dest[i] = source[i] & 0x7FFF7FFF;
  }
  else
  {
    for (i = 0; i < 256; i++)
    {
      const u32 colors = source[i];

      if ((colors != last_palette[i]) || (is_new_table != 0))
      {
        dest[i] = (u32)color_table[colors & 0x7FFF] | ((u32)color_table[(colors >> 16) & 0x7FFF] << 16);
        last_palette[i] = colors;
      }
    }

    last_table_version = color_table_version;
  }

  palette_update = 0;
  blend_palette_is_old = 1;
}

static void update_blend_palette(u32 blend_a, u32 is_add)
{
  static u32 last_blend_a = ~0u;
  static u32 last_is_add = 0;
  u32 i;

  if ((blend_palette_is_old == 0) && (blend_a == last_blend_a) && (is_add == last_is_add))
    return;

  for (i = 0; i < 256; i++)
  {
    u32 color = screen_palette[i];
    color = ((color | (color << 16)) & 0x03E07C1F) * blend_a;
    blend_palette[i] = (is_add != 0) ? ((color >> 4) & 0x03E07C1F) : color;
  }

  blend_palette_is_old = 0;
  last_blend_a = blend_a;
  last_is_add = is_add;
}

#define render_scanline_extra_variables_transparent_direct(bg_type)           \
  u32 pixel_top, pixel_bottom;                                                \
  u32 blend_a = pIO_REG(REG_BLDALPHA) & 0x1F;                                 \
  u32 blend_b = (pIO_REG(REG_BLDALPHA) >> 8) & 0x1F;                          \
  blend_a = LIMIT_MAX(blend_a, 16);                                           \
  blend_b = LIMIT_MAX(blend_b, 16);                                           \
  update_blend_palette(blend_a, 0);                                           \

#define render_scanline_extra_variables_transparent_direct_add(bg_type)       \
  u32 pixel_top, pixel_bottom;                                                \
  u32 blend_a = pIO_REG(REG_BLDALPHA) & 0x1F;                                 \
  update_blend_palette(LIMIT_MAX(blend_a, 16), 1);                            \


// Build text scanline rendering functions.

#define render_scanline_text_builder(combine_op, alpha_op)                    \
static void render_scanline_text_##combine_op##_##alpha_op(u32 layer, u32 start, u32 end, void *scanline) \
{                                                                             \
  render_scanline_extra_variables_##combine_op##_##alpha_op(text);            \
  u16 bg_control = pIO_REG(REG_BG0CNT + layer);                               \
  u32 map_size = (bg_control >> 14) & 0x03;                                   \
  u32 map_width = map_widths[map_size];                                       \
/*u32 map_height = map_heights[map_size]; */                                  \
  u16 horizontal_offset = (pIO_REG(REG_BG0HOFS + (layer << 1)) + start) % 512; \
  u16 vertical_offset = (pIO_REG(REG_VCOUNT) + pIO_REG(REG_BG0VOFS + (layer << 1))) % 512; \
  u32 current_pixel;                                                          \
  u32 current_pixels;                                                         \
  u32 partial_tile_run = 0;                                                   \
  u32 partial_tile_offset;                                                    \
  u32 tile_run;                                                               \
  u32 i;                                                                      \
  render_scanline_dest_##alpha_op *dest_ptr = ((render_scanline_dest_##alpha_op *)scanline) + start; \
                                                                              \
  /* Optimize map base calculation - shift is faster than multiply */         \
  u16 *map_base = (u16 *)(vram + (((bg_control >> 8) & 0x1F) << 11));         \
  u16 *map_ptr, *second_ptr;                                                  \
  u8 *tile_ptr;                                                               \
                                                                              \
  end -= start;                                                               \
                                                                              \
  if (((map_size & 0x02) != 0) && (vertical_offset >= 256))                   \
  {                                                                           \
    map_base += ((map_width >> 3) << 5) + (((vertical_offset - 256) >> 3) << 5); \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    map_base += (((vertical_offset & 0xFF) >> 3) << 5);                       \
  }                                                                           \
                                                                              \
  if ((map_size & 0x01) != 0)                                                 \
  {                                                                           \
    if (horizontal_offset >= 256)                                             \
    {                                                                         \
      horizontal_offset -= 256;                                               \
      map_ptr = map_base + (32 * 32) + (horizontal_offset >> 3);               \
      second_ptr = map_base;                                                  \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      map_ptr = map_base + (horizontal_offset >> 3);                           \
      second_ptr = map_base + (32 * 32);                                      \
    }                                                                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    horizontal_offset &= 0xFF;                                                \
    map_ptr = map_base + (horizontal_offset >> 3);                             \
    second_ptr = map_base;                                                    \
  }                                                                           \
                                                                              \
  if ((bg_control & 0x80) != 0)                                               \
  {                                                                           \
    tile_render(8bpp, combine_op, alpha_op);                                  \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    tile_render(4bpp, combine_op, alpha_op);                                  \
  }                                                                           \
}                                                                             \

render_scanline_text_builder(base, normal);
render_scanline_text_builder(transparent, normal);
render_scanline_text_builder(base, color16);
render_scanline_text_builder(transparent, color16);
render_scanline_text_builder(base, color32);
render_scanline_text_builder(transparent, color32);
render_scanline_text_builder(base, alpha);
render_scanline_text_builder(transparent, alpha);
render_scanline_text_builder(transparent, direct);
render_scanline_text_builder(transparent, direct_add);


#define affine_render_bg_pixel_normal()                                       \
  current_pixel = screen_palette[0]                                           \

#define affine_render_bg_pixel_alpha()                                        \
  current_pixel = bg_combine                                                  \

#define affine_render_bg_pixel_color16()                                      \
  affine_render_bg_pixel_alpha()                                              \

#define affine_render_bg_pixel_color32()                                      \
  affine_render_bg_pixel_alpha()                                              \

#define affine_render_bg_pixel_base(alpha_op)                                 \
  affine_render_bg_pixel_##alpha_op()                                         \

#define affine_render_bg_pixel_transparent(alpha_op)                          \

#define affine_render_bg_pixel_copy(alpha_op)                                 \

#define affine_render_bg_base(alpha_op)                                       \
  dest_ptr[0] = current_pixel

#define affine_render_bg_transparent(alpha_op)                                \

#define affine_render_bg_copy(alpha_op)                                       \

#define affine_render_bg_remainder_base(alpha_op)                             \
  affine_render_bg_pixel_##alpha_op();                                        \
  for (; i < end; i++)                                                        \
  {                                                                           \
    affine_render_bg_base(alpha_op);                                          \
    advance_dest_ptr_base(1);                                                 \
  }                                                                           \

#define affine_render_bg_remainder_transparent(alpha_op)                      \

#define affine_render_bg_remainder_copy(alpha_op)                             \

#define affine_render_next(combine_op)                                        \
  source_x += dx;                                                             \
  source_y += dy;                                                             \
  advance_dest_ptr_##combine_op(1);                                           \

#define affine_render_scale_offset()                                          \
  tile_base += (pixel_y % 8) * 8;                                             \
  map_base += (pixel_y / 8) << map_pitch;                                     \

// A row of eight transparent pixels has nothing to draw, except in base layers.

#define affine_render_tile_visible_base()                                     \
  1                                                                           \

#define affine_render_tile_visible_transparent()                              \
  ((((u32 *)tile_ptr)[0] | ((u32 *)tile_ptr)[1]) != 0)                        \

// Number of pixels drawn until the source leaves the current tile (mask 0x7FF) or
// the current row of the tile (mask 0xFF).

static inline u32 affine_run(s32 source, s32 delta, s32 mask)
{
  s32 offset = source & mask;

  if (delta > 0)
    return (u32)(mask - offset + delta) / (u32)delta;

  if (delta < 0)
    return (u32)offset / (u32)(-delta) + 1;

  return GBA_SCREEN_WIDTH;
}

// Without rotation the whole scanline stays in one row of tiles, so look up each
// tile once and draw every pixel that comes from it. When moving forward, all the
// tiles but the first one take tile_run_min pixels or one more.

#define affine_render_scale_tile_setup()                                      \
  tile_run = affine_run(source_x, dx, 0x7FF);                                 \
  if ((dx > 0) && (dx <= 0x800))                                              \
  {                                                                           \
    tile_run_min = 0x800 / (u32)dx;                                           \
    tile_run_step = tile_run_min * dx;                                        \
  }                                                                           \

// Draw a pixel of the tile at twice its width.

#define affine_render_double_pixel(index, combine_op, alpha_op)               \
  double_pixel = tile_ptr[index];                                             \
  current_pixel = double_pixel;                                               \
  tile_8bpp_draw_##combine_op((index * 2), none, 0, alpha_op);                \
  current_pixel = double_pixel;                                               \
  tile_8bpp_draw_##combine_op((index * 2) + 1, none, 0, alpha_op);            \

// Draw the next pixels, that come from the same row of the same tile.

#define affine_render_run(combine_op, alpha_op)                               \
  if (affine_render_tile_visible_##combine_op())                              \
  {                                                                           \
    /* A whole tile at its original size */                                   \
    if ((dx == 0x100) && (run == 8))                                          \
    {                                                                         \
      current_pixels = ((u32 *)tile_ptr)[0];                                  \
      tile_8bpp_draw_four_noflip(0, combine_op, alpha_op);                    \
      current_pixels = ((u32 *)tile_ptr)[1];                                  \
      tile_8bpp_draw_four_noflip(4, combine_op, alpha_op);                    \
      source_x += 0x800;                                                      \
      advance_dest_ptr_##combine_op(8);                                       \
    }                                                                         \
    else if ((dx == 0x80) && (run == 16))                                     \
    {                                                                         \
      u32 double_pixel;                                                       \
      affine_render_double_pixel(0, combine_op, alpha_op);                    \
      affine_render_double_pixel(1, combine_op, alpha_op);                    \
      affine_render_double_pixel(2, combine_op, alpha_op);                    \
      affine_render_double_pixel(3, combine_op, alpha_op);                    \
      affine_render_double_pixel(4, combine_op, alpha_op);                    \
      affine_render_double_pixel(5, combine_op, alpha_op);                    \
      affine_render_double_pixel(6, combine_op, alpha_op);                    \
      affine_render_double_pixel(7, combine_op, alpha_op);                    \
      source_x += 0x800;                                                      \
      advance_dest_ptr_##combine_op(16);                                      \
    }                                                                         \
    else do                                                                   \
    {                                                                         \
      current_pixel = tile_ptr[(source_x >> 8) & 0x07];                       \
      tile_8bpp_draw_##combine_op(0, none, 0, alpha_op);                      \
      affine_render_next(combine_op);                                         \
    } while (--run != 0);                                                     \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    source_x += run * dx;                                                     \
    advance_dest_ptr_##combine_op(run);                                       \
  }                                                                           \

#define affine_render_next_tile_run()                                         \
  if (tile_run_min != 0)                                                      \
    tile_run = tile_run_min + (((source_x & 0x7FF) + tile_run_step) < 0x800); \
  else                                                                        \
    tile_run = affine_run(source_x, dx, 0x7FF);                               \

#define affine_render_scale_tile(combine_op, alpha_op)                        \
  tile_ptr = tile_base + (map_base[map_offset] * 64);                         \
  run = tile_run;                                                             \
  if (run > (end - i))                                                        \
    run = end - i;                                                            \
  i += run;                                                                   \
  affine_render_run(combine_op, alpha_op);                                    \
  affine_render_next_tile_run();                                              \

#define affine_render_scale(combine_op, alpha_op)                             \
{                                                                             \
  pixel_y = source_y >> 8;                                                    \
  u32 i = 0;                                                                  \
  affine_render_bg_pixel_##combine_op(alpha_op);                              \
  if ((u32)pixel_y < (u32)width_height)                                       \
  {                                                                           \
    affine_render_scale_offset();                                             \
    for (; i < end; i++)                                                      \
    {                                                                         \
      pixel_x = source_x >> 8;                                                \
                                                                              \
      if ((u32)pixel_x < (u32)width_height)                                   \
        break;                                                                \
                                                                              \
      affine_render_bg_##combine_op(alpha_op);                                \
      affine_render_next(combine_op);                                         \
    }                                                                         \
                                                                              \
    affine_render_scale_tile_setup();                                         \
    while (i < end)                                                           \
    {                                                                         \
      map_offset = (u32)(source_x >> 11);                                     \
                                                                              \
      if (map_offset >= (width_height >> 3))                                  \
        break;                                                                \
                                                                              \
      affine_render_scale_tile(combine_op, alpha_op);                         \
    }                                                                         \
  }                                                                           \
  affine_render_bg_remainder_##combine_op(alpha_op);                          \
}                                                                             \

#define affine_render_scale_wrap(combine_op, alpha_op)                        \
{                                                                             \
  u32 wrap_mask = width_height - 1;                                           \
  pixel_y = (source_y >> 8) & wrap_mask;                                      \
  if ((u32)pixel_y < (u32)width_height)                                       \
  {                                                                           \
    affine_render_scale_offset();                                             \
    i = 0;                                                                    \
    affine_render_scale_tile_setup();                                         \
    while (i < end)                                                           \
    {                                                                         \
      map_offset = (u32)(source_x >> 11) & (wrap_mask >> 3);                  \
      affine_render_scale_tile(combine_op, alpha_op);                         \
    }                                                                         \
  }                                                                           \
}                                                                             \


#define affine_render_rotate_pixel(combine_op, alpha_op)                      \
  map_offset = (pixel_x / 8) + ((pixel_y / 8) << map_pitch);                  \
  if (map_offset != last_map_offset)                                          \
  {                                                                           \
    tile_ptr = tile_base + (map_base[map_offset] * 64);                       \
    last_map_offset = map_offset;                                             \
  }                                                                           \
                                                                              \
  current_pixel = tile_ptr[(pixel_x % 8) + ((pixel_y % 8) * 8)];              \
  tile_8bpp_draw_##combine_op(0, none, 0, alpha_op);                          \
  affine_render_next(combine_op);                                             \

#define affine_render_rotate(combine_op, alpha_op)                            \
{                                                                             \
  affine_render_bg_pixel_##combine_op(alpha_op);                              \
  for (i = 0; i < end; i++)                                                   \
  {                                                                           \
    pixel_x = source_x >> 8;                                                  \
    pixel_y = source_y >> 8;                                                  \
                                                                              \
    if (((u32)pixel_x < (u32)width_height) && ((u32)pixel_y < (u32)width_height)) \
    {                                                                         \
      break;                                                                  \
    }                                                                         \
    affine_render_bg_##combine_op(alpha_op);                                  \
    affine_render_next(combine_op);                                           \
  }                                                                           \
                                                                              \
  for (; i < end; i++)                                                        \
  {                                                                           \
    pixel_x = source_x >> 8;                                                  \
    pixel_y = source_y >> 8;                                                  \
                                                                              \
    if (((u32)pixel_x >= (u32)width_height) || ((u32)pixel_y >= (u32)width_height)) \
    {                                                                         \
      affine_render_bg_remainder_##combine_op(alpha_op);                      \
      break;                                                                  \
    }                                                                         \
                                                                              \
    affine_render_rotate_pixel(combine_op, alpha_op);                         \
  }                                                                           \
}                                                                             \

#define affine_render_rotate_wrap(combine_op, alpha_op)                       \
{                                                                             \
  u32 wrap_mask = width_height - 1;                                           \
  for (i = 0; i < end; i++)                                                   \
  {                                                                           \
    pixel_x = (source_x >> 8) & wrap_mask;                                    \
    pixel_y = (source_y >> 8) & wrap_mask;                                    \
                                                                              \
    affine_render_rotate_pixel(combine_op, alpha_op);                         \
  }                                                                           \
}                                                                             \


// With a slight rotation, several pixels in a row still come from the same row of
// the same tile. Draw them together, as when there is no rotation.

#define affine_render_tilt_run(combine_op, alpha_op)                          \
  map_offset = (pixel_x / 8) + ((pixel_y / 8) << map_pitch);                  \
  tile_ptr = tile_base + (map_base[map_offset] * 64) + ((pixel_y % 8) * 8);   \
  run = (tile_run < row_run) ? tile_run : row_run;                            \
  if (run > (end - i))                                                        \
    run = end - i;                                                            \
  i += run;                                                                   \
  tile_run -= run;                                                            \
  row_run -= run;                                                             \
  next_y = source_y + ((s32)run * dy);                                        \
  affine_render_run(combine_op, alpha_op);                                    \
  source_y = next_y;                                                          \
  if (tile_run == 0)                                                          \
  {                                                                           \
    affine_render_next_tile_run();                                            \
  }                                                                           \
  if (row_run == 0)                                                           \
    row_run = affine_run(source_y, dy, 0xFF);                                 \

#define affine_render_tilt(combine_op, alpha_op)                              \
{                                                                             \
  affine_render_bg_pixel_##combine_op(alpha_op);                              \
  for (i = 0; i < end; i++)                                                   \
  {                                                                           \
    pixel_x = source_x >> 8;                                                  \
    pixel_y = source_y >> 8;                                                  \
                                                                              \
    if (((u32)pixel_x < (u32)width_height) && ((u32)pixel_y < (u32)width_height))\
    {                                                                         \
      break;                                                                  \
    }                                                                         \
    affine_render_bg_##combine_op(alpha_op);                                  \
    affine_render_next(combine_op);                                           \
  }                                                                           \
                                                                              \
  affine_render_scale_tile_setup();                                           \
  row_run = affine_run(source_y, dy, 0xFF);                                   \
  while (i < end)                                                             \
  {                                                                           \
    pixel_x = source_x >> 8;                                                  \
    pixel_y = source_y >> 8;                                                  \
                                                                              \
    if (((u32)pixel_x >= (u32)width_height) || ((u32)pixel_y >= (u32)width_height))\
    {                                                                         \
      affine_render_bg_remainder_##combine_op(alpha_op);                      \
      break;                                                                  \
    }                                                                         \
                                                                              \
    affine_render_tilt_run(combine_op, alpha_op);                             \
  }                                                                           \
}                                                                             \

#define affine_render_tilt_wrap(combine_op, alpha_op)                         \
{                                                                             \
  u32 wrap_mask = width_height - 1;                                           \
  i = 0;                                                                      \
  affine_render_scale_tile_setup();                                           \
  row_run = affine_run(source_y, dy, 0xFF);                                   \
  while (i < end)                                                             \
  {                                                                           \
    pixel_x = (source_x >> 8) & wrap_mask;                                    \
    pixel_y = (source_y >> 8) & wrap_mask;                                    \
                                                                              \
    affine_render_tilt_run(combine_op, alpha_op);                             \
  }                                                                           \
}                                                                             \


// Build affine background renderers.

#define render_scanline_affine_builder(combine_op, alpha_op)                  \
static void render_scanline_affine_##combine_op##_##alpha_op(u32 layer, u32 start, u32 end, void *scanline) \
{                                                                             \
  render_scanline_extra_variables_##combine_op##_##alpha_op(affine);          \
  u16 bg_control = pIO_REG(REG_BG0CNT + layer);                               \
  u32 current_pixel;                                                          \
  s32 source_x, source_y;                                                     \
/* u16 vcount = pIO_REG(REG_VCOUNT); */                                       \
  u32 pixel_x, pixel_y;                                                       \
  u32 layer_offset = (layer == 3) ? 1 : 0;                                    \
  s32 dx, dy;                                                                 \
  u32 map_size = (bg_control >> 14) & 0x03;                                   \
  u32 width_height = 1 << (7 + map_size);                                     \
  u32 map_pitch = map_size + 4;                                               \
  u8 *map_base  = vram + (((bg_control >> 8) & 0x1F) * (1024 *  2));          \
  u8 *tile_base = vram + (((bg_control >> 2) & 0x03) * (1024 * 16));          \
  u8 *tile_ptr = NULL;                                                        \
  u32 map_offset, last_map_offset = (u32)-1;                                  \
  u32 current_pixels;                                                         \
  u32 run, row_run, tile_run, tile_run_min = 0;                               \
  s32 next_y;                                                                 \
  s32 tile_run_step = 0;                                                      \
  u32 i;                                                                      \
  render_scanline_dest_##alpha_op *dest_ptr = ((render_scanline_dest_##alpha_op *)scanline) + start; \
                                                                              \
  dx = *((s16 *)io_registers + (REG_BG2PA + (layer_offset << 3)));            \
  dy = *((s16 *)io_registers + (REG_BG2PC + (layer_offset << 3)));            \
  source_x = affine_reference_x[layer_offset] + (start * dx);                 \
  source_y = affine_reference_y[layer_offset] + (start * dy);                 \
                                                                              \
  end -= start;                                                               \
                                                                              \
  switch (((bg_control >> 12) & 0x02) | (dy != 0))                            \
  {                                                                           \
    case 0x00:                                                                \
      affine_render_scale(combine_op, alpha_op);                              \
      break;                                                                  \
                                                                              \
    case 0x01:                                                                \
      if ((dy >= -0x40) && (dy <= 0x40))                                      \
        affine_render_tilt(combine_op, alpha_op)                              \
      else                                                                    \
        affine_render_rotate(combine_op, alpha_op)                            \
      break;                                                                  \
                                                                              \
    case 0x02:                                                                \
      affine_render_scale_wrap(combine_op, alpha_op);                         \
      break;                                                                  \
                                                                              \
    case 0x03:                                                                \
      if ((dy >= -0x40) && (dy <= 0x40))                                      \
        affine_render_tilt_wrap(combine_op, alpha_op)                         \
      else                                                                    \
        affine_render_rotate_wrap(combine_op, alpha_op)                       \
      break;                                                                  \
  }                                                                           \
}                                                                             \

render_scanline_affine_builder(base, normal);
render_scanline_affine_builder(transparent, normal);
render_scanline_affine_builder(base, color16);
render_scanline_affine_builder(transparent, color16);
render_scanline_affine_builder(base, color32);
render_scanline_affine_builder(transparent, color32);
render_scanline_affine_builder(base, alpha);
render_scanline_affine_builder(transparent, alpha);
render_scanline_affine_builder(transparent, direct);
render_scanline_affine_builder(transparent, direct_add);


#define bitmap_render_pixel_mode3(alpha_op)                                   \
  *dest_ptr = (is_color_table_used != 0) ? color_table[current_pixel & 0x7FFF] : current_pixel \

#define bitmap_render_pixel_mode4(alpha_op)                                   \
  tile_expand_base_##alpha_op##_mode4(0)                                      \

#define bitmap_render_pixel_mode5(alpha_op)                                   \
  bitmap_render_pixel_mode3(alpha_op)                                         \


#define bitmap_render_scale(type, alpha_op, width, height)                    \
  pixel_y = (source_y >> 8);                                                  \
  if ((u32)pixel_y < (u32)height)                                             \
  {                                                                           \
    pixel_x = (source_x >> 8);                                                \
    src_ptr += pixel_y * width;                                               \
    if (dx == 0x100)                                                          \
    {                                                                         \
      if (pixel_x < 0)                                                        \
      {                                                                       \
        end += pixel_x;                                                       \
        dest_ptr -= pixel_x;                                                  \
        pixel_x = 0;                                                          \
      }                                                                       \
      else                                                                    \
      if (pixel_x > 0)                                                        \
      {                                                                       \
        src_ptr += pixel_x;                                                   \
      }                                                                       \
                                                                              \
      if ((pixel_x + end) >= width)                                           \
      {                                                                       \
        end = (width - pixel_x);                                              \
      }                                                                       \
                                                                              \
      for (i = 0; (s32)i < (s32)end; i++)                                     \
      {                                                                       \
        current_pixel = *src_ptr;                                             \
        bitmap_render_pixel_##type(alpha_op);                                 \
        src_ptr++;                                                            \
        dest_ptr++;                                                           \
      }                                                                       \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      if ((u32)(source_y >> 8) < (u32)height)                                 \
      {                                                                       \
        for (i = 0; i < end; i++)                                             \
        {                                                                     \
          pixel_x = (source_x >> 8);                                          \
                                                                              \
          if ((u32)pixel_x < (u32)width)                                      \
            break;                                                            \
                                                                              \
          source_x += dx;                                                     \
          dest_ptr++;                                                         \
        }                                                                     \
                                                                              \
        for (; i < end; i++)                                                  \
        {                                                                     \
          pixel_x = (source_x >> 8);                                          \
                                                                              \
          if ((u32)pixel_x >= (u32)width)                                     \
            break;                                                            \
                                                                              \
          current_pixel = src_ptr[pixel_x];                                   \
          bitmap_render_pixel_##type(alpha_op);                               \
                                                                              \
          source_x += dx;                                                     \
          dest_ptr++;                                                         \
        }                                                                     \
      }                                                                       \
    }                                                                         \
  }                                                                           \

#define bitmap_render_rotate(type, alpha_op, width, height)                   \
  for (i = 0; i < end; i++)                                                   \
  {                                                                           \
    pixel_x = source_x >> 8;                                                  \
    pixel_y = source_y >> 8;                                                  \
                                                                              \
    if (((u32)pixel_x < (u32)width) && ((u32)pixel_y < (u32)height))          \
      break;                                                                  \
                                                                              \
    source_x += dx;                                                           \
    source_y += dy;                                                           \
    dest_ptr++;                                                               \
  }                                                                           \
                                                                              \
  for (; i < end; i++)                                                        \
  {                                                                           \
    pixel_x = (source_x >> 8);                                                \
    pixel_y = (source_y >> 8);                                                \
                                                                              \
    if (((u32)pixel_x >= (u32)width) || ((u32)pixel_y >= (u32)height))        \
      break;                                                                  \
                                                                              \
    current_pixel = src_ptr[pixel_x + (pixel_y * width)];                     \
    bitmap_render_pixel_##type(alpha_op);                                     \
                                                                              \
    source_x += dx;                                                           \
    source_y += dy;                                                           \
    dest_ptr++;                                                               \
  }                                                                           \


#define render_scanline_vram_setup_mode3()                                    \
  u16 *src_ptr = (u16 *)vram                                                  \

#define render_scanline_vram_setup_mode4()                                    \
  u16 *palette = screen_palette;                                              \
  u8 *src_ptr;                                                                \
  if ((pIO_REG(REG_DISPCNT) & 0x10) != 0)                                     \
  {                                                                           \
    src_ptr = vram + 0xA000;                                                  \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    src_ptr = vram;                                                           \
  }                                                                           \

#define render_scanline_vram_setup_mode5()                                    \
  u16 *src_ptr;                                                               \
  if ((pIO_REG(REG_DISPCNT) & 0x10) != 0)                                     \
  {                                                                           \
    src_ptr = (u16 *)(vram + 0xA000);                                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    src_ptr = (u16 *)vram;                                                    \
  }                                                                           \


// Build bitmap scanline rendering functions.

#define render_scanline_bitmap_builder(type, alpha_op, width, height)         \
static void render_scanline_bitmap_##type##_##alpha_op(u32 start, u32 end, void *scanline) \
{                                                                             \
/* u16 bg_control = pIO_REG(REG_BG2CNT); */                                   \
  u32 current_pixel;                                                          \
  s32 source_x, source_y;                                                     \
/* u16 vcount = pIO_REG(REG_VCOUNT); */                                       \
  s32 pixel_x, pixel_y;                                                       \
                                                                              \
  s32 dx = *((s16 *)io_registers + REG_BG2PA);                                \
  s32 dy = *((s16 *)io_registers + REG_BG2PC);                                \
                                                                              \
  u32 i;                                                                      \
                                                                              \
  render_scanline_dest_##alpha_op *dest_ptr = ((render_scanline_dest_##alpha_op *)scanline) + start; \
  render_scanline_vram_setup_##type();                                        \
                                                                              \
  end -= start;                                                               \
                                                                              \
  source_x = affine_reference_x[0] + (start * dx);                            \
  source_y = affine_reference_y[0] + (start * dy);                            \
                                                                              \
  if (dy == 0)                                                                \
  {                                                                           \
    bitmap_render_scale(type, alpha_op, width, height);                       \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    bitmap_render_rotate(type, alpha_op, width, height);                      \
  }                                                                           \
}                                                                             \

render_scanline_bitmap_builder(mode3, normal, 240, 160);
render_scanline_bitmap_builder(mode4, normal, 240, 160);
render_scanline_bitmap_builder(mode5, normal, 160, 128);


// Fill in the renderers for a layer based on the mode type,

#define tile_layer_render_functions(type)                                     \
{                                                                             \
  render_scanline_##type##_base_normal,                                       \
  render_scanline_##type##_transparent_normal,                                \
  render_scanline_##type##_base_alpha,                                        \
  render_scanline_##type##_transparent_alpha,                                 \
  render_scanline_##type##_base_color16,                                      \
  render_scanline_##type##_transparent_color16,                               \
  render_scanline_##type##_base_color32,                                      \
  render_scanline_##type##_transparent_color32,                               \
  render_scanline_##type##_transparent_direct,                                \
  render_scanline_##type##_transparent_direct_add                             \
}                                                                             \


// The mosaic ones are not blended directly.

#define tile_layer_render_functions_mosaic()                                  \
{                                                                             \
  render_scanline_mosaic_base_normal,                                         \
  render_scanline_mosaic_transparent_normal,                                  \
  render_scanline_mosaic_base_alpha,                                          \
  render_scanline_mosaic_transparent_alpha,                                   \
  render_scanline_mosaic_base_color16,                                        \
  render_scanline_mosaic_transparent_color16,                                 \
  render_scanline_mosaic_base_color32,                                        \
  render_scanline_mosaic_transparent_color32,                                 \
  NULL,                                                                       \
  NULL                                                                        \
}                                                                             \


// Use if a layer is unsupported for that mode.

#define tile_layer_render_null()                                              \
{                                                                             \
  NULL, NULL, NULL, NULL                                                      \
}                                                                             \

#define bitmap_layer_render_functions(type)                                   \
{                                                                             \
  render_scanline_bitmap_##type##_normal                                      \
}                                                                             \

// Structs containing functions to render the layers for each mode, for
// each render type.
TileLayerRenderStruct tile_mode_renderers[3][4] =
{
  {
    tile_layer_render_functions(text), tile_layer_render_functions(text),
    tile_layer_render_functions(text), tile_layer_render_functions(text)
  },
  {
    tile_layer_render_functions(text), tile_layer_render_functions(text),
    tile_layer_render_functions(affine), tile_layer_render_functions(text)
  },
  {
    tile_layer_render_functions(text), tile_layer_render_functions(text),
    tile_layer_render_functions(affine), tile_layer_render_functions(affine)
  }
};

BitmapLayerRenderStruct bitmap_mode_renderers[3] =
{
  bitmap_layer_render_functions(mode3),
  bitmap_layer_render_functions(mode4),
  bitmap_layer_render_functions(mode5)
};


// Where the layers are kept, the backdrop has its target bits as any other of them.

#define backdrop_normal   0
#define backdrop_alpha    color_combine_mask(5)
#define backdrop_color16  color_combine_mask(5)
#define backdrop_color32  color_combine_mask(5)

// Mosaic of the BGs. A layer with it is drawn alone, from the line where its block starts,
// and the first pixel of each block is repeated. It needs another pass, but games only use
// it for a moment.

#define mosaic_empty_normal   0x8000
#define mosaic_empty_alpha    0
#define mosaic_empty_color16  0
#define mosaic_empty_color32  0

#define mosaic_draw_normal(pixel)                                             \
  dest_ptr[i] = pixel                                                         \

#define mosaic_draw_color16(pixel)                                            \
  dest_ptr[i] = pixel                                                         \

#define mosaic_draw_color32(pixel)                                            \
  dest_ptr[i] = pixel                                                         \

// The bits of the layer below are at the top
#define mosaic_draw_alpha(pixel)                                              \
  dest_ptr[i] = (dest_ptr[i] << 16) | (pixel & 0xFFFF)                        \

#define mosaic_renderer_builder(type)                                         \
static void render_scanline_mosaic_transparent_##type(u32 layer, u32 start, u32 end, void *scanline) \
{                                                                             \
  render_scanline_dest_##type ALIGN_DATA buffer[240];                         \
  render_scanline_dest_##type *dest_ptr = (render_scanline_dest_##type *)scanline; \
  const u32 dispcnt = pIO_REG(REG_DISPCNT);                                   \
  const u32 size = (pIO_REG(REG_MOSAIC) & 0x0F) + 1;                          \
  u32 pixel = 0;                                                              \
  u32 first = start - (start % size);                                         \
  u32 i;                                                                      \
                                                                              \
  if (start >= end)                                                           \
    return;                                                                   \
                                                                              \
  for (i = first; i < end; i++)                                               \
    buffer[i] = mosaic_empty_##type;                                          \
                                                                              \
  mosaic_move_to_block(layer, 1);                                             \
  tile_mode_renderers[dispcnt & 0x07][layer].type##_render_transparent(layer, first, end, buffer); \
  mosaic_move_to_block(layer, 0);                                             \
                                                                              \
  for (i = first; i < end; i++)                                               \
  {                                                                           \
    if (i == first)                                                           \
    {                                                                         \
      pixel = buffer[i];                                                      \
      first += size;                                                          \
    }                                                                         \
                                                                              \
    if ((i >= start) && (pixel != mosaic_empty_##type))                       \
    {                                                                         \
      mosaic_draw_##type(pixel);                                              \
    }                                                                         \
  }                                                                           \
}                                                                             \
                                                                              \
static void render_scanline_mosaic_base_##type(u32 layer, u32 start, u32 end, void *scanline) \
{                                                                             \
  fill_line_##type(backdrop_##type, (render_scanline_dest_##type *)scanline, start, end); \
  render_scanline_mosaic_transparent_##type(layer, start, end, scanline);     \
}                                                                             \

// Draw a layer as in the first line of the block, or go back to the current one.

static void __attribute__((noinline)) mosaic_move_to_block(u32 layer, u32 is_start)
{
  static u16 vcount;
  static s32 affine_x[2], affine_y[2];
  const u32 i = layer & 1;

  if (is_start != 0)
  {
    const u32 lines = pIO_REG(REG_VCOUNT) % (((pIO_REG(REG_MOSAIC) >> 4) & 0x0F) + 1);

    vcount = pIO_REG(REG_VCOUNT);
    pIO_REG(REG_VCOUNT) = vcount - lines;
    affine_x[i] = affine_reference_x[i];
    affine_y[i] = affine_reference_y[i];
    affine_reference_x[i] -= *((s16 *)io_registers + (REG_BG2PB + (i << 3))) * (s32)lines;
    affine_reference_y[i] -= *((s16 *)io_registers + (REG_BG2PD + (i << 3))) * (s32)lines;
  }
  else
  {
    pIO_REG(REG_VCOUNT) = vcount;
    affine_reference_x[i] = affine_x[i];
    affine_reference_y[i] = affine_y[i];
  }
}

mosaic_renderer_builder(normal);
mosaic_renderer_builder(alpha);
mosaic_renderer_builder(color16);
mosaic_renderer_builder(color32);

static const TileLayerRenderStruct mosaic_renderers = tile_layer_render_functions_mosaic();
static TileLayerRenderStruct mosaic_mode_renderers[4];

static TileLayerRenderStruct * __attribute__((noinline)) get_mosaic_renderers(u32 mode)
{
  u32 is_used = 0;
  u32 i;

  for (i = 0; i < 4; i++)
  {
    if ((pIO_REG(REG_BG0CNT + i) & 0x40) != 0)
    {
      mosaic_mode_renderers[i] = mosaic_renderers;
      is_used = 1;
    }
    else
    {
      mosaic_mode_renderers[i] = tile_mode_renderers[mode][i];
    }
  }

  return (is_used != 0) ? mosaic_mode_renderers : tile_mode_renderers[mode];
}

static void __attribute__((noinline)) render_scanline_mosaic_bitmap(u32 start, u32 end, u16 *scanline, BitmapLayerRenderStruct *layer_renderers)
{
  u16 ALIGN_DATA buffer[240];
  const u32 size = (pIO_REG(REG_MOSAIC) & 0x0F) + 1;
  u32 i;

  memcpy(buffer, scanline, sizeof(buffer));
  mosaic_move_to_block(2, 1);
  layer_renderers->normal_render(start - (start % size), end, buffer);
  mosaic_move_to_block(2, 0);

  for (i = start; i < end; i++)
    scanline[i] = buffer[i - (i % size)];
}


#define render_scanline_layer_functions_tile()                                \
  TileLayerRenderStruct *layer_renderers = ((pIO_REG(REG_MOSAIC) & 0xFF) != 0) ? \
   get_mosaic_renderers(dispcnt & 0x07) : tile_mode_renderers[dispcnt & 0x07] \

#define render_scanline_layer_functions_bitmap()                              \
  BitmapLayerRenderStruct *layer_renderers = bitmap_mode_renderers + ((dispcnt & 0x07) - 3) \


#define obj_tile_number_1D_4bpp                                               \
  ((obj_attribute_2 & 0x3FF) * 32)                                            \

#define obj_tile_number_2D_4bpp                                               \
  obj_tile_number_1D_4bpp                                                     \

#define obj_tile_number_1D_8bpp                                               \
  obj_tile_number_1D_4bpp                                                     \

#define obj_tile_number_2D_8bpp                                               \
  ((obj_attribute_2 & 0x3Fe) * 32)                                            \

// Adjust a flipped obj's starting position

#define obj_tile_offset_noflip(color_depth)                                   \
  0                                                                           \

#define obj_tile_offset_flip(color_depth)                                     \
  (tile_size_##color_depth * ((obj_width - 8) / 8))                           \


// Adjust the obj's starting point if it goes too far off the left edge of
// the screen.

#define obj_tile_right_offset_noflip(color_depth)                             \
  obj_tile_offset += (partial_tile_offset / 8) * tile_size_##color_depth      \

#define obj_tile_right_offset_flip(color_depth)                               \
  obj_tile_offset -= (partial_tile_offset / 8) * tile_size_##color_depth      \

// Get the current row offset into an obj in 1D map space

#define obj_tile_offset_1D(color_depth, flip_op)                              \
  obj_tile_offset = ((obj_tile_number_1D_##color_depth +                      \
                    ((vertical_offset / 8) * (obj_width / 8) * tile_size_##color_depth) + \
                    ((vertical_offset % 8) * tile_width_##color_depth)) & 0x7FFF) + \
                    obj_tile_offset_##flip_op(color_depth)                    \

// Get the current row offset into an obj in 2D map space

#define obj_tile_offset_2D(color_depth, flip_op)                              \
  obj_tile_offset = ((obj_tile_number_2D_##color_depth +                      \
                    ((vertical_offset / 8) * 1024) +                          \
                    ((vertical_offset % 8) * tile_width_##color_depth)) & 0x7FFF) + \
                    obj_tile_offset_##flip_op(color_depth)                    \


// Get the palette for 4bpp obj.

#define obj_get_palette_4bpp()                                                \
  current_palette = (obj_attribute_2 >> 8) & 0xF0                             \

#define obj_get_palette_8bpp()                                                \


// Render the current row of an obj.

#define obj_render(combine_op, color_depth, alpha_op, map_space, flip_op)     \
{                                                                             \
  u32 obj_tile_offset;                                                        \
                                                                              \
  obj_get_palette_##color_depth();                                            \
  obj_tile_offset_##map_space(color_depth, flip_op);                          \
                                                                              \
  if (obj_x < (s32)start)                                                     \
  {                                                                           \
    dest_ptr = scanline + start;                                              \
    pixel_run = obj_width - (start - obj_x);                                  \
    if ((s32)pixel_run > 0)                                                   \
    {                                                                         \
      if ((obj_x + obj_width) >= end)                                         \
      {                                                                       \
        pixel_run = end - start;                                              \
        partial_tile_offset = start - obj_x;                                  \
        obj_tile_right_offset_##flip_op(color_depth);                         \
        partial_tile_offset %= 8;                                             \
                                                                              \
        if (partial_tile_offset != 0)                                         \
        {                                                                     \
          partial_tile_run = 8 - partial_tile_offset;                         \
          if ((s32)pixel_run < (s32)partial_tile_run)                         \
          {                                                                   \
            if ((s32)pixel_run > 0)                                           \
            {                                                                 \
              partial_tile_run = pixel_run;                                   \
              partial_tile_mid_obj(combine_op, color_depth, alpha_op, flip_op); \
            }                                                                 \
            continue;                                                         \
          }                                                                   \
          else                                                                \
          {                                                                   \
            pixel_run -= partial_tile_run;                                    \
            partial_tile_right_obj(combine_op, color_depth, alpha_op, flip_op); \
          }                                                                   \
        }                                                                     \
        tile_run = pixel_run / 8;                                             \
        multiple_tile_obj(combine_op, color_depth, alpha_op, flip_op);        \
        partial_tile_run = pixel_run % 8;                                     \
        if (partial_tile_run != 0)                                            \
        {                                                                     \
          partial_tile_left_obj(combine_op, color_depth, alpha_op, flip_op);  \
        }                                                                     \
      }                                                                       \
      else                                                                    \
      {                                                                       \
        partial_tile_offset = start - obj_x;                                  \
        obj_tile_right_offset_##flip_op(color_depth);                         \
        partial_tile_offset %= 8;                                             \
        if (partial_tile_offset != 0)                                         \
        {                                                                     \
          partial_tile_run = 8 - partial_tile_offset;                         \
          partial_tile_right_obj(combine_op, color_depth, alpha_op, flip_op); \
        }                                                                     \
        tile_run = pixel_run / 8;                                             \
        multiple_tile_obj(combine_op, color_depth, alpha_op, flip_op);        \
      }                                                                       \
    }                                                                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    if ((obj_x + obj_width) >= end)                                           \
    {                                                                         \
      pixel_run = end - obj_x;                                                \
      if ((s32)pixel_run > 0)                                                 \
      {                                                                       \
        dest_ptr = scanline + obj_x;                                          \
        tile_run = pixel_run / 8;                                             \
        multiple_tile_obj(combine_op, color_depth, alpha_op, flip_op);        \
        partial_tile_run = pixel_run % 8;                                     \
        if (partial_tile_run != 0)                                            \
        {                                                                     \
          partial_tile_left_obj(combine_op, color_depth, alpha_op, flip_op);  \
        }                                                                     \
      }                                                                       \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      dest_ptr = scanline + obj_x;                                            \
      tile_run = obj_width / 8;                                               \
      multiple_tile_obj(combine_op, color_depth, alpha_op, flip_op);          \
    }                                                                         \
  }                                                                           \
}                                                                             \

#define obj_scale_offset_1D(color_depth)                                      \
  tile_ptr = obj_tile_base;                                                   \
  obj_row_offset =                                                            \
             ((obj_tile_number_1D_##color_depth +                             \
               ((vertical_offset / 8) * (max_x / 8) * tile_size_##color_depth) + \
               ((vertical_offset % 8) * tile_width_##color_depth)) & 0x7FFF)  \

// Get the current row offset into an obj in 2D map space

#define obj_scale_offset_2D(color_depth)                                      \
  tile_ptr = obj_tile_base;                                                   \
  obj_row_offset =                                                            \
             ((obj_tile_number_2D_##color_depth +                             \
               ((vertical_offset / 8) * 1024) +                               \
               ((vertical_offset % 8) * tile_width_##color_depth)) & 0x7FFF)  \

#define obj_render_scale_pixel_4bpp(combine_op, alpha_op)                     \
  if ((tile_x & 0x01) != 0)                                                   \
  {                                                                           \
    current_pixel = tile_ptr[tile_map_offset + ((tile_x >> 1) & 0x03)] >> 4;  \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    current_pixel = tile_ptr[tile_map_offset + ((tile_x >> 1) & 0x03)] & 0x0F;\
  }                                                                           \
                                                                              \
  tile_4bpp_draw_##combine_op(0, none, 0, alpha_op);                          \


#define obj_render_scale_pixel_8bpp(combine_op, alpha_op)                     \
  current_pixel = tile_ptr[tile_map_offset + (tile_x & 0x07)];                \
  tile_8bpp_draw_##combine_op(0, none, 0, alpha_op);                          \

#define obj_render_scale(combine_op, color_depth, alpha_op, map_space)        \
{                                                                             \
  u32 vertical_offset;                                                        \
  u32 obj_row_offset;                                                         \
  source_y += y_delta * dmy;                                                  \
  vertical_offset = (source_y >> 8);                                          \
  if ((u32)vertical_offset < (u32)max_y)                                      \
  {                                                                           \
    obj_scale_offset_##map_space(color_depth);                                \
    source_x += (y_delta * dmx) - (middle_x * dx);                            \
                                                                              \
    for (i = 0; i < obj_width; i++)                                           \
    {                                                                         \
      tile_x = (source_x >> 8);                                               \
                                                                              \
      if ((u32)tile_x < (u32)max_x)                                           \
        break;                                                                \
                                                                              \
      source_x += dx;                                                         \
      advance_dest_ptr_##combine_op(1);                                       \
    }                                                                         \
                                                                              \
    for (; i < obj_width; i++)                                                \
    {                                                                         \
      tile_x = (source_x >> 8);                                               \
                                                                              \
      if ((u32)tile_x >= (u32)max_x)                                          \
        break;                                                                \
                                                                              \
      /* The tiles after the last one are the first ones */                   \
      tile_map_offset = (obj_row_offset + ((tile_x >> 3) * tile_size_##color_depth)) & 0x7FFF; \
      obj_render_scale_pixel_##color_depth(combine_op, alpha_op);             \
                                                                              \
      source_x += dx;                                                         \
      advance_dest_ptr_##combine_op(1);                                       \
    }                                                                         \
  }                                                                           \
}                                                                             \


#define obj_rotate_offset_1D(color_depth)                                     \
  obj_tile_pitch = (max_x / 8) * tile_size_##color_depth                      \

#define obj_rotate_offset_2D(color_depth)                                     \
  obj_tile_pitch = 1024                                                       \

#define obj_render_rotate_pixel_4bpp(combine_op, alpha_op)                    \
  if ((tile_x & 0x01) != 0)                                                   \
  {                                                                           \
    current_pixel = tile_ptr[tile_map_offset + ((tile_x >> 1) & 0x03) + ((tile_y & 0x07) * obj_pitch)] >> 4; \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    current_pixel = tile_ptr[tile_map_offset + ((tile_x >> 1) & 0x03) + ((tile_y & 0x07) * obj_pitch)] & 0x0F; \
  }                                                                           \
                                                                              \
  tile_4bpp_draw_##combine_op(0, none, 0, alpha_op);                          \

#define obj_render_rotate_pixel_8bpp(combine_op, alpha_op)                    \
  current_pixel = tile_ptr[tile_map_offset + (tile_x & 0x07) + ((tile_y & 0x07) * obj_pitch)]; \
                                                                              \
  tile_8bpp_draw_##combine_op(0, none, 0, alpha_op);                          \

#define obj_render_rotate(combine_op, color_depth, alpha_op, map_space)       \
{                                                                             \
  const u32 obj_row_offset = obj_tile_number_##map_space##_##color_depth;     \
  tile_ptr = obj_tile_base;                                                   \
  obj_rotate_offset_##map_space(color_depth);                                 \
                                                                              \
  source_x += (y_delta * dmx) - (middle_x * dx);                              \
  source_y += (y_delta * dmy) - (middle_x * dy);                              \
                                                                              \
  for (i = 0; i < obj_width; i++)                                             \
  {                                                                           \
    tile_x = (source_x >> 8);                                                 \
    tile_y = (source_y >> 8);                                                 \
                                                                              \
    if (((u32)tile_x < (u32)max_x) && ((u32)tile_y < (u32)max_y))             \
      break;                                                                  \
                                                                              \
    source_x += dx;                                                           \
    source_y += dy;                                                           \
    advance_dest_ptr_##combine_op(1);                                         \
  }                                                                           \
                                                                              \
  for (; i < obj_width; i++)                                                  \
  {                                                                           \
    tile_x = (source_x >> 8);                                                 \
    tile_y = (source_y >> 8);                                                 \
                                                                              \
    if (((u32)tile_x >= (u32)max_x) || ((u32)tile_y >= (u32)max_y))           \
      break;                                                                  \
                                                                              \
    tile_map_offset = (obj_row_offset + ((tile_x >> 3) * tile_size_##color_depth) + ((tile_y >> 3) * obj_tile_pitch)) & 0x7FFF; \
    obj_render_rotate_pixel_##color_depth(combine_op, alpha_op);              \
                                                                              \
    source_x += dx;                                                           \
    source_y += dy;                                                           \
    advance_dest_ptr_##combine_op(1);                                         \
  }                                                                           \
}                                                                             \

// Render the current row of an affine transformed OBJ.

#define obj_render_affine(combine_op, color_depth, alpha_op, map_space)       \
{                                                                             \
  s16 *params = (s16 *)(oam_ram + (((obj_attribute_1 >> 9) & 0x1F) * 16));    \
  s32 dx  = params[3];                                                        \
  s32 dmx = params[7];                                                        \
  s32 dy  = params[11];                                                       \
  s32 dmy = params[15];                                                       \
  s32 source_x, source_y;                                                     \
  s32 tile_x, tile_y;                                                         \
/* u32 tile_offset; */                                                        \
  u32 tile_map_offset;                                                        \
  s32 middle_x;                                                               \
  s32 middle_y;                                                               \
  s32 max_x = obj_width;                                                      \
  s32 max_y = obj_height;                                                     \
  s32 y_delta;                                                                \
  u32 obj_pitch = tile_width_##color_depth;                                   \
  u32 obj_tile_pitch;                                                         \
                                                                              \
  middle_x = (obj_width  >> 1);                                               \
  middle_y = (obj_height >> 1);                                               \
                                                                              \
  source_x = (middle_x << 8);                                                 \
  source_y = (middle_y << 8);                                                 \
                                                                              \
  if ((obj_attribute_0 & 0x200) != 0)                                         \
  {                                                                           \
    obj_width  <<= 1;                                                         \
    obj_height <<= 1;                                                         \
                                                                              \
    middle_x <<= 1;                                                           \
    middle_y <<= 1;                                                           \
  }                                                                           \
                                                                              \
  if ((s32)obj_x < (s32)start)                                                \
  {                                                                           \
    u32 x_delta = start - obj_x;                                              \
    middle_x -= x_delta;                                                      \
    obj_width -= x_delta;                                                     \
    obj_x = start;                                                            \
                                                                              \
    if ((s32)obj_width <= 0)                                                  \
      continue;                                                               \
  }                                                                           \
                                                                              \
  if ((s32)(obj_x + obj_width) >= (s32)end)                                   \
  {                                                                           \
    obj_width = end - obj_x;                                                  \
                                                                              \
    if ((s32)obj_width <= 0)                                                  \
      continue;                                                               \
  }                                                                           \
  dest_ptr = scanline + obj_x;                                                \
                                                                              \
  y_delta = pIO_REG(REG_VCOUNT) - (obj_y + middle_y);                        \
                                                                              \
  obj_get_palette_##color_depth();                                            \
                                                                              \
  if (dy == 0)                                                                \
  {                                                                           \
    obj_render_scale(combine_op, color_depth, alpha_op, map_space);           \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    obj_render_rotate(combine_op, color_depth, alpha_op, map_space);          \
  }                                                                           \
}                                                                             \


// Mosaic of the OBJs. Each one with it is drawn alone, from the line where its block starts,
// and the first pixel of each block is repeated.

static const u8 * __attribute__((noinline)) single_obj_list(u32 obj_num)
{
  static u8 list;

  list = obj_num;
  return &list;
}

// To draw only an OBJ, given by its number instead of a priority
#define SINGLE_OBJ     0x100
#define NO_MOSAIC_OBJ  0x200

#define mosaic_obj_draw_normal()                                              \
  dest_ptr[i] = screen_palette[pixel & 0x1FF]                                 \

#define mosaic_obj_draw_color16()                                             \
  dest_ptr[i] = (pixel & 0x1FF) | combine                                     \

#define mosaic_obj_draw_color32()                                             \
  mosaic_obj_draw_color16()                                                   \

#define mosaic_obj_draw_alpha_obj()                                           \
  mosaic_obj_dest_below();                                                    \
  dest_ptr[i] = dest | (pixel & 0x1FF) | combine                              \

#define mosaic_obj_draw_partial_alpha()                                       \
  mosaic_obj_dest_below();                                                    \
  dest = (dest & 0xF3FFFFFF) | ((dest | (dest >> 1)) & 0x04000000);           \
  if ((pixel & 0x00000800) == 0)                                              \
    dest = (dest & 0xF3FFFFFF) | ((dest & 0x04000000) << 1);                  \
  dest_ptr[i] = dest | (pixel & 0xFFFF)                                       \

#define mosaic_obj_dest_below()                                               \
  u32 dest = dest_ptr[i];                                                     \
  dest = ((dest & 0x00000100) != 0) ? (dest & 0xFFFF0000) : (dest << 16)      \

#define mosaic_obj_builder(type)                                              \
static void __attribute__((noinline)) render_scanline_obj_mosaic_##type(u32 obj_num, u32 start, u32 end, render_scanline_dest_##type *dest_ptr) \
{                                                                             \
  u32 ALIGN_DATA buffer[240];                                                 \
  const u32 combine = color_combine_mask(4) | 0x100;                          \
  const u32 size = ((pIO_REG(REG_MOSAIC) >> 8) & 0x0F) + 1;                   \
  u32 pixel = 0;                                                              \
  u32 next = draw_mosaic_obj(obj_num, start - (start % size), end, buffer);   \
  u32 i;                                                                      \
                                                                              \
  for (i = next; i < end; i++)                                                \
  {                                                                           \
    if (i == next)                                                            \
    {                                                                         \
      pixel = buffer[i];                                                      \
      next += size;                                                           \
    }                                                                         \
                                                                              \
    if ((i >= start) && ((pixel & 0x0100) != 0))                              \
    {                                                                         \
      mosaic_obj_draw_##type();                                               \
    }                                                                         \
  }                                                                           \
  (void)combine;                                                              \
}                                                                             \

static u32 __attribute__((noinline)) draw_mosaic_obj(u32 obj_num, u32 start, u32 end, u32 *buffer)
{
  const u32 vcount = pIO_REG(REG_VCOUNT);
  const u32 obj_y = oam_ram[obj_num * 4] & 0xFF;
  u32 line = vcount - (vcount % (((pIO_REG(REG_MOSAIC) >> 12) & 0x0F) + 1));
  u32 i;

  if ((obj_y < 160) && (line < obj_y))
    line = obj_y;

  for (i = start; i < end; i++)
    buffer[i] = 0;

  pIO_REG(REG_VCOUNT) = line;

  if ((pIO_REG(REG_DISPCNT) & 0x40) != 0)
    render_scanline_obj_partial_alpha_1D(obj_num | SINGLE_OBJ | NO_MOSAIC_OBJ, start, end, buffer);
  else
    render_scanline_obj_partial_alpha_2D(obj_num | SINGLE_OBJ | NO_MOSAIC_OBJ, start, end, buffer);

  pIO_REG(REG_VCOUNT) = vcount;
  return start;
}

mosaic_obj_builder(normal);
mosaic_obj_builder(color16);
mosaic_obj_builder(color32);
mosaic_obj_builder(alpha_obj);
mosaic_obj_builder(partial_alpha);

// The window that some OBJs make has no mosaic
#define render_scanline_obj_mosaic_copy_tile(obj_num, start, end, scanline)
#define render_scanline_obj_mosaic_copy_bitmap(obj_num, start, end, scanline)

// A layer where there are parts of other OBJs that have taken its priority. Each of them
// goes just below the OBJ that raises it, and over the ones that come after that one.

#define raised_obj_builder(type, map_space)                                   \
static void __attribute__((noinline)) render_raised_obj_##type##_##map_space(u32 layer_priority, u32 start, u32 end, render_scanline_dest_##type *scanline) \
{                                                                             \
  const u32 vcount = pIO_REG(REG_VCOUNT);                                     \
  const u32 obj_count = obj_priority_count[vcount][layer_priority];           \
  const u8 *obj_list = obj_priority_list[vcount][layer_priority];             \
  const RaisedObj *raised_end = raised_obj_list[vcount] + raised_obj_count[vcount]; \
  const RaisedObj *raised;                                                    \
  u32 i, priority;                                                            \
                                                                              \
  for (i = 0; i < obj_count; i++)                                             \
  {                                                                           \
    const u32 obj_num = obj_list[i];                                          \
                                                                              \
    /* The ones that had less priority are below the rest */                  \
    for (priority = 3; priority > layer_priority; priority--)                 \
    {                                                                         \
      for (raised = raised_obj_list[vcount]; raised < raised_end; raised++)   \
      {                                                                       \
        const u32 first = (raised->start > start) ? raised->start : start;    \
        const u32 last = (raised->end < end) ? raised->end : end;             \
                                                                              \
        if ((raised->raised_by == obj_num) && (first < last) &&               \
            (((oam_ram[(raised->obj_num * 4) + 2] >> 10) & 0x03) == priority)) \
          render_scanline_obj_##type##_##map_space(raised->obj_num | SINGLE_OBJ, first, last, scanline); \
      }                                                                       \
    }                                                                         \
                                                                              \
    render_scanline_obj_##type##_##map_space(obj_num | SINGLE_OBJ, start, end, scanline); \
  }                                                                           \
}                                                                             \

raised_obj_builder(normal, 1D);
raised_obj_builder(normal, 2D);
raised_obj_builder(color16, 1D);
raised_obj_builder(color16, 2D);
raised_obj_builder(color32, 1D);
raised_obj_builder(color32, 2D);
raised_obj_builder(alpha_obj, 1D);
raised_obj_builder(alpha_obj, 2D);
raised_obj_builder(partial_alpha, 1D);
raised_obj_builder(partial_alpha, 2D);

#define render_raised_obj_copy_tile_1D(priority, start, end, scanline)
#define render_raised_obj_copy_tile_2D(priority, start, end, scanline)
#define render_raised_obj_copy_bitmap_1D(priority, start, end, scanline)
#define render_raised_obj_copy_bitmap_2D(priority, start, end, scanline)

#define mosaic_obj_mask_transparent  0x1000
#define mosaic_obj_mask_copy         0


// Build obj rendering functions

#define render_scanline_obj_extra_variables_normal(bg_type)                   \
  u16 *palette = screen_palette + 256                                         \

#define render_scanline_obj_extra_variables_color()                           \
  u32 dest;                                                                   \
  u32 pixel_combine = color_combine_mask(4) | (1 << 8);                       \

#define render_scanline_obj_extra_variables_color2()                          \
  u32 pixel_combine = color_combine_mask(4) | (1 << 8);                       \

#define render_scanline_obj_extra_variables_alpha_obj(map_space)              \
  render_scanline_obj_extra_variables_color();                                \
  if ((pixel_combine & 0x00000200) == 0)                                      \
  {                                                                           \
    /* The ones with transparency are blended even if the rest are not */     \
    if (obj_alpha_count[pIO_REG(REG_VCOUNT)] != 0)                            \
      render_scanline_obj_partial_alpha_##map_space(priority, start, end, scanline);\
    else                                                                      \
      render_scanline_obj_color32_##map_space(priority, start, end, scanline);\
    return;                                                                   \
  }                                                                           \

#define render_scanline_obj_extra_variables_color16(map_space)                \
  render_scanline_obj_extra_variables_color2()                                \

#define render_scanline_obj_extra_variables_color32(map_space)                \
  render_scanline_obj_extra_variables_color2()                                \

#define render_scanline_obj_extra_variables_partial_alpha(map_space)          \
  render_scanline_obj_extra_variables_color();                                \
  u32 base_pixel_combine = pixel_combine;                                     \
  /* With alpha blending they are target A as the layers that have it */      \
  u32 transparent_combine = ((pIO_REG(REG_BLDCNT) & 0x00C0) == 0x0040) ? 0x00000200 : 0 \

#define render_scanline_obj_extra_variables_copy(type)                        \
  u16 bldcnt  = pIO_REG(REG_BLDCNT);                                          \
  u16 dispcnt = pIO_REG(REG_DISPCNT);                                         \
  u8 obj_enable = pIO_REG(REG_WINOUT) >> 8;                                   \
  render_scanline_layer_functions_##type();                                   \
  u32 copy_start, copy_end;                                                   \
  u16 ALIGN_DATA copy_buffer[240];                                            \
  u16 *copy_ptr;                                                              \

#define render_scanline_obj_extra_variables_copy_tile(map_space)              \
  render_scanline_obj_extra_variables_copy(tile)                              \

#define render_scanline_obj_extra_variables_copy_bitmap(map_space)            \
  render_scanline_obj_extra_variables_copy(bitmap)                            \


#define render_scanline_obj_main(combine_op, alpha_op, map_space)             \
  if ((obj_attribute_0 & 0x100) != 0)                                         \
  {                                                                           \
    if (((obj_attribute_0 >> 13) & 0x01) != 0)                                \
    {                                                                         \
      obj_render_affine(combine_op, 8bpp, alpha_op, map_space);               \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      obj_render_affine(combine_op, 4bpp, alpha_op, map_space);               \
    }                                                                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    vertical_offset = pIO_REG(REG_VCOUNT) - obj_y;                           \
                                                                              \
    if (((obj_attribute_1 >> 13) & 0x01) != 0)                                \
    {                                                                         \
      vertical_offset = obj_height - vertical_offset - 1;                     \
    }                                                                         \
                                                                              \
    switch (((obj_attribute_0 >> 12) & 0x02) | ((obj_attribute_1 >> 12) & 0x01)) \
    {                                                                         \
      case 0x0:                                                               \
        obj_render(combine_op, 4bpp, alpha_op, map_space, noflip);            \
        break;                                                                \
                                                                              \
      case 0x1:                                                               \
        obj_render(combine_op, 4bpp, alpha_op, map_space, flip);              \
        break;                                                                \
                                                                              \
      case 0x2:                                                               \
        obj_render(combine_op, 8bpp, alpha_op, map_space, noflip);            \
        break;                                                                \
                                                                              \
      case 0x3:                                                               \
        obj_render(combine_op, 8bpp, alpha_op, map_space, flip);              \
        break;                                                                \
    }                                                                         \
  }                                                                           \

#define render_scanline_obj_no_partial_alpha(combine_op, alpha_op, map_space) \
  render_scanline_obj_main(combine_op, alpha_op, map_space)                   \

#define render_scanline_obj_partial_alpha(combine_op, alpha_op, map_space)    \
{                                                                             \
  const u32 obj_mode = (obj_attribute_0 >> 10) & 0x03;                        \
  const u32 no_blend = (obj_mode == 0) || (obj_mode == 3);                    \
                                                                              \
  if (no_blend != 0)                                                          \
    pixel_combine = base_pixel_combine;                                       \
  else                                                                        \
    pixel_combine = base_pixel_combine | 0x00000800 | transparent_combine;    \
                                                                              \
  render_scanline_obj_main(combine_op, partial_obj, map_space);               \
}                                                                             \

#define render_scanline_obj_prologue_transparent(alpha_op)                    \

#define render_scanline_obj_prologue_copy_body(type)                          \
  copy_start = obj_x;                                                         \
                                                                              \
  if ((obj_attribute_0 & 0x200) != 0)                                         \
    copy_end = obj_x + (obj_width << 1);                                      \
  else                                                                        \
    copy_end = obj_x + obj_width;                                             \
                                                                              \
  if ((s32)copy_start < (s32)start)                                           \
    copy_start = start;                                                       \
                                                                              \
  if ((s32)copy_end > (s32)end)                                               \
    copy_end = end;                                                           \
                                                                              \
  if (((s32)copy_start < (s32)end) && ((s32)copy_end > (s32)start))           \
  {                                                                           \
    render_scanline_conditional_##type(copy_start, copy_end, copy_buffer, obj_enable, dispcnt, bldcnt, layer_renderers); \
    copy_ptr = copy_buffer + copy_start;                                      \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    continue;                                                                 \
  }                                                                           \

#define render_scanline_obj_prologue_copy_tile()                              \
  render_scanline_obj_prologue_copy_body(tile)                                \

#define render_scanline_obj_prologue_copy_bitmap()                            \
  render_scanline_obj_prologue_copy_body(bitmap)                              \

#define render_scanline_obj_prologue_copy(alpha_op)                           \
  render_scanline_obj_prologue_##alpha_op()                                   \


#define render_scanline_obj_builder(combine_op, alpha_op, map_space, partial_alpha_op) \
static void render_scanline_obj_##alpha_op##_##map_space(u32 priority, u32 start, u32 end, render_scanline_dest_##alpha_op *scanline) \
{                                                                             \
  render_scanline_obj_extra_variables_##alpha_op(map_space);                  \
                                                                              \
  u32 obj_num, i;                                                             \
  u16 obj_size;                                                               \
  s32 obj_x, obj_y;                                                           \
  u32 obj_width, obj_height;                                                  \
  u16 obj_attribute_0, obj_attribute_1, obj_attribute_2;                      \
  u32 tile_run;                                                               \
  u32 current_pixels;                                                         \
  u32 current_pixel;                                                          \
  u32 current_palette;                                                        \
  u32 vertical_offset;                                                        \
  u32 partial_tile_run, partial_tile_offset;                                  \
  u32 pixel_run;                                                              \
  u16 *oam_ptr;                                                               \
  render_scanline_dest_##alpha_op *dest_ptr;                                  \
  u8 *obj_tile_base = vram + 0x10000;                                         \
  u8 *tile_ptr;                                                               \
  u16 _vcount = pIO_REG(REG_VCOUNT);                                      \
  u32 obj_count;                                                              \
  const u8 *obj_list;                                                         \
  u32 mosaic_mask = 0;                                                        \
                                                                              \
  if (priority >= SINGLE_OBJ)                                                 \
  {                                                                           \
    obj_count = 1;                                                            \
    obj_list = single_obj_list(priority & 0x7F);                              \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    obj_count = obj_priority_count[_vcount][priority];                        \
    obj_list = obj_priority_list[_vcount][priority];                          \
                                                                              \
    if ((raised_obj_count[_vcount] != 0) && (mosaic_obj_mask_##combine_op != 0)) \
    {                                                                         \
      render_raised_obj_##alpha_op##_##map_space(priority, start, end, scanline); \
      return;                                                                 \
    }                                                                         \
  }                                                                           \
                                                                              \
  if (((pIO_REG(REG_MOSAIC) & 0xFF00) != 0) && ((priority & NO_MOSAIC_OBJ) == 0)) \
    mosaic_mask = mosaic_obj_mask_##combine_op;                               \
                                                                              \
  for (obj_num = 0; obj_num < obj_count; obj_num++)                           \
  {                                                                           \
    oam_ptr = oam_ram + (obj_list[obj_num] * 4);                              \
    obj_attribute_0 = oam_ptr[0];                                             \
    obj_attribute_1 = oam_ptr[1];                                             \
    obj_attribute_2 = oam_ptr[2];                                             \
                                                                              \
    if ((obj_attribute_0 & mosaic_mask) != 0)                                 \
    {                                                                         \
      render_scanline_obj_mosaic_##alpha_op(obj_list[obj_num], start, end, scanline); \
      continue;                                                               \
    }                                                                         \
                                                                              \
    obj_size = ((obj_attribute_0 >> 12) & 0x0C) | (obj_attribute_1 >> 14);    \
    if ((obj_size & 0x0C) == 0x0C) obj_size = 0x00;                           \
                                                                              \
    obj_x = (s32)(obj_attribute_1 << 23) >> 23;                               \
    obj_width = obj_width_table[obj_size];                                    \
                                                                              \
    /* PSP sprite culling optimization - skip sprites completely off-screen */ \
    i = ((obj_attribute_0 & 0x300) == 0x300) ? (obj_width * 2) : obj_width;   \
    if ((obj_x >= (s32)end) || ((obj_x + (s32)i) <= (s32)start))              \
      continue;                                                               \
                                                                              \
    render_scanline_obj_prologue_##combine_op(alpha_op);                      \
                                                                              \
    obj_y = obj_attribute_0 & 0xFF;                                           \
                                                                              \
    if (obj_y > 160)                                                          \
    {                                                                         \
      obj_y -= 256;                                                           \
    }                                                                         \
    obj_height = obj_height_table[obj_size];                                  \
    render_scanline_obj_##partial_alpha_op(combine_op, alpha_op, map_space);  \
  }                                                                           \
}                                                                             \

render_scanline_obj_builder(transparent, normal, 1D, no_partial_alpha);
render_scanline_obj_builder(transparent, normal, 2D, no_partial_alpha);
render_scanline_obj_builder(transparent, color16, 1D, no_partial_alpha);
render_scanline_obj_builder(transparent, color16, 2D, no_partial_alpha);
render_scanline_obj_builder(transparent, color32, 1D, no_partial_alpha);
render_scanline_obj_builder(transparent, color32, 2D, no_partial_alpha);
render_scanline_obj_builder(transparent, alpha_obj, 1D, no_partial_alpha);
render_scanline_obj_builder(transparent, alpha_obj, 2D, no_partial_alpha);
render_scanline_obj_builder(transparent, partial_alpha, 1D, partial_alpha);
render_scanline_obj_builder(transparent, partial_alpha, 2D, partial_alpha);
render_scanline_obj_builder(copy, copy_tile, 1D, no_partial_alpha);
render_scanline_obj_builder(copy, copy_tile, 2D, no_partial_alpha);
render_scanline_obj_builder(copy, copy_bitmap, 1D, no_partial_alpha);
render_scanline_obj_builder(copy, copy_bitmap, 2D, no_partial_alpha);


// Global to track rendering stats for profiling
static u32 active_sprite_count = 0;
static u32 blend_operations = 0;
static u32 active_layer_count = 0;
static u32 current_video_mode = 0;


u32 get_active_sprite_count(void) {
  return active_sprite_count;
}

u32 get_blend_operations(void) {
  return blend_operations;
}

u32 get_active_layers(void) {
  return active_layer_count;
}

u32 get_video_mode(void) {
  return current_video_mode;
}


typedef struct
{
  s16 x, x_end;
  s16 y, y_end;
  u16 priority;
  u16 obj_num;
  s16 raise_x, raise_x_end;     // what raises other OBJs, that can be less than the box
  s16 raise_y, raise_y_end;
} ObjBox;

// The part of the box of an affine OBJ that is out of its image does not raise others. Only
// done for the ones that are scaled. The ones that are rotated do not raise any.

static void __attribute__((noinline)) limit_affine_box(ObjBox *box, u32 attribute_0, u32 attribute_1, u32 obj_size)
{
  const s16 *params = (s16 *)(oam_ram + (((attribute_1 >> 9) & 0x1F) * 16));
  const s32 is_double = (attribute_0 >> 9) & 1;
  const s32 half_width = obj_width_table[obj_size] >> 1;
  const s32 half_height = obj_height_table[obj_size] >> 1;
  s32 x = (s32)(attribute_1 << 23) >> 23;
  s32 y = attribute_0 & 0xFF;
  s32 scaled;

  if ((params[7] != 0) || (params[11] != 0) || (params[3] == 0) || (params[15] == 0))
  {
    box->raise_x_end = box->raise_x;
    return;
  }

  if (y > 160)
    y -= 256;

  x += half_width << is_double;
  y += half_height << is_double;

  scaled = (half_width << 8) / abs(params[3]);
  if (box->raise_x < (x - scaled)) box->raise_x = x - scaled;
  if (box->raise_x_end > (x + scaled)) box->raise_x_end = x + scaled;

  scaled = (half_height << 8) / abs(params[15]);
  if (box->raise_y < (y - scaled)) box->raise_y = y - scaled;
  if (box->raise_y_end > (y + scaled)) box->raise_y_end = y + scaled;
}

// The boxes are of the OBJs that come after this one.

static void __attribute__((noinline)) add_raised_obj(const ObjBox *obj, const ObjBox *box, const ObjBox *box_end)
{
  s32 row;

  for ( ; box < box_end; box++)
  {
    s32 start, end, y, y_end;

    if (box->priority >= obj->priority)
      continue;

    start = (box->raise_x > obj->x) ? box->raise_x : obj->x;
    end = (box->raise_x_end < obj->x_end) ? box->raise_x_end : obj->x_end;

    if (start >= end)
      continue;

    y = (box->raise_y > obj->y) ? box->raise_y : obj->y;
    y_end = (box->raise_y_end < obj->y_end) ? box->raise_y_end : obj->y_end;

    for (row = y; row < y_end; row++)
    {
      const u32 count = raised_obj_count[row];

      if ((count < MAX_RAISED_OBJ) && (box->obj_num < obj_limit[row]))
      {
        RaisedObj *raised = &raised_obj_list[row][count];

        raised->obj_num = obj->obj_num;
        raised->raised_by = box->obj_num;
        raised->start = start;
        raised->end = end;
        raised_obj_count[row] = count + 1;
      }
    }
  }
}

// Finds the lines with more OBJs than the GBA can draw. It starts with OBJ 0, and looking at
// each one takes 2 cycles. Returns 0 if there is not any.

static u32 __attribute__((noinline)) find_obj_limit(s32 obj_cycles)
{
  s16 cycles_left[160];
  struct { u8 y, y_end; u8 obj_num; s16 cycles; } obj[128];
  const u16 *oam_ptr = oam_ram;
  u32 i, row, obj_num, num_obj = 0;
  u32 limited = 0;
  s32 total = 0;

  for (obj_num = 0; obj_num < 128; obj_num++, oam_ptr += 4)
  {
    const u32 attribute_0 = oam_ptr[0];
    const u32 attribute_1 = oam_ptr[1];
    u32 obj_size;
    s32 x, y, width, height, cycles;

    if ((attribute_0 & 0x0300) == 0x0200)
      continue;

    obj_size = attribute_0 & 0xC000;
    obj_size = (obj_size == 0xC000) ? 0 : ((obj_size >> 12) | (attribute_1 >> 14));

    width = obj_width_table[obj_size];
    height = obj_height_table[obj_size];
    x = (s32)(attribute_1 << 23) >> 23;
    y = attribute_0 & 0xFF;

    if (y > 160)
      y -= 256;

    if ((attribute_0 & 0x0100) != 0)
    {
      width <<= (attribute_0 >> 9) & 1;
      height <<= (attribute_0 >> 9) & 1;
      cycles = 8 + (width * 2) + ((x < 0) ? x : 0);
    }
    else
    {
      cycles = width - 2 + ((x < 0) ? (x >> 1) : 0);
    }

    if (((x + width) <= 0) || (x >= 240) || ((y + height) <= 0) || (y >= 160))
      continue;

    obj[num_obj].y = (y < 0) ? 0 : y;
    obj[num_obj].y_end = ((y + height) > 160) ? 160 : (y + height);
    obj[num_obj].obj_num = obj_num;
    obj[num_obj].cycles = cycles;
    num_obj++;
    total += cycles;
  }

  // Almost always there are not enough OBJs, even if all of them were in the same line
  if ((total + (127 * 2)) < obj_cycles)
    return 0;

  for (row = 0; row < 160; row++)
    cycles_left[row] = obj_cycles;

  memset(obj_limit, 128, sizeof(obj_limit));

  for (i = 0; i < num_obj; i++)
  {
    for (row = obj[i].y; row < obj[i].y_end; row++)
    {
      if (cycles_left[row] > (s32)(obj[i].obj_num * 2))
      {
        cycles_left[row] -= obj[i].cycles;
      }
      else if (obj_limit[row] == 128)
      {
        obj_limit[row] = obj[i].obj_num;
        limited = 1;
      }
    }
  }

  return limited;
}

// obj_cycles is 0 if there is no limit

static void order_obj(u8 video_mode, s32 obj_cycles)
{
  static u32 limited = 1;
  ObjBox box[128];
  ObjBox *box_end = box;
  s32 obj_num;
  s32 obj_x, obj_y, row;
  s32 obj_width, obj_height;
  u16 obj_size;
  u16 obj_priority, obj_mode;
  u16 obj_attribute_0, obj_attribute_1, obj_attribute_2;
  u16 current_count;
  u16 *oam_ptr = oam_ram + 508;

  if ((obj_cycles != 0) && (find_obj_limit(obj_cycles) != 0))
  {
    limited = 1;
  }
  else if (limited != 0)
  {
    limited = 0;
    memset(obj_limit, 128, sizeof(obj_limit));
  }

  // Use simple memset clearing - sprite optimization may affect blending
  memset(obj_priority_count, 0, sizeof(obj_priority_count));
  memset(obj_alpha_count, 0, 160);
  memset(raised_obj_count, 0, sizeof(raised_obj_count));

  for (obj_num = 127; obj_num >= 0; obj_num--, oam_ptr -= 4)
  {
    obj_attribute_0 = oam_ptr[0];
    obj_attribute_1 = oam_ptr[1];
    obj_attribute_2 = oam_ptr[2];

    obj_size = obj_attribute_0 & 0xC000;

    if (obj_size == 0xC000)
    {
      obj_size = 0x0000;
      obj_attribute_1 &= 0x3FFF;
    }

    obj_mode = (obj_attribute_0 >> 10) & 0x03;

    if (obj_mode == 3)
      obj_mode = 0;

    if (((obj_attribute_0 & 0x0300) != 0x0200) &&
        ((video_mode < 3) || ((obj_attribute_2 & 0x3FF) >= 512)))
    {
      obj_y = obj_attribute_0 & 0xFF;
      if (obj_y > 160)
        obj_y -= 256;

      obj_size = (obj_size >> 12) | (obj_attribute_1 >> 14);
      obj_priority = (obj_attribute_2 >> 10) & 0x03;
      obj_height = obj_height_table[obj_size];
      obj_width = (s32)obj_width_table[obj_size];

      if ((obj_attribute_0 & 0x200) != 0)
      {
        obj_height <<= 1;
        obj_width  <<= 1;
      }

      if (((obj_y + obj_height) > 0) && (obj_y < 160))
      {
        obj_x = (s32)(obj_attribute_1 << 23) >> 23;

        if (((obj_x + obj_width) > 0) && (obj_x < 240))
        {
          // active_sprite_count++;  // DISABLED - counter not resetting properly
          if (obj_y < 0)
          {
            obj_height += obj_y;
            obj_y = 0;
          }

          if ((obj_y + obj_height) >= 160)
          {
            obj_height = 160 - obj_y;
          }

          if (obj_mode != 2)
          {
            box_end->x = (obj_x < 0) ? 0 : obj_x;
            box_end->x_end = ((obj_x + obj_width) > 240) ? 240 : (obj_x + obj_width);
            box_end->y = obj_y;
            box_end->y_end = obj_y + obj_height;
            box_end->priority = obj_priority;
            box_end->obj_num = obj_num;

            box_end->raise_x = box_end->x;
            box_end->raise_x_end = box_end->x_end;
            box_end->raise_y = box_end->y;
            box_end->raise_y_end = box_end->y_end;

            if ((obj_attribute_0 & 0x100) != 0)
              limit_affine_box(box_end, obj_attribute_0, obj_attribute_1, obj_size);

            if ((obj_priority != 0) && (box_end > box))
              add_raised_obj(box_end, box, box_end);

            box_end++;
          }

          if (limited != 0)
          {
            if (obj_mode == 2)
              obj_priority = 4;

            for (row = obj_y; row < obj_y + obj_height; row++)
            {
              if (obj_num < obj_limit[row])
              {
                current_count = obj_priority_count[row][obj_priority];
                obj_priority_list[row][obj_priority][current_count] = obj_num;
                obj_priority_count[row][obj_priority] = current_count + 1;

                if (obj_mode == 1)
                  obj_alpha_count[row] = 1;
              }
            }
          }
          else if (obj_mode == 1)
          {
            for (row = obj_y; row < obj_y + obj_height; row++)
            {
              current_count = obj_priority_count[row][obj_priority];
              obj_priority_list[row][obj_priority][current_count] = obj_num;
              obj_priority_count[row][obj_priority] = current_count + 1;
              obj_alpha_count[row] = 1;
            }
          }
          else
          {
            if (obj_mode == 2)
              obj_priority = 4;

            for (row = obj_y; row < obj_y + obj_height; row++)
            {
              current_count = obj_priority_count[row][obj_priority];
              obj_priority_list[row][obj_priority][current_count] = obj_num;
              obj_priority_count[row][obj_priority] = current_count + 1;
            }
          }
        }
      }
    }
  }
}

static void order_layers(u8 layer_flags)
{
  s32 priority, layer_number;
  u16 vcount = pIO_REG(REG_VCOUNT);
  layer_count = 0;

  for (priority = 3; priority >= 0; priority--)
  {
    for (layer_number = 3; layer_number >= 0; layer_number--)
    {
      if (((layer_flags >> layer_number) & 1) && ((pIO_REG(REG_BG0CNT + layer_number) & 0x03) == priority))
      {
        layer_order[layer_count] = layer_number;
        layer_count++;
      }
    }

    if ((obj_priority_count[vcount][priority] > 0) && ((layer_flags & 0x10) != 0))
    {
      layer_order[layer_count] = priority | 0x04;
      layer_count++;
    }
  }
  
  // Update global layer count for profiling
  active_layer_count = layer_count;
}

#define fill_line(_start, _end)                                               \
  u32 i;                                                                      \
  for (i = _start; i < _end; i++)                                             \
  {                                                                           \
    dest_ptr[i] = color;                                                      \
  }                                                                           \


#define fill_line_color_normal()                                              \
  color = screen_palette[color]                                               \

#define fill_line_color_alpha()                                               \

#define fill_line_color_color16()                                             \

#define fill_line_color_color32()                                             \

#define fill_line_builder(type)                                               \
static void __attribute__((noinline)) fill_line_##type(u16 color, render_scanline_dest_##type *dest_ptr, u32 start, u32 end) \
{                                                                             \
  fill_line_color_##type();                                                   \
  fill_line(start, end);                                                      \
}                                                                             \

fill_line_builder(normal);
fill_line_builder(alpha);
fill_line_builder(color16);
fill_line_builder(color32);


// Alpha blend two pixels (pixel_top and pixel_bottom).

#define blend_pixel()                                                         \
  pixel_bottom = screen_palette[(pixel_pair >> 16) & 0x1FF];                  \
  pixel_bottom = (pixel_bottom | (pixel_bottom << 16)) & 0x03E07C1F;          \
  pixel_top = ((pixel_top * blend_a) + (pixel_bottom * blend_b)) >> 4;        \


// Alpha blend two pixels, allowing for saturation (individual channels > 31).
// The operation is optimized towards saturation not occuring.

#define blend_saturate_pixel()                                                \
  pixel_bottom = screen_palette[(pixel_pair >> 16) & 0x1FF];                  \
  pixel_bottom = (pixel_bottom | (pixel_bottom << 16)) & 0x03E07C1F;          \
  pixel_top = ((pixel_top * blend_a) + (pixel_bottom * blend_b)) >> 4;        \
  if ((pixel_top & 0x04008020) != 0)                                          \
  {                                                                           \
    if ((pixel_top & 0x04000000) != 0)                                        \
    {                                                                         \
      pixel_top |= 0x03E00000;                                                \
    }                                                                         \
    if ((pixel_top & 0x00008000) != 0)                                        \
    {                                                                         \
      pixel_top |= 0x00007C00;                                                \
    }                                                                         \
    if ((pixel_top & 0x00000020) != 0)                                        \
    {                                                                         \
      pixel_top |= 0x0000001F;                                                \
    }                                                                         \
  }                                                                           \

#define brighten_pixel()                                                      \
  pixel_top = (upper + (pixel_top * blend)) >> 4                              \

#define darken_pixel()                                                        \
  pixel_top = (pixel_top * blend) >> 4                                        \

#define effect_condition_alpha                                                \
  ((pixel_pair & 0x04000200) == 0x04000200)                                   \

// The OBJs with transparency are always blended, even if nothing else is
#define effect_condition_alpha_obj                                            \
  ((pixel_pair & 0x04000800) == 0x04000800)                                   \

#define effect_condition_fade(pixel_source)                                   \
  ((pixel_source & 0x00000200) != 0)                                          \

#define expand_pixel_no_dest(expand_type, pixel_source)                       \
  pixel_top = (pixel_top | (pixel_top << 16)) & 0x03E07C1F;                   \
  expand_type##_pixel();                                                      \
  pixel_top &= 0x03E07C1F;                                                    \
  pixel_top = (pixel_top >> 16) | pixel_top;                                  \

#define expand_pixel(expand_type, pixel_source)                               \
  pixel_top = screen_palette[pixel_source & 0x1FF];                           \
  expand_pixel_no_dest(expand_type, pixel_source);                            \
  *screen_dest_ptr = pixel_top;                                               \

// Most pixels of a scanline usually have no effect: look for groups of four that
// only need their color.

#define expand_pixels(expand_one)                                             \
  i = 0;                                                                      \
  while (i < end)                                                             \
  {                                                                           \
    u32 group = end - i;                                                      \
    if (group >= 4)                                                           \
    {                                                                         \
      group = 4;                                                              \
      if ((((screen_src_ptr[0] | screen_src_ptr[1] |                             \
          screen_src_ptr[2] | screen_src_ptr[3]) & 0x00000A00) == 0))         \
      {                                                                       \
        screen_dest_ptr[0] = screen_palette[screen_src_ptr[0] & 0x1FF];       \
        screen_dest_ptr[1] = screen_palette[screen_src_ptr[1] & 0x1FF];       \
        screen_dest_ptr[2] = screen_palette[screen_src_ptr[2] & 0x1FF];       \
        screen_dest_ptr[3] = screen_palette[screen_src_ptr[3] & 0x1FF];       \
        screen_src_ptr += 4;                                                  \
        screen_dest_ptr += 4;                                                 \
        i += 4;                                                               \
        continue;                                                             \
      }                                                                       \
    }                                                                         \
    i += group;                                                               \
    do                                                                        \
    {                                                                         \
      expand_one;                                                             \
      screen_src_ptr++;                                                       \
      screen_dest_ptr++;                                                      \
    } while (--group != 0);                                                   \
  }                                                                           \

#define expand_loop_pixel(expand_type, effect_condition, pixel_source)        \
  pixel_source = *screen_src_ptr;                                             \
  if (effect_condition != 0)                                                  \
  {                                                                           \
    expand_pixel(expand_type, pixel_source);                                  \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    *screen_dest_ptr = screen_palette[pixel_source & 0x1FF];                  \
  }                                                                           \

#define expand_loop(expand_type, effect_condition, pixel_source)              \
  screen_src_ptr += start;                                                    \
  screen_dest_ptr += start;                                                   \
                                                                              \
  end -= start;                                                               \
                                                                              \
  expand_pixels(expand_loop_pixel(expand_type, effect_condition, pixel_source)); \


#define expand_loop_partial_alpha_pixel(alpha_expand, expand_type)            \
  pixel_pair = *screen_src_ptr;                                               \
  if (effect_condition_alpha_obj != 0)                                        \
  {                                                                           \
    expand_pixel(alpha_expand, pixel_pair);                                   \
  }                                                                           \
  else if (effect_condition_fade(pixel_pair) != 0)                            \
  {                                                                           \
    expand_pixel(expand_type, pixel_pair);                                    \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    *screen_dest_ptr = screen_palette[pixel_pair & 0x1FF];                    \
  }                                                                           \

#define expand_loop_partial_alpha(alpha_expand, expand_type)                  \
  screen_src_ptr += start;                                                    \
  screen_dest_ptr += start;                                                   \
                                                                              \
  end -= start;                                                               \
                                                                              \
  expand_pixels(expand_loop_partial_alpha_pixel(alpha_expand, expand_type));  \


#define expand_partial_alpha(expand_type)                                     \
  if ((blend_a + blend_b) > 16)                                               \
  {                                                                           \
    expand_loop_partial_alpha(blend_saturate, expand_type);                   \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    expand_loop_partial_alpha(blend, expand_type);                            \
  }                                                                           \



// Blend top two pixels of scanline with each other.

#define expand_normal(screen_ptr, start, end)

static void expand_blend(u32 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end, u16 bldcnt)
{
  u32 pixel_pair;
  u32 pixel_top, pixel_bottom;
  u16 bldalpha = pIO_REG(REG_BLDALPHA);
  s32 blend_a = bldalpha & 0x1F;
  s32 blend_b = (bldalpha >> 8) & 0x1F;
  u32 i;

  blend_a = LIMIT_MAX(blend_a, 16);
  blend_b = LIMIT_MAX(blend_b, 16);

  // The individual colors can saturate over 31, this should be taken
  // care of in an alternate pass as it incurs a huge additional speedhit.
  if ((blend_a + blend_b) > 16)
  {
    expand_loop(blend_saturate, effect_condition_alpha, pixel_pair);
  }
  else
  {
    expand_loop(blend, effect_condition_alpha, pixel_pair);
  }
}

// The same, but only for the OBJs with transparency.

static void __attribute__((noinline)) expand_blend_obj(u32 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end)
{
  u32 pixel_pair;
  u32 pixel_top, pixel_bottom;
  u16 bldalpha = pIO_REG(REG_BLDALPHA);
  s32 blend_a = bldalpha & 0x1F;
  s32 blend_b = (bldalpha >> 8) & 0x1F;
  u32 i;

  blend_a = LIMIT_MAX(blend_a, 16);
  blend_b = LIMIT_MAX(blend_b, 16);
  expand_loop(blend_saturate, effect_condition_alpha_obj, pixel_pair);
}

// Blend scanline with white.

static void expand_darken(u16 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end, u16 bldcnt)
{
  u32 pixel_top;
  s32 blend = 16 - (pIO_REG(REG_BLDY) & 0x1F);
  u32 i;

  blend = LIMIT_MIN(blend, 0);

  expand_loop(darken, effect_condition_fade(pixel_top), pixel_top);
}


// Blend scanline with black.

static void expand_brighten(u16 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end, u16 bldcnt)
{
  u32 pixel_top;
  s32 blend = pIO_REG(REG_BLDY) & 0x1F;
  u32 upper;
  u32 i;

  blend = LIMIT_MAX(blend, 16);

  upper = 0x03E07C1F * blend;
  blend = 16 - blend;

  expand_loop(brighten, effect_condition_fade(pixel_top), pixel_top);
}


// Expand scanline such that if both top and bottom pass it's alpha,
// if only top passes it's as specified, and if neither pass it's normal.

static void expand_darken_partial_alpha(u32 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end, u16 bldcnt)
{
  s32 blend = 16 - (pIO_REG(REG_BLDY) & 0x1F);
  u32 pixel_pair;
  u32 pixel_top, pixel_bottom;
  u16 bldalpha = pIO_REG(REG_BLDALPHA);
  s32 blend_a = bldalpha & 0x1F;
  s32 blend_b = (bldalpha >> 8) & 0x1F;
  u32 i;

  blend   = LIMIT_MIN(blend,    0);
  blend_a = LIMIT_MAX(blend_a, 16);
  blend_b = LIMIT_MAX(blend_b, 16);

  expand_partial_alpha(darken);
}


static void expand_brighten_partial_alpha(u32 *screen_src_ptr, u16 *screen_dest_ptr, u32 start, u32 end, u16 bldcnt)
{
  s32 blend = pIO_REG(REG_BLDY) & 0x1F;
  u32 pixel_pair;
  u32 pixel_top, pixel_bottom;
  u16 bldalpha = pIO_REG(REG_BLDALPHA);
  s32 blend_a = bldalpha & 0x1F;
  s32 blend_b = (bldalpha >> 8) & 0x1F;
  u32 upper;
  u32 i;

  blend = LIMIT_MAX(blend, 16);

  upper = 0x03E07C1F * blend;
  blend = 16 - blend;

  blend_a = LIMIT_MAX(blend_a, 16);
  blend_b = LIMIT_MAX(blend_b, 16);

  expand_partial_alpha(brighten);
}


// Render an OBJ layer from start to end, depending on the type (1D or 2D)
// stored in dispcnt.

#define render_obj_layer(type, dest, _start, _end)                            \
  current_layer &= ~0x04;                                                     \
  if ((dispcnt & 0x40) != 0)                                                  \
  {                                                                           \
    render_scanline_obj_##type##_1D(current_layer, _start, _end, dest);       \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    render_scanline_obj_##type##_2D(current_layer, _start, _end, dest);       \
  }                                                                           \


// Render a target all the way with the background color as taken from the
// palette.

#define fill_line_bg(type, dest, _start, _end)                                \
  fill_line_##type(backdrop_##type, dest, _start, _end)                       \


// Render all layers as they appear in the layer order.

#define render_layers(tile_alpha, obj_alpha, dest)                            \
{                                                                             \
  current_layer = layer_order[0];                                             \
  if ((current_layer & 0x04) != 0)                                            \
  {                                                                           \
    /* If the first one is OBJ render the background then render it. */       \
    fill_line_bg(tile_alpha, dest, 0, 240);                                   \
    render_obj_layer(obj_alpha, dest, 0, 240);                                \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    /* Otherwise render a base layer. */                                      \
    layer_renderers[current_layer].tile_alpha##_render_base(current_layer, 0, 240, dest); \
  }                                                                           \
                                                                              \
  /* Render the rest of the layers. */                                        \
  for (layer_order_pos = 1; layer_order_pos < layer_count; layer_order_pos++) \
  {                                                                           \
    current_layer = layer_order[layer_order_pos];                             \
    if ((current_layer & 0x04) != 0)                                          \
    {                                                                         \
      render_obj_layer(obj_alpha, dest, 0, 240);                              \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      layer_renderers[current_layer].tile_alpha##_render_transparent(current_layer, 0, 240, dest); \
    }                                                                         \
  }                                                                           \
}                                                                             \

// The lowest layer can be target A too, over a black backdrop: it is just darker where
// nothing is drawn over it. As that is only known at the end, its pixels are marked with
// the bit that colors do not use, and darkened when the rest of the layers are drawn.

static void __attribute__((noinline)) mark_lowest_layer(u16 *scanline, u32 start, u32 end)
{
  for ( ; ((start & 1) != 0) && (start < end); start++)
    scanline[start] |= 0x8000;

  for ( ; (start + 1) < end; start += 2)
    *(PixelPair *)(scanline + start) |= 0x80008000;

  if (start < end)
    scanline[start] |= 0x8000;
}

static inline u32 darken_pixels(u32 pixels, u32 marked, u32 blend_a)
{
  // Two pixels at once, with three of their six colors in each multiplication
  u32 dark = (((pixels & 0x03E07C1F) * blend_a) >> 4) & 0x03E07C1F;
  dark |= (((((pixels >> 5) & 0x03E0F81F) * blend_a) >> 4) & 0x03E0F81F) << 5;

  if (marked == 0x80008000)
    return dark;

  marked = (marked - (marked >> 15)) | marked;
  return (dark & marked) | (pixels & ~marked);
}

static void __attribute__((noinline)) darken_lowest_layer(u16 *scanline, u32 start, u32 end, u32 blend_a)
{
  PixelPair *pair, *pair_end;
  u32 pixels, marked;

  if (((start & 1) != 0) && (start < end))
  {
    pixels = scanline[start];
    scanline[start] = darken_pixels(pixels, pixels & 0x8000, blend_a);
    start++;
  }

  if (((end & 1) != 0) && (start < end))
  {
    end--;
    pixels = scanline[end];
    scanline[end] = darken_pixels(pixels, pixels & 0x8000, blend_a);
  }

  pair_end = (PixelPair *)(scanline + end);

  for (pair = (PixelPair *)(scanline + start); pair < pair_end; pair++)
  {
    pixels = *pair;
    marked = pixels & 0x80008000;

    if (marked != 0)
      *pair = darken_pixels(pixels, marked, blend_a);
  }
}

// Alpha blend a scanline without keeping what is below each pixel: draw the final
// colors, and blend the target A over them. This is only right if there is just one
// BG as target A (or another one as the lowest layer), no OBJ involved, and all that is
// below it is target B. Otherwise draw nothing and return 0.

static u32 render_layers_direct_blend(u16 *scanline, u32 start, u32 end, u32 enable_flags, u16 dispcnt, u16 bldcnt, TileLayerRenderStruct *layer_renderers)
{
  s32 blend_pos = -1;
  u32 below_is_b = bldcnt & 0x2000;
  u32 is_empty = 1;
  // The lowest layer only has the backdrop below it. If that is not target B, or adds
  // nothing because it is black, the layer keeps its colors even if it is target A.
  u32 blend_a = pIO_REG(REG_BLDALPHA) & 0x1F;
  u32 is_black = ((screen_palette[0] & 0x7FFF) == 0);
  u32 is_lowest = 1;
  u32 is_dark_possible = 0;
  u32 lowest_is_dark = 0;
  u32 layer_order_pos;
  u8 current_layer;

  if (layer_renderers == mosaic_mode_renderers)
    return 0;

  for (layer_order_pos = 0; layer_order_pos < layer_count; layer_order_pos++)
  {
    current_layer = layer_order[layer_order_pos];
    u32 layer_bit = ((current_layer & 0x04) != 0) ? 0x10 : (1 << current_layer);

    if ((enable_flags & layer_bit) == 0)
      continue;

    if (((bldcnt & layer_bit) != 0) && ((is_lowest == 0) || (layer_bit == 0x10) ||
        ((below_is_b != 0) && ((is_black == 0) || (blend_a < 16)))))
    {
      if ((layer_bit == 0x10) || (below_is_b == 0))
        return 0;

      if (blend_pos >= 0)
      {
        // Two of them, only if the first one is the lowest layer
        if ((lowest_is_dark != 0) || (is_dark_possible == 0))
          return 0;

        update_blend_palette(blend_a, (pIO_REG(REG_BLDALPHA) & 0x1F00) >= 0x1000);

        lowest_is_dark = 1;
      }

      blend_pos = layer_order_pos;
      is_dark_possible = is_lowest & is_black;

      if ((bldcnt & (layer_bit << 8)) == 0)
        below_is_b = 0;
    }
    else if ((bldcnt & (layer_bit << 8)) == 0)
    {
      below_is_b = 0;
    }

    is_lowest = 0;
  }

  for (layer_order_pos = 0; layer_order_pos < layer_count; layer_order_pos++)
  {
    current_layer = layer_order[layer_order_pos];
    u32 is_obj = current_layer & 0x04;

    if ((enable_flags & ((is_obj != 0) ? 0x10 : (1 << current_layer))) == 0)
      continue;

    if ((is_empty != 0) && ((is_obj != 0) || ((s32)layer_order_pos == blend_pos)))
    {
      fill_line_bg(normal, scanline, start, end);
      is_empty = 0;
    }

    if (is_obj != 0)
    {
      render_obj_layer(normal, scanline, start, end);
    }
    else if ((s32)layer_order_pos == blend_pos)
    {
      if ((pIO_REG(REG_BLDALPHA) & 0x1F00) >= 0x1000)
        layer_renderers[current_layer].direct_add_render_transparent(current_layer, start, end, scanline);
      else
        layer_renderers[current_layer].direct_render_transparent(current_layer, start, end, scanline);
    }
    else if (is_empty != 0)
    {
      layer_renderers[current_layer].normal_render_base(current_layer, start, end, scanline);
      is_empty = 0;

      if (lowest_is_dark != 0)
        mark_lowest_layer(scanline, start, end);
    }
    else
    {
      layer_renderers[current_layer].normal_render_transparent(current_layer, start, end, scanline);
    }
  }

  if (is_empty != 0)
  {
    fill_line_bg(normal, scanline, start, end);
  }

  if (lowest_is_dark != 0)
    darken_lowest_layer(scanline, start, end, blend_a);

  return 1;
}

#define render_condition_alpha                                                \
  (((pIO_REG(REG_BLDALPHA) & 0x1F1F) != 0x001F) &&                            \
   ((bldcnt & 0x003F) != 0) &&                                                 \
   ((bldcnt & 0x3F00) != 0))                                                   \

#define render_condition_fade                                                 \
  (((pIO_REG(REG_BLDY) & 0x1F) != 0) && ((bldcnt & 0x3F) != 0))              \

#define render_layers_color_effect(renderer, layer_condition, alpha_condition, fade_condition, _start, _end) \
{                                                                             \
  if (layer_condition != 0)                                                   \
  {                                                                           \
    if (obj_alpha_count[pIO_REG(REG_VCOUNT)] != 0)                            \
    {                                                                         \
      /* Render based on special effects mode. */                             \
      u32 ALIGN_DATA screen_buffer[240];                                      \
      switch ((bldcnt >> 6) & 0x03)                                           \
      {                                                                       \
        /* Alpha blend */                                                     \
        case 0x01:                                                            \
        {                                                                     \
          if (alpha_condition != 0)                                           \
          {                                                                   \
            renderer(alpha, alpha_obj, screen_buffer);                        \
            expand_blend(screen_buffer, scanline, _start, _end, bldcnt);      \
            return;                                                           \
          }                                                                   \
          break;                                                              \
        }                                                                     \
                                                                              \
        /* Fade to white */                                                   \
        case 0x02:                                                            \
        {                                                                     \
          if (fade_condition != 0)                                            \
          {                                                                   \
            renderer(color32, partial_alpha, screen_buffer);                  \
            expand_brighten_partial_alpha(screen_buffer, scanline, _start, _end, bldcnt); \
            return;                                                           \
          }                                                                   \
          break;                                                              \
        }                                                                     \
                                                                              \
        /* Fade to black */                                                   \
        case 0x03:                                                            \
        {                                                                     \
          if (fade_condition != 0)                                            \
          {                                                                   \
            renderer(color32, partial_alpha, screen_buffer);                  \
            expand_darken_partial_alpha(screen_buffer, scanline, _start, _end, bldcnt); \
            return;                                                           \
          }                                                                   \
          break;                                                              \
        }                                                                     \
      }                                                                       \
                                                                              \
      renderer(color32, partial_alpha, screen_buffer);                        \
      expand_blend_obj(screen_buffer, scanline, _start, _end);                \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      /* Render based on special effects mode. */                             \
      switch ((bldcnt >> 6) & 0x03)                                           \
      {                                                                       \
        /* Alpha blend */                                                     \
        case 0x01:                                                            \
        {                                                                     \
          if (alpha_condition != 0)                                           \
          {                                                                   \
            if (render_layers_direct_blend(scanline, _start, _end, enable_flags, dispcnt, bldcnt, layer_renderers) != 0) \
              return;                                                         \
            u32 ALIGN_DATA screen_buffer[240];                                \
            renderer(alpha, alpha_obj, screen_buffer);                        \
            expand_blend(screen_buffer, scanline, _start, _end, bldcnt);      \
            return;                                                           \
          }                                                                   \
          break;                                                              \
        }                                                                     \
                                                                              \
        /* Fade to white */                                                   \
        case 0x02:                                                            \
        {                                                                     \
          if (fade_condition != 0)                                            \
          {                                                                   \
            renderer(color16, color16, scanline);                             \
            expand_brighten(scanline, scanline, _start, _end, bldcnt);        \
            return;                                                           \
          }                                                                   \
          break;                                                              \
        }                                                                     \
                                                                              \
        /* Fade to black */                                                   \
        case 0x03:                                                            \
        {                                                                     \
          if (fade_condition != 0)                                            \
          {                                                                   \
            renderer(color16, color16, scanline);                             \
            expand_darken(scanline, scanline, _start, _end, bldcnt);          \
            return;                                                           \
          }                                                                   \
          break;                                                              \
        }                                                                     \
      }                                                                       \
                                                                              \
      renderer(normal, normal, scanline);                                     \
      expand_normal(scanline, _start, _end);                                  \
    }                                                                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    u32 pixel_top = screen_palette[0];                                        \
                                                                              \
    switch (((enable_flags & 0x20) != 0) ? ((bldcnt >> 6) & 0x03) : 0)        \
    {                                                                         \
      /* Fade to white */                                                     \
      case 0x02:                                                              \
      {                                                                       \
        if ((bldcnt & 0x0020) != 0)                                           \
        {                                                                     \
          s32 blend = pIO_REG(REG_BLDY) & 0x1F;                               \
          u32 upper;                                                          \
                                                                              \
          blend = LIMIT_MAX(blend, 16);                                       \
          upper = 0x03E07C1F * blend;                                         \
          blend = 16 - blend;                                                 \
                                                                              \
          expand_pixel_no_dest(brighten, pixel_top);                          \
        }                                                                     \
        break;                                                                \
      }                                                                       \
                                                                              \
      /* Fade to black */                                                     \
      case 0x03:                                                              \
      {                                                                       \
        if ((bldcnt & 0x0020) != 0)                                           \
        {                                                                     \
          s32 blend = 16 - (pIO_REG(REG_BLDY) & 0x1F);                        \
                                                                              \
          blend = LIMIT_MIN(blend, 0);                                        \
          expand_pixel_no_dest(darken, pixel_top);                            \
        }                                                                     \
        break;                                                                \
      }                                                                       \
    }                                                                         \
    fill_line_color16(pixel_top, scanline, _start, _end);                     \
  }                                                                           \
}                                                                             \


// Renders an entire scanline from 0 to 240, based on current color mode.

static void render_scanline_tile(u16 *scanline, u16 dispcnt)
{
  u8 current_layer;
  u32 layer_order_pos;
  u16 bldcnt = pIO_REG(REG_BLDCNT);
  const u8 enable_flags = 0x3F;
  render_scanline_layer_functions_tile();

  // Disabled layer caching for now - was causing glitches
  // Just use normal rendering path
  render_layers_color_effect(render_layers, layer_count, render_condition_alpha, render_condition_fade, 0, 240);
}


static void render_scanline_bitmap(u16 *scanline, u16 dispcnt)
{
  render_scanline_layer_functions_bitmap();

  // Without windows every layer and the color effects are enabled.
  render_scanline_conditional_bitmap(0, 240, scanline, 0x3F, dispcnt, pIO_REG(REG_BLDCNT), layer_renderers);
}

// Render layers from start to end based on if they're allowed in the
// enable flags.

#define render_layers_conditional(tile_alpha, obj_alpha, dest)                \
{                                                                             \
  __label__ skip;                                                             \
  current_layer = layer_order[layer_order_pos];                               \
  /* If OBJ aren't enabled skip to the first non-OBJ layer */                 \
  if ((enable_flags & 0x10) == 0)                                             \
  {                                                                           \
    while (((current_layer & 0x04) != 0) || (((1 << current_layer) & enable_flags) == 0)) \
    {                                                                         \
      layer_order_pos++;                                                      \
      current_layer = layer_order[layer_order_pos];                           \
                                                                              \
      /* Oops, ran out of layers, render the background. */                   \
      if (layer_order_pos == layer_count)                                     \
      {                                                                       \
        fill_line_bg(tile_alpha, dest, start, end);                           \
        goto skip;                                                            \
      }                                                                       \
    }                                                                         \
                                                                              \
    /* Render the first valid layer */                                        \
    layer_renderers[current_layer].tile_alpha##_render_base(current_layer, start, end, dest); \
                                                                              \
    layer_order_pos++;                                                        \
                                                                              \
    /* Render the rest of the layers if active, skipping OBJ ones. */         \
    for (; layer_order_pos < layer_count; layer_order_pos++)                  \
    {                                                                         \
      current_layer = layer_order[layer_order_pos];                           \
      if (((current_layer & 0x04) == 0) && ((1 << current_layer) & enable_flags)) \
      {                                                                       \
        layer_renderers[current_layer].tile_alpha##_render_transparent(current_layer, start, end, dest); \
      }                                                                       \
    }                                                                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    /* Find the first active layer, skip all of the inactive ones */          \
    while (!((current_layer & 0x04) || ((1 << current_layer) & enable_flags)))\
    {                                                                         \
      layer_order_pos++;                                                      \
      current_layer = layer_order[layer_order_pos];                           \
                                                                              \
      /* Oops, ran out of layers, render the background. */                   \
      if (layer_order_pos == layer_count)                                     \
      {                                                                       \
        fill_line_bg(tile_alpha, dest, start, end);                           \
        goto skip;                                                            \
      }                                                                       \
    }                                                                         \
                                                                              \
    if ((current_layer & 0x04) != 0)                                          \
    {                                                                         \
      /* If the first one is OBJ render the background then render it. */     \
      fill_line_bg(tile_alpha, dest, start, end);                             \
      render_obj_layer(obj_alpha, dest, start, end);                          \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      /* Otherwise render a base layer. */                                    \
      layer_renderers[current_layer].tile_alpha##_render_base(current_layer, start, end, dest); \
    }                                                                         \
                                                                              \
    layer_order_pos++;                                                        \
                                                                              \
    /* Render the rest of the layers. */                                      \
    for (; layer_order_pos < layer_count; layer_order_pos++)                  \
    {                                                                         \
      current_layer = layer_order[layer_order_pos];                           \
      if ((current_layer & 0x04) != 0)                                        \
      {                                                                       \
        render_obj_layer(obj_alpha, dest, start, end);                        \
      }                                                                       \
      else                                                                    \
      {                                                                       \
        if ((enable_flags & (1 << current_layer)) != 0)                       \
        {                                                                     \
          layer_renderers[current_layer].tile_alpha##_render_transparent(current_layer, start, end, dest); \
        }                                                                     \
      }                                                                       \
    }                                                                         \
  }                                                                           \
                                                                              \
  skip:;                                                                      \
}                                                                             \


// Render all of the BG and OBJ in a tiled scanline from start to end ONLY if
// enable_flag allows that layer/OBJ. Also conditionally render color effects.

static void render_scanline_conditional_tile(u32 start, u32 end, u16 *scanline, u8 enable_flags, u16 dispcnt, u16 bldcnt, TileLayerRenderStruct *layer_renderers)
{
  u8 current_layer;
  u32 layer_order_pos = 0;

  render_layers_color_effect(render_layers_conditional, (layer_count && (enable_flags & 0x1F)), ((enable_flags & 0x20) && render_condition_alpha), ((enable_flags & 0x20) && render_condition_fade), start, end);
}


// Fade a segment of a bitmap scanline, which already holds final colors.

static void fade_scanline_bitmap(u16 *scanline, u32 start, u32 end, u16 bldcnt)
{
  s32 blend = pIO_REG(REG_BLDY) & 0x1F;
  u32 upper = 0;
  u32 pixel_top;
  u32 i;

  blend = LIMIT_MAX(blend, 16);

  if ((bldcnt & 0x0040) == 0)
    upper = 0x03E07C1F * blend;

  blend = 16 - blend;

  for (i = start; i < end; i++)
  {
    pixel_top = scanline[i];
    expand_pixel_no_dest(brighten, pixel_top);
    scanline[i] = pixel_top;
  }
}

// Render the BG and OBJ in a bitmap scanline from start to end ONLY if
// enable_flag allows that layer/OBJ. Also render the fade effects.
//
// The bitmap renderers write final colors, so there is no record of which layer
// a pixel came from. The fade is applied once, right after drawing the topmost
// layer it targets: layers above it stay untouched, layers below it are faded too.
// The lines with alpha blending are drawn in another way.

static inline u32 blend_colors(u32 top, u32 bottom, u32 blend_a, u32 blend_b)
{
  u32 color;

  top = (top | (top << 16)) & 0x03E07C1F;
  bottom = (bottom | (bottom << 16)) & 0x03E07C1F;
  color = ((top * blend_a) + (bottom * blend_b)) >> 4;

  if ((color & 0x04008020) != 0)
  {
    if ((color & 0x04000000) != 0) color |= 0x03E00000;
    if ((color & 0x00008000) != 0) color |= 0x00007C00;
    if ((color & 0x00000020) != 0) color |= 0x0000001F;
  }

  color &= 0x03E07C1F;
  return (color | (color >> 16)) & 0x7FFF;
}

// Alpha blending in the bitmap modes, where there is only one BG. The OBJs are drawn apart,
// with their target bits, and then put over what is already in the scanline.

#define BITMAP_BACKDROP 0x8000

static void __attribute__((noinline)) blend_scanline_bitmap(u32 start, u32 end, u16 *scanline, u32 enable_flags, u16 dispcnt, u16 bldcnt, BitmapLayerRenderStruct *layer_renderers)
{
  u32 ALIGN_DATA obj_buffer[240];
  const u32 effect = ((enable_flags & 0x20) != 0) ? ((bldcnt >> 6) & 0x03) : 0;
  const u32 backdrop = screen_palette[0] & 0x7FFF;
  // The 8bpp mode leaves the backdrop where the color is 0. The other ones have no such color
  const u32 backdrop_mark = ((dispcnt & 0x07) == 4) ? BITMAP_BACKDROP : 0;
  const u32 is_bg_b = bldcnt & 0x0400;
  const u32 is_backdrop_b = bldcnt & 0x2000;
  u32 blend_a = pIO_REG(REG_BLDALPHA) & 0x1F;
  u32 blend_b = (pIO_REG(REG_BLDALPHA) >> 8) & 0x1F;
  u32 blend = pIO_REG(REG_BLDY) & 0x1F;
  u32 fade_color = (effect == 2) ? 0x7FFF : 0;
  u32 layer_order_pos = 0;
  u32 is_bg_drawn = 0;
  u32 color = backdrop;
  u32 i;
  u8 current_layer;

  blend_a = LIMIT_MAX(blend_a, 16);
  blend_b = LIMIT_MAX(blend_b, 16);
  blend = LIMIT_MAX(blend, 16);

  if ((effect >= 2) && ((bldcnt & 0x0020) != 0))
    color = blend_colors(color, fade_color, 16 - blend, blend);

  for (i = start; i < end; i++)
    scanline[i] = color | backdrop_mark;

  while (layer_order_pos < layer_count)
  {
    if ((layer_order[layer_order_pos] & 0x04) == 0)
    {
      layer_order_pos++;

      if ((enable_flags & 0x04) == 0)
        continue;

      if (((pIO_REG(REG_BG2CNT) & 0x40) != 0) && ((pIO_REG(REG_MOSAIC) & 0xFF) != 0))
        render_scanline_mosaic_bitmap(start, end, scanline, layer_renderers);
      else
        layer_renderers->normal_render(start, end, scanline);

      is_bg_drawn = 1;

      if (((bldcnt & 0x04) != 0) && ((effect >= 2) || ((effect == 1) && (is_backdrop_b != 0))))
      {
        for (i = start; i < end; i++)
        {
          if ((scanline[i] & backdrop_mark) != 0)
            continue;

          if (effect == 1)
            scanline[i] = blend_colors(scanline[i], backdrop, blend_a, blend_b);
          else
            scanline[i] = blend_colors(scanline[i], fade_color, 16 - blend, blend);
        }
      }

      continue;
    }

    // All the OBJs up to the BG. The bit of the target B is set, to know after it which of
    // them have transparency.
    for (i = start; i < end; i++)
      obj_buffer[i] = 0x00000400;

    for ( ; (layer_order_pos < layer_count) && ((layer_order[layer_order_pos] & 0x04) != 0); layer_order_pos++)
    {
      current_layer = layer_order[layer_order_pos];

      if ((enable_flags & 0x10) != 0)
      {
        render_obj_layer(partial_alpha, obj_buffer, start, end);
      }
    }

    for (i = start; i < end; i++)
    {
      const u32 pixel = obj_buffer[i];
      const u32 below = scanline[i];
      u32 is_b;

      if ((pixel & 0x0100) == 0)
        continue;

      color = screen_palette[pixel & 0x1FF];
      is_b = ((is_bg_drawn == 0) || ((below & backdrop_mark) != 0)) ? is_backdrop_b : is_bg_b;

      if ((is_b != 0) && (((pixel & 0x04000000) != 0) || ((effect == 1) && ((pixel & 0x0200) != 0))))
        color = blend_colors(color, below, blend_a, blend_b);
      else if ((effect >= 2) && ((pixel & 0x0200) != 0))
        color = blend_colors(color, fade_color, 16 - blend, blend);

      scanline[i] = color;
    }
  }

  if (backdrop_mark != 0)
  {
    for (i = start; i < end; i++)
      scanline[i] &= 0x7FFF;
  }
}

static void render_scanline_conditional_bitmap(u32 start, u32 end, u16 *scanline, u8 enable_flags, u16 dispcnt, u16 bldcnt, BitmapLayerRenderStruct *layer_renderers)
{
  u8 current_layer;
  u32 layer_order_pos;
  s32 fade_pos = -1;
  u32 fade = ((enable_flags & 0x20) != 0) && ((bldcnt & 0x0080) != 0) && render_condition_fade;

  // It is also the only one that can fade the BG without its backdrop
  if ((((enable_flags & 0x10) != 0) && (obj_alpha_count[pIO_REG(REG_VCOUNT)] != 0)) ||
      ((fade != 0) && ((bldcnt & 0x0024) == 0x0004)) ||
      (((enable_flags & 0x20) != 0) && ((bldcnt & 0x00C0) == 0x0040) && render_condition_alpha))
  {
    blend_scanline_bitmap(start, end, scanline, enable_flags, dispcnt, bldcnt, layer_renderers);
    return;
  }

  if (fade != 0)
  {
    if (((bldcnt & 0x04) != 0) && ((enable_flags & 0x04) != 0))
    {
      for (layer_order_pos = 0; layer_order_pos < layer_count; layer_order_pos++)
      {
        u32 layer_bit = ((layer_order[layer_order_pos] & 0x04) != 0) ? 0x10 : 0x04;

        if ((bldcnt & enable_flags & layer_bit) != 0)
          fade_pos = layer_order_pos;
      }
    }
    else
    {
      // Only the backdrop can be faded without affecting the BG
      fade = bldcnt & 0x20;
    }
  }

  fill_line_bg(normal, scanline, start, end);

  if ((fade != 0) && (fade_pos < 0))
    fade_scanline_bitmap(scanline, start, end, bldcnt);

  for (layer_order_pos = 0; layer_order_pos < layer_count; layer_order_pos++)
  {
    current_layer = layer_order[layer_order_pos];
    if ((current_layer & 0x04) != 0)
    {
      if ((enable_flags & 0x10) != 0)
      {
        render_obj_layer(normal, scanline, start, end);
      }
    }
    else
    {
      if ((enable_flags & 0x04) != 0)
      {
        if (((pIO_REG(REG_BG2CNT) & 0x40) != 0) && ((pIO_REG(REG_MOSAIC) & 0xFF) != 0))
          render_scanline_mosaic_bitmap(start, end, scanline, layer_renderers);
        else
          layer_renderers->normal_render(start, end, scanline);
      }
    }

    if ((fade != 0) && (fade_pos == (s32)layer_order_pos))
      fade_scanline_bitmap(scanline, start, end, bldcnt);
  }
}


#define limit_window_horizontal_dimensions(window_number)                     \
  window_##window_number##_x1 = LIMIT_MAX(window_##window_number##_x1, 240);  \
  window_##window_number##_x2 = LIMIT_MAX(window_##window_number##_x2, 240);  \

#define window_x_coords(window_number)                                        \
  window_##window_number##_x1 = pIO_REG(REG_WIN##window_number##H) >> 8;      \
  window_##window_number##_x2 = pIO_REG(REG_WIN##window_number##H) & 0xFF;    \
  window_##window_number##_enable = (winin >> (window_number << 3)) & 0x3F;   \

#define window_x_coords_garbage(window_number)                                \
  window_##window_number##_x1 = 240;                                          \
  window_##window_number##_x2 = 240;                                          \

#define window_coords(window_number)                                          \
  u8 window_##window_number##_x1, window_##window_number##_x2;                \
  u8 window_##window_number##_y1, window_##window_number##_y2;                \
  u8 window_##window_number##_enable = 0;                                     \
  window_##window_number##_y1 = pIO_REG(REG_WIN##window_number##V) >> 8;      \
  window_##window_number##_y2 = pIO_REG(REG_WIN##window_number##V) & 0xFF;    \
                                                                              \
  if (window_##window_number##_y1 > window_##window_number##_y2)              \
  {                                                                           \
    if ((((pIO_REG(REG_VCOUNT) < window_##window_number##_y2) || (pIO_REG(REG_VCOUNT) >= window_##window_number##_y1)) || (window_##window_number##_y2 > 227)) && \
        (window_##window_number##_y1 <= 227))                                 \
    {                                                                         \
      window_x_coords(window_number);                                         \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      window_x_coords_garbage(window_number);                                 \
    }                                                                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    if ((((pIO_REG(REG_VCOUNT) >= window_##window_number##_y1) && (pIO_REG(REG_VCOUNT) < window_##window_number##_y2)) || (window_##window_number##_y2 > 227)) && \
        (window_##window_number##_y1 <= 227))                                 \
    {                                                                         \
      window_x_coords(window_number);                                         \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      window_x_coords_garbage(window_number);                                 \
    }                                                                         \
  }                                                                           \

#define render_window_segment(type, start, end, window_type, _bldcnt)         \
  if (start != end)                                                           \
  {                                                                           \
    render_scanline_conditional_##type(start, end, scanline, window_##window_type##_enable, dispcnt, _bldcnt, layer_renderers); \
  }                                                                           \

#define render_window_segment_unequal(type, start, end, window_type, _bldcnt) \
  render_scanline_conditional_##type(start, end, scanline, window_##window_type##_enable, dispcnt, _bldcnt, layer_renderers) \

#define render_window_segment_clip(type, clip_start, clip_end, start, end, window_type, _bldcnt) \
{                                                                             \
  if (start != end)                                                           \
  {                                                                           \
    if (start < clip_start)                                                   \
    {                                                                         \
      if (end > clip_start)                                                   \
      {                                                                       \
        if (end > clip_end)                                                   \
        {                                                                     \
          render_window_segment_unequal(type, clip_start, clip_end, window_type, _bldcnt); \
        }                                                                     \
        else                                                                  \
        {                                                                     \
          render_window_segment_unequal(type, clip_start, end, window_type, _bldcnt); \
        }                                                                     \
      }                                                                       \
    }                                                                         \
    else                                                                      \
                                                                              \
    if (end > clip_end)                                                       \
    {                                                                         \
      if (start < clip_end)                                                   \
      {                                                                       \
        render_window_segment_unequal(type, start, clip_end, window_type, _bldcnt); \
      }                                                                       \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      render_window_segment_unequal(type, start, end, window_type, _bldcnt);  \
    }                                                                         \
  }                                                                           \
}                                                                             \

#define render_window_clip_1(type, start, end)                                \
  if (window_1_x1 < 240)                                                      \
  {                                                                           \
    if (window_1_x1 > window_1_x2)                                            \
    {                                                                         \
      render_window_segment_clip(type, start, end, 0, window_1_x2, 1, bldcnt); \
      render_window_segment_clip(type, start, end, window_1_x2, window_1_x1, out, bldcnt); \
      render_window_segment_clip(type, start, end, window_1_x1, 240, 1, bldcnt); \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      window_1_x2 = LIMIT_MAX(window_1_x2, 240);                              \
      render_window_segment_clip(type, start, end, 0, window_1_x1, out, bldcnt); \
      render_window_segment_clip(type, start, end, window_1_x1, window_1_x2, 1, bldcnt); \
      render_window_segment_clip(type, start, end, window_1_x2, 240, out, bldcnt); \
    }                                                                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    render_window_segment(type, start, end, out, bldcnt);                     \
  }                                                                           \

#define render_window_clip_obj(type, start, end);                             \
  render_window_segment(type, start, end, out, bldcnt);                       \
  if ((dispcnt & 0x40) != 0)                                                  \
  {                                                                           \
    render_scanline_obj_copy_##type##_1D(4, start, end, scanline);            \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    render_scanline_obj_copy_##type##_2D(4, start, end, scanline);            \
  }                                                                           \


#define render_window_segment_clip_obj(type, clip_start, clip_end, start, end)\
{                                                                             \
  if (start != end)                                                           \
  {                                                                           \
    if (start < clip_start)                                                   \
    {                                                                         \
      if (end > clip_start)                                                   \
      {                                                                       \
        if (end > clip_end)                                                   \
        {                                                                     \
          render_window_clip_obj(type, clip_start, clip_end);                 \
        }                                                                     \
        else                                                                  \
        {                                                                     \
          render_window_clip_obj(type, clip_start, end);                      \
        }                                                                     \
      }                                                                       \
    }                                                                         \
    else                                                                      \
    if (end > clip_end)                                                       \
    {                                                                         \
      if (start < clip_end)                                                   \
      {                                                                       \
        render_window_clip_obj(type, start, clip_end);                        \
      }                                                                       \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      render_window_clip_obj(type, start, end);                               \
    }                                                                         \
  }                                                                           \
}                                                                             \


#define render_window_clip_1_obj(type, start, end)                            \
  if (window_1_x1 < 240)                                                      \
  {                                                                           \
    if (window_1_x1 > window_1_x2)                                            \
    {                                                                         \
      render_window_segment_clip(type, start, end, 0, window_1_x2, 1, bldcnt); \
      render_window_segment_clip_obj(type, start, end, window_1_x2, window_1_x1); \
      render_window_segment_clip(type, start, end, window_1_x1, 240, 1, bldcnt); \
    }                                                                         \
    else                                                                      \
    {                                                                         \
      window_1_x2 = LIMIT_MAX(window_1_x2, 240);                              \
      render_window_segment_clip_obj(type, start, end, 0, window_1_x1);       \
      render_window_segment_clip(type, start, end, window_1_x1, window_1_x2, 1, bldcnt); \
      render_window_segment_clip_obj(type, start, end, window_1_x2, 240);     \
    }                                                                         \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    render_window_clip_obj(type, start, end);                                 \
  }                                                                           \


#define render_window_single(type, window_number)                             \
  window_coords(window_number);                                               \
  if (window_##window_number##_x1 > window_##window_number##_x2)              \
  {                                                                           \
    limit_window_horizontal_dimensions(window_number);                        \
    render_window_segment(type, 0, window_##window_number##_x2, window_number, bldcnt); \
    render_window_segment(type, window_##window_number##_x2, window_##window_number##_x1, out, bldcnt); \
    render_window_segment(type, window_##window_number##_x1, 240, window_number, bldcnt); \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    limit_window_horizontal_dimensions(window_number);                        \
    render_window_segment(type, 0, window_##window_number##_x1, out, bldcnt); \
    render_window_segment(type, window_##window_number##_x1, window_##window_number##_x2, window_number, bldcnt); \
    render_window_segment(type, window_##window_number##_x2, 240, out, bldcnt); \
  }                                                                           \

#define render_window_multi(type, front, back)                                \
  if (window_##front##_x1 > window_##front##_x2)                              \
  {                                                                           \
    limit_window_horizontal_dimensions(front);                                \
    render_window_segment(type, 0, window_##front##_x2, front, bldcnt); \
    render_window_clip_##back(type, window_##front##_x2, window_##front##_x1);\
    render_window_segment(type, window_##front##_x1, 240, front, bldcnt); \
  }                                                                           \
  else                                                                        \
  {                                                                           \
    limit_window_horizontal_dimensions(front);                                \
    render_window_clip_##back(type, 0, window_##front##_x1);                  \
    render_window_segment(type, window_##front##_x1, window_##front##_x2, front, bldcnt); \
    render_window_clip_##back(type, window_##front##_x2, 240);                \
  }                                                                           \

#define render_scanline_window_builder(type)                                  \
static void render_scanline_window_##type(u16 *scanline, u16 dispcnt)         \
{                                                                             \
  u16 bldcnt = pIO_REG(REG_BLDCNT);                                           \
  u16 winin  = pIO_REG(REG_WININ);                                            \
  u16 winout = pIO_REG(REG_WINOUT);                                           \
  u16 window_out_enable = winout & 0x3F;                                      \
                                                                              \
  render_scanline_layer_functions_##type();                                   \
                                                                              \
  switch (dispcnt >> 13)                                                      \
  {                                                                           \
    /* Just window 0 */                                                       \
    case 0x01:                                                                \
    {                                                                         \
      render_window_single(type, 0);                                          \
      break;                                                                  \
    }                                                                         \
                                                                              \
    /* Just window 1 */                                                       \
    case 0x02:                                                                \
    {                                                                         \
      render_window_single(type, 1);                                          \
      break;                                                                  \
    }                                                                         \
                                                                              \
    /* Windows 1 and 2 */                                                     \
    case 0x03:                                                                \
    {                                                                         \
      window_coords(0);                                                       \
      window_coords(1);                                                       \
      limit_window_horizontal_dimensions(1);                                  \
      render_window_multi(type, 0, 1);                                        \
      break;                                                                  \
    }                                                                         \
                                                                              \
    /* Just OBJ windows */                                                    \
    case 0x04:                                                                \
    {                                                                         \
   /* u8 window_obj_enable = winout >> 8; */                                  \
      render_window_clip_obj(type, 0, 240);                                   \
      break;                                                                  \
    }                                                                         \
                                                                              \
    /* Window 0 and OBJ window */                                             \
    case 0x05:                                                                \
    {                                                                         \
   /* u8 window_obj_enable = winout >> 8; */                                  \
      window_coords(0);                                                       \
      render_window_multi(type, 0, obj);                                      \
      break;                                                                  \
    }                                                                         \
                                                                              \
    /* Window 1 and OBJ window */                                             \
    case 0x06:                                                                \
    {                                                                         \
   /* u8 window_obj_enable = winout >> 8; */                                  \
      window_coords(1);                                                       \
      render_window_multi(type, 1, obj);                                      \
      break;                                                                  \
    }                                                                         \
                                                                              \
    /* Window 0, 1, and OBJ window */                                         \
    case 0x07:                                                                \
    {                                                                         \
   /* u8 window_obj_enable = winout >> 8; */                                  \
      window_coords(0);                                                       \
      window_coords(1);                                                       \
      render_window_multi(type, 0, 1_obj);                                    \
      break;                                                                  \
    }                                                                         \
  }                                                                           \
}                                                                             \

render_scanline_window_builder(tile);
render_scanline_window_builder(bitmap);

// A BG that is enabled in the middle of the screen takes three lines to be seen (two in the
// bitmap modes), except if it was disabled in the line before. Games that change the mode between
// two lines count on it, or the first lines of the new BG are wrong.

static u32 bg_last_enabled;
static u32 bg_waiting;

static u32 __attribute__((noinline)) delay_changed_bg(u32 enabled, u32 video_mode)
{
  static s8 lines_left[4];
  u32 last_enabled = bg_last_enabled;
  u32 waiting = bg_waiting;
  u32 i;

  for (i = 0; i < 4; i++)
  {
    const u32 bit = 1 << i;

    if ((enabled & bit) != 0)
    {
      // Positive if it is not seen yet, negative if it was disabled in the last line
      if ((last_enabled & bit) == 0)
        lines_left[i] = (((waiting & bit) != 0) && (lines_left[i] < 0)) ? 0 : ((video_mode < 3) ? 3 : 2);
      else if (((waiting & bit) != 0) && (lines_left[i] > 0))
        lines_left[i]--;
      else
        continue;
    }
    else
    {
      if ((last_enabled & bit) != 0)
        lines_left[i] = (((waiting & bit) != 0) && (lines_left[i] > 0)) ? 0 : -1;
      else if (((waiting & bit) != 0) && (lines_left[i] < 0))
        lines_left[i]++;
      else
        continue;
    }

    if (lines_left[i] != 0)
      waiting |= bit;
    else
      waiting &= ~bit;
  }

  bg_last_enabled = enabled;
  bg_waiting = waiting;

  for (i = 0; i < 4; i++)
  {
    if (((waiting & (1 << i)) != 0) && (lines_left[i] > 0))
      enabled &= ~(1 << i);
  }

  return enabled;
}

static inline u32 delay_enabled_bg(u32 enabled, u32 line, u32 video_mode)
{
  enabled &= 0x0F;

  if (line == 0)
  {
    bg_waiting = 0;
    bg_last_enabled = enabled;
  }

  if ((enabled == bg_last_enabled) && (bg_waiting == 0))
    return enabled;

  return delay_changed_bg(enabled, video_mode);
}

static u32 is_window_0_whole_line(void)
{
  const u32 x = pIO_REG(REG_WIN0H);
  const u32 y1 = pIO_REG(REG_WIN0V) >> 8;
  const u32 y2 = pIO_REG(REG_WIN0V) & 0xFF;
  const u32 line = pIO_REG(REG_VCOUNT);

  // From 0 to 240 or more, see window_coords()
  if ((x < 240) || (x > 0xFF) || (y1 > 227))
    return 0;

  if (y1 > y2)
    return (line < y2) || (line >= y1);

  return ((line >= y1) && (line < y2)) || (y2 > 227);
}

static void render_scanline(void)
{
  u16 dispcnt = pIO_REG(REG_DISPCNT);
  u16 *screen_offset = screen_texture + (pIO_REG(REG_VCOUNT) << 8);
  u8  video_mode = dispcnt & 0x07;
  current_video_mode = video_mode;  // Track for profiling
  
  // Reset blend counter at start of frame (scanline 0)
  if (pIO_REG(REG_VCOUNT) == 0) {
    blend_operations = 0;
    // Check if blend effects are enabled this frame
    u16 bldcnt = pIO_REG(REG_BLDCNT);
    if ((bldcnt & 0x3F) != 0) {  // Any source layers for blending
      blend_operations = (bldcnt & 0x3F00) >> 8;  // Target layers as simple metric
    }
  }

  // If OAM has been modified since the last scanline has been updated then
  // reorder and reprofile the OBJ lists.
  {
    static s32 last_obj_cycles = 0;
    const s32 obj_cycles = (option_sprite_limit == 0) ? 0 : (((dispcnt & 0x20) != 0) ? OBJ_CYCLES_HBLANK : OBJ_CYCLES);

    if ((oam_update != 0) || (obj_cycles != last_obj_cycles))
    {
      order_obj(video_mode, obj_cycles);
      oam_update = 0;
      last_obj_cycles = obj_cycles;
    }
  }

  dispcnt = (dispcnt & 0xF0FF) | (delay_enabled_bg(dispcnt >> 8, pIO_REG(REG_VCOUNT), video_mode) << 8);

  // Many games leave a window over the whole screen. Then it only turns layers off, and it
  // is faster to draw the line without windows.
  if (((dispcnt & 0x2000) != 0) && (video_mode < 3) && (is_window_0_whole_line() != 0))
  {
    const u32 enable = pIO_REG(REG_WININ) & 0x3F;

    if (((enable & 0x20) != 0) || ((pIO_REG(REG_BLDCNT) & 0x00C0) == 0))
      dispcnt &= 0x00FF | ((enable & 0x1F) << 8);
  }

  order_layers((dispcnt >> 8) & active_layers[video_mode]);

  // If the screen is in in forced blank draw pure white.
  if ((dispcnt & 0x80) != 0)
  {
    fill_line_color16(0x7FFF, screen_offset, 0, 240);
  }
  else
  {
    if (video_mode < 3)
    {
      if ((dispcnt >> 13) != 0)
      {
        render_scanline_window_tile(screen_offset, dispcnt);
      }
      else
      {
        render_scanline_tile(screen_offset, dispcnt);
      }
    }
    else
    {
      if ((dispcnt >> 13) != 0)
      {
        render_scanline_window_bitmap(screen_offset, dispcnt);
      }
      else
      {
        render_scanline_bitmap(screen_offset, dispcnt);
      }
    }
  }

}

#undef io_registers
#undef affine_reference_x
#undef affine_reference_y

// Lines are not drawn when they end. Their state is stored here, and they are drawn
// together, so the renderers and the game do not evict each other from the instruction
// cache 160 times per frame. The pending lines have to be drawn before anything changes
// the VRAM, the palette or the OAM (see draw_pending_lines in mips_stub.S and
// dma_transfer), and when the screen ends.
//
// Most of the registers are usually the same in the whole screen, so they are only
// stored when one of them changes. DISPSTAT and VCOUNT, in the same word, are apart.

#define LINE_REGISTER_WORDS (LINE_REGISTERS / 2)
#define LINE_VCOUNT_WORD (REG_VCOUNT / 2)

// The registers are used as u16 everywhere else
typedef u32 __attribute__((may_alias)) RegisterWord;

typedef struct
{
  u32 vcount;
  u32 *registers;
  s32 affine_x[2];
  s32 affine_y[2];
} LineState;

static LineState ALIGN_DATA pending_line[GBA_SCREEN_HEIGHT];
static u32 ALIGN_DATA pending_registers[GBA_SCREEN_HEIGHT][LINE_REGISTER_WORDS];
static u32 *last_registers = pending_registers[0];
u32 pending_lines = 0;

void render_pending_lines(void)
{
  LineState *line = pending_line;
  u32 *registers = NULL;
  u32 lines = pending_lines;

  pending_lines = 0;

  if (palette_update != 0)
    update_screen_palette();

  for (; lines > 0; lines--, line++)
  {
    if (line->registers != registers)
    {
      registers = line->registers;
      memcpy(line_registers, registers, sizeof(line_registers));
    }

    ((RegisterWord *)line_registers)[LINE_VCOUNT_WORD] = line->vcount;
    line_affine_x[0] = line->affine_x[0];
    line_affine_x[1] = line->affine_x[1];
    line_affine_y[0] = line->affine_y[0];
    line_affine_y[1] = line->affine_y[1];
    render_scanline();
  }
}

static u32 line_registers_changed(const RegisterWord *current)
{
  u32 changed = current[0] ^ last_registers[0];
  u32 i;

  for (i = LINE_VCOUNT_WORD + 1; i < LINE_REGISTER_WORDS; i++)
    changed |= current[i] ^ last_registers[i];

  return changed;
}

void update_scanline(void)
{
  const RegisterWord *current = (RegisterWord *)io_registers;
  LineState *line;

  // Turning the screen off and on can make a line end more than once
  if (pending_lines == GBA_SCREEN_HEIGHT)
    render_pending_lines();

  if ((pending_lines == 0) || (line_registers_changed(current) != 0))
  {
    last_registers = (pending_lines == 0) ? pending_registers[0] : (last_registers + LINE_REGISTER_WORDS);
    memcpy(last_registers, current, sizeof(pending_registers[0]));
  }

  line = pending_line + pending_lines;
  line->vcount = current[LINE_VCOUNT_WORD];
  line->registers = last_registers;
  line->affine_x[0] = affine_reference_x[0];
  line->affine_x[1] = affine_reference_x[1];
  line->affine_y[0] = affine_reference_y[0];
  line->affine_y[1] = affine_reference_y[1];
  pending_lines++;

  affine_reference_x[0] += *((s16 *)io_registers + REG_BG2PB);
  affine_reference_y[0] += *((s16 *)io_registers + REG_BG2PD);
  affine_reference_x[1] += *((s16 *)io_registers + REG_BG3PB);
  affine_reference_y[1] += *((s16 *)io_registers + REG_BG3PD);
}

void init_video(int devkit_version)
{
  disp_frame = (void *)0;
  draw_frame = (void *)PSP_FRAME_SIZE;

  sceGuDisplay(GU_FALSE);

  sceGuInit();
  sceGuStart(GU_DIRECT, display_list);

  sceGuDrawBuffer(GU_PSM_5551, draw_frame, PSP_LINE_SIZE);
  sceGuDispBuffer(PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, disp_frame, PSP_LINE_SIZE);

  sceGuOffset(2048 - (PSP_SCREEN_WIDTH / 2), 2048 - (PSP_SCREEN_HEIGHT / 2));
  sceGuViewport(2048, 2048, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT);

  sceGuScissor(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT);
  sceGuEnable(GU_SCISSOR_TEST);

  sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
  sceGuTexMode(GU_PSM_5551, 0, 0, GU_FALSE);
  sceGuTexImage(0, 256, 256, GBA_LINE_SIZE, screen_texture);
  sceGuTexFlush();
  sceGuEnable(GU_TEXTURE_2D);

  sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
  sceGuDisable(GU_BLEND);

  sceGuFinish();
  sceGuSync(0, GU_SYNC_FINISH);

  sceDisplayWaitVblankStart();
  sceGuDisplay(GU_TRUE);

  generate_display_list(1.5);
  update_screen = bitbilt_gu;

  load_volume_icon(devkit_version);
  
  // Now, before the games take the memory
  color_table = (u16 *)safe_malloc(32768 * sizeof(u16));
  update_color_table();
  
}

void video_term(void)
{
  sceGuDisplay(GU_FALSE);
  sceGuTerm();
}

// The GE draws the frame on its own while the CPU goes on with the vertical blank of
// the GBA, that does not change screen_texture. Every list of a frame has its own
// memory, as they can be waiting. Call finish_screen before anything that needs the
// frame, uses the GE or writes to screen_texture again.

static u8 screen_is_drawing = 0;

void finish_screen(void)
{
  if (screen_is_drawing == 0)
    return;

  screen_is_drawing = 0;
  sceGuSync(0, GU_SYNC_FINISH);

  // Overlay borders (PNG overlay) — drawn last so they cover the grid at the edges.
  render_overlay();
}

void flip_screen(u32 vsync)
{
  finish_screen();

  if (vsync != 0) sceDisplayWaitVblankStart();

  disp_frame = draw_frame;
  draw_frame = sceGuSwapBuffers();
}

static void *psp_vram_addr(void *frame, u32 x, u32 y)
{
  return (void *)(((u32)frame | 0x44000000) + ((x + (y << 9)) << 1));
}


static void generate_display_list(float mag)
{
  u32 i, dx, dy, dw, dh;
  Vertex *vertices, *vertices_tmp;

  dw = GBA_SCREEN_WIDTH  * mag;
  dh = GBA_SCREEN_HEIGHT * mag;

  // Apply user-specified X/Y offset for overlay positioning
  /*
  FILE *debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "generate_display_list: READING offset vars: option_overlay_offset_x=%d, option_overlay_offset_y=%d\n", 
            option_overlay_offset_x, option_overlay_offset_y);
    fclose(debug_log);
  }
  */
  
  // Calculate position: default center + user offset (allowing negative movement)
  u32 default_dx = (PSP_SCREEN_WIDTH  - dw) >> 1;
  u32 default_dy = (PSP_SCREEN_HEIGHT - dh) >> 1;
  
  // Convert offset to signed and allow movement in both directions from center
  int offset_x_signed = (int)option_overlay_offset_x - 120; // Range: -120 to +120
  int offset_y_signed = (int)option_overlay_offset_y - 56;  // Range: -56 to +56
  
  // Calculate new position with bounds checking
  int new_dx = (int)default_dx + offset_x_signed;
  int new_dy = (int)default_dy + offset_y_signed;
  
  // Clamp to screen bounds to prevent crashes
  dx = (new_dx < 0) ? 0 : (new_dx > PSP_SCREEN_WIDTH - dw) ? PSP_SCREEN_WIDTH - dw : new_dx;
  dy = (new_dy < 0) ? 0 : (new_dy > PSP_SCREEN_HEIGHT - dh) ? PSP_SCREEN_HEIGHT - dh : new_dy;
  
  /*
  debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "generate_display_list: mag=%.2f, dw=%d, dh=%d, default_dx=%d, default_dy=%d, offset_x=%d, offset_y=%d, final_dx=%d, final_dy=%d\n", 
            mag, dw, dh, default_dx, default_dy, option_overlay_offset_x, option_overlay_offset_y, dx, dy);
    fclose(debug_log);
  }
  */

  sceGuStart(GU_CALL, display_list_0);
  sceGuClearColor(0);
  sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);

  vertices = (Vertex *)sceGuGetMemory(VERTEX_COUNT * sizeof(Vertex));

  if (vertices != NULL)
  {
    memset(vertices, 0, VERTEX_COUNT * sizeof(Vertex));

    vertices_tmp = vertices;

    for (i = 0; (i + SLICE) < GBA_SCREEN_WIDTH; i += SLICE)
    {
      vertices_tmp[0].u = i;
      vertices_tmp[0].v = 0;
      vertices_tmp[0].x = dx + (i * mag);
      vertices_tmp[0].y = dy;

      vertices_tmp[1].u = i + SLICE;
      vertices_tmp[1].v = GBA_SCREEN_HEIGHT;
      vertices_tmp[1].x = dx + ((i + SLICE) * mag);
      vertices_tmp[1].y = dy + dh;

      vertices_tmp += 2;
    }

    if (i < GBA_SCREEN_WIDTH)
    {
      vertices_tmp[0].u = i;
      vertices_tmp[0].v = 0;
      vertices_tmp[0].x = dx + (i * mag);
      vertices_tmp[0].y = dy;

      vertices_tmp[1].u = GBA_SCREEN_WIDTH;
      vertices_tmp[1].v = GBA_SCREEN_HEIGHT;
      vertices_tmp[1].x = dx + dw;
      vertices_tmp[1].y = dy + dh;
    }

    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, VERTEX_COUNT, 0, vertices);
  }

  sceGuFinish();

  // Also build Scale2x companion list for this same rect (UV doubled, same XY)
  generate_display_list_2x_for_rect(dx, dy, dw, dh);
}

// Sharp Bilinear: simple 2× pixel doubling 240×160 → 480×320 into scale2x_buffer.
// Each GBA pixel becomes an exact 2×2 block — no smoothing, no rounding.
// GPU then applies bilinear only for the sub-integer vertical step (320→272),
// which is a much smaller interpolation than going directly from 160→272.
// Sharp Bilinear companion display list: same screen rect as the current display mode,
// but UV coordinates are doubled (u=0..480, v=0..320) to map scale2x_buffer correctly.
//
// Key insight for zoom/2× mode: dh=320 > PSP height 272, so GU clips the bottom
// naturally → every visible screen row maps 1:1 to exactly one texture row,
// eliminating the vertical compression that caused rounded/blurred letters.
//
// For other modes (4:3, stretch, 1.5×) where dh ≤ 272, GU compresses 320→dh rows;
// some minor interpolation occurs but aspect ratio and magnification are respected.
static void generate_display_list_2x_for_rect(u32 dx, u32 dy, u32 dw, u32 dh)
{
  u32 i;
  Vertex *vertices, *vertices_tmp;

  // Save display rect so apply_grid_overlay_gu() can draw screen-space grid lines.
  cur_disp_dx = dx;  cur_disp_dy = dy;
  cur_disp_dw = dw;  cur_disp_dh = dh;

  sceGuStart(GU_CALL, display_list_s2x);
  sceGuClearColor(0);
  sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);

  vertices = (Vertex *)sceGuGetMemory(VERTEX_COUNT * sizeof(Vertex));

  if (vertices != NULL)
  {
    memset(vertices, 0, VERTEX_COUNT * sizeof(Vertex));
    vertices_tmp = vertices;

    for (i = 0; (i + SLICE) < GBA_SCREEN_WIDTH; i += SLICE)
    {
      // UV: doubled x (0..480), full y (0..320)
      // XY: same proportional slice of the destination rect as the normal display list
      vertices_tmp[0].u = (u16)(i * 2);
      vertices_tmp[0].v = 0;
      vertices_tmp[0].x = (u16)(dx + (i * dw) / GBA_SCREEN_WIDTH);
      vertices_tmp[0].y = (u16)dy;

      vertices_tmp[1].u = (u16)((i + SLICE) * 2);
      vertices_tmp[1].v = (u16)SCALE2X_H;
      vertices_tmp[1].x = (u16)(dx + ((i + SLICE) * dw) / GBA_SCREEN_WIDTH);
      vertices_tmp[1].y = (u16)(dy + dh);

      vertices_tmp += 2;
    }

    // Final (remainder) slice
    vertices_tmp[0].u = (u16)(i * 2);
    vertices_tmp[0].v = 0;
    vertices_tmp[0].x = (u16)(dx + (i * dw) / GBA_SCREEN_WIDTH);
    vertices_tmp[0].y = (u16)dy;

    vertices_tmp[1].u = (u16)SCALE2X_W;
    vertices_tmp[1].v = (u16)SCALE2X_H;
    vertices_tmp[1].x = (u16)(dx + dw);
    vertices_tmp[1].y = (u16)(dy + dh);

    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
                   VERTEX_COUNT, 0, vertices);
  }

  sceGuFinish();
}

// Grid overlay: multiplies the PSP framebuffer by the brightness of each column and of
// each row. Runs in the GE, after the main screen render.
//
// A GBA pixel is not a whole number of PSP pixels wide, so lines of one PSP pixel would be
// uneven. Instead, each strip is as dark as the part of a line that it covers, and every
// GBA pixel loses the same light.

static u32 add_grid_strips(GridVertex *v, u32 is_column, u32 gba_size, u32 brightness, u32 width)
{
  const u32 first = (is_column != 0) ? cur_disp_dx : cur_disp_dy;
  const u32 size  = (is_column != 0) ? cur_disp_dw : cur_disp_dh;
  const u32 limit = (is_column != 0) ? PSP_SCREEN_WIDTH : PSP_SCREEN_HEIGHT;
  const float scale = (float)gba_size / (float)size;
  const float line = (float)width / 256.0f;
  u32 count = 0;
  u32 i;

  for (i = 0; (i < size) && ((first + i) < limit); i++)
  {
    // What this strip covers, in GBA pixels. The line is at the end of each one.
    float from = (float)i * scale;
    const float to = from + scale;
    float covered = 0.0f;

    while (from < to)
    {
      const float cell = (float)(u32)(from + 0.0001f);
      const float end = (to < (cell + 1.0f)) ? to : (cell + 1.0f);
      const float dark = (from > (cell + 1.0f - line)) ? from : (cell + 1.0f - line);

      if (end > dark)
        covered += end - dark;

      from = end + 0.0001f;
    }

    const u32 light = 255 - (u32)(((covered / scale) * (float)(255 - brightness)) + 0.5f);
    const float x0 = (float)((is_column != 0) ? (first + i) : cur_disp_dx);
    const float y0 = (float)((is_column != 0) ? cur_disp_dy : (first + i));

    v[0].color = v[1].color = 0xFF000000 | (light << 16) | (light << 8) | light;
    v[0].x = x0;
    v[0].y = y0;
    v[1].x = (is_column != 0) ? (x0 + 1.0f) : (x0 + (float)cur_disp_dw);
    v[1].y = (is_column != 0) ? (y0 + (float)cur_disp_dh) : (y0 + 1.0f);
    v[0].z = v[1].z = 0.0f;
    v += 2;
    count += 2;
  }

  return count;
}

static void apply_grid_overlay_gu(void)
{
  // Brightness of the lines (0 to 255), their width (256 is a GBA pixel), and how much
  // light is added to the whole screen to make up for them (255 is the double)
  static const u8 grid_brightness[GRID_MAX + 1] = { 255, 208, 176, 144 };
  static const u8 grid_width[GRID_MAX + 1]      = {   0, 112, 112, 112 };
  static const u8 grid_light[GRID_MAX + 1]      = {   0,  16,  48,  84 };
  static u32 last_dx = ~0u, last_dy, last_dw, last_dh, last_grid;
  static u32 count;

  // Without enlarging, there is no room for the lines
  if ((option_grid == 0) || (option_grid > GRID_MAX) || (cur_disp_dw <= GBA_SCREEN_WIDTH))
    return;

  if ((cur_disp_dx != last_dx) || (cur_disp_dy != last_dy) || (cur_disp_dw != last_dw) ||
      (cur_disp_dh != last_dh) || (option_grid != last_grid))
  {
    const u32 light = grid_light[option_grid];

    grid_vertices[0].color = grid_vertices[1].color = 0xFF000000 | (light << 16) | (light << 8) | light;
    grid_vertices[0].x = (float)cur_disp_dx;
    grid_vertices[0].y = (float)cur_disp_dy;
    grid_vertices[1].x = (float)(cur_disp_dx + cur_disp_dw);
    grid_vertices[1].y = (float)(cur_disp_dy + cur_disp_dh);
    grid_vertices[0].z = grid_vertices[1].z = 0.0f;

    count = 2;
    count += add_grid_strips(grid_vertices + count, 1, GBA_SCREEN_WIDTH,
     grid_brightness[option_grid], grid_width[option_grid]);
    count += add_grid_strips(grid_vertices + count, 0, GBA_SCREEN_HEIGHT,
     grid_brightness[option_grid], grid_width[option_grid]);
    sceKernelDcacheWritebackRange(grid_vertices, count * sizeof(GridVertex));

    last_dx = cur_disp_dx;
    last_dy = cur_disp_dy;
    last_dw = cur_disp_dw;
    last_dh = cur_disp_dh;
    last_grid = option_grid;
  }

  sceGuStart(GU_DIRECT, display_list_grid);
  sceGuDisable(GU_TEXTURE_2D);
  sceGuEnable(GU_BLEND);
  // Lines: result = 0 * strip + strip * screen
  sceGuBlendFunc(GU_ADD, GU_FIX, GU_SRC_COLOR, 0, 0);
  sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
   (s32)(count - 2), NULL, grid_vertices + 2);
  // Light: result = light * screen + screen. It goes after the lines, because then the
  // white of the pixels that is lost for being more than white is still in their lines.
  sceGuBlendFunc(GU_ADD, GU_DST_COLOR, GU_FIX, 0, 0x00FFFFFF);
  sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
   2, NULL, grid_vertices);
  sceGuDisable(GU_BLEND);
  sceGuEnable(GU_TEXTURE_2D);
  sceGuFinish();
}

// Draw a 240x160 texture over the current draw buffer, pixel by pixel.

static void draw_gba_texture(u16 *texture)
{
  Vertex *v;
  u32 i;

  sceGuTexImage(0, 256, 256, GBA_LINE_SIZE, texture);
  sceGuTexFlush();

  v = (Vertex *)sceGuGetMemory(VERTEX_COUNT * sizeof(Vertex));
  if (v == NULL)
    return;

  memset(v, 0, VERTEX_COUNT * sizeof(Vertex));

  for (i = 0; i < VERTEX_COUNT / 2; i++)
  {
    u32 end = LIMIT_MAX((i + 1) * SLICE, GBA_SCREEN_WIDTH);

    v[i * 2].u = v[i * 2].x = i * SLICE;
    v[i * 2 + 1].u = v[i * 2 + 1].x = end;
    v[i * 2 + 1].v = v[i * 2 + 1].y = GBA_SCREEN_HEIGHT;
  }

  sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, VERTEX_COUNT, 0, v);
}

// Look for games that alternate two images: points of the screen that have one color
// in the odd frames and another one in the even frames, for the last four frames.
// Moving things change every time, and still ones never do. The exception are the
// dithered backgrounds, that can look the same again after two frames of scroll: the
// frames where a text BG is moving are not taken as flicker.
// The points can miss something small, like a shadow, and they are useless while the screen
// moves. So look at the sprites in use too: how many of each size, wherever they are.

#define FLICKER_COLUMNS    16
#define FLICKER_ROWS       20
#define FLICKER_POINTS     (FLICKER_COLUMNS * FLICKER_ROWS)
#define FLICKER_MIN_POINTS 6    // to say that a frame flickers
#define FLICKER_FRAMES     9    // frames kept

static u8 flicker_found = 0;

// The scroll of the text BGs in use.

static u32 text_scroll_checksum(void)
{
  static const u8 text_layers[8] = { 0x0F, 0x03, 0, 0, 0, 0, 0, 0 };
  u16 dispcnt = pIO_REG(REG_DISPCNT);
  u32 layers = (dispcnt >> 8) & text_layers[dispcnt & 0x07];
  u32 checksum = layers;
  u32 i;

  for (i = 0; i < 4; i++)
  {
    if (((layers >> i) & 1) != 0)
    {
      checksum = (checksum * 0x01000193) ^ pIO_REG(REG_BG0HOFS + (i << 1));
      checksum = (checksum * 0x01000193) ^ pIO_REG(REG_BG0VOFS + (i << 1));
    }
  }

  return checksum;
}

static u32 sprites_checksum(void)
{
  u16 *oam = (u16 *)oam_ram;
  u32 checksum = 0;
  u32 i;

  if ((pIO_REG(REG_DISPCNT) & 0x1000) == 0)
    return 0;

  for (i = 0; i < 128; i++, oam += 4)
  {
    u32 attribute0 = oam[0];
    u32 size = ((attribute0 >> 14) << 2) | (oam[1] >> 14);
    u32 x = oam[1] & 0x1FF;
    u32 y = attribute0 & 0xFF;
    u32 zoom = ((attribute0 & 0x0300) == 0x0300) ? 1 : 0;

    // Hidden, or out of the screen
    if (((attribute0 & 0x0300) == 0x0200) || (size >= 12) ||
        ((y >= 160) && ((y + (obj_height_table[size] << zoom)) <= 256)) ||
        ((x >= 240) && ((x + (obj_width_table[size] << zoom)) <= 512)))
      continue;

    checksum += 1 << (size << 1);
  }

  return checksum;
}

static void detect_flicker(void)
{
  static u32 points_sprites[FLICKER_FRAMES];
  static u16 points[FLICKER_FRAMES][FLICKER_POINTS];
  static u32 points_frame[FLICKER_FRAMES];
  static u32 points_scroll[FLICKER_FRAMES];
  static u32 flicker_count = 0, calm_count = 0;
  u16 *current, *before[3];
  u32 sprites_before[3];
  u32 sprites = sprites_checksum();
  u32 before_count = 0;
  u32 scroll = text_scroll_checksum();
  u32 is_scrolling = 0;
  u32 is_sprite = 0;
  u32 x, y, i, count = 0;

  // Find the last three frames drawn of alternate kinds: other, same, other
  for (i = 1; (i < FLICKER_FRAMES) && (before_count < 3); i++)
  {
    u32 frame = emulated_frame - i;

    if ((points_frame[frame % FLICKER_FRAMES] == frame) && ((i & 1) != (before_count & 1)))
    {
      // The last frame of this kind should have the same scroll
      if ((before_count == 1) && (points_scroll[frame % FLICKER_FRAMES] != scroll))
        is_scrolling = 1;

      sprites_before[before_count] = points_sprites[frame % FLICKER_FRAMES];
      before[before_count++] = points[frame % FLICKER_FRAMES];
    }
  }

  current = points[emulated_frame % FLICKER_FRAMES];
  points_frame[emulated_frame % FLICKER_FRAMES] = emulated_frame;
  points_scroll[emulated_frame % FLICKER_FRAMES] = scroll;
  points_sprites[emulated_frame % FLICKER_FRAMES] = sprites;

  for (y = 0, i = 0; y < FLICKER_ROWS; y++)
  {
    u16 *line = screen_texture + (((y * 8) + ((y * 3) & 0x07)) * GBA_LINE_SIZE);

    for (x = 0; x < FLICKER_COLUMNS; x++, i++)
      current[i] = line[(x * 15) + ((y * 7) % 15)];
  }

  // Too many frames were skipped, there is nothing to compare with
  if (before_count < 3)
    return;

  for (i = 0; i < FLICKER_POINTS; i++)
  {
    if ((current[i] == before[1][i]) && (current[i] != before[0][i]) && (before[0][i] == before[2][i]))
      count++;
  }

  if ((sprites == sprites_before[1]) && (sprites != sprites_before[0]) && (sprites_before[0] == sprites_before[2]))
  {
    // It is not so sure, wait for some more
    is_sprite = (count < FLICKER_MIN_POINTS) || (is_scrolling != 0);
    count = FLICKER_MIN_POINTS;
    is_scrolling = 0;
  }

  if (count >= FLICKER_MIN_POINTS)
  {
    if (is_scrolling != 0)
      return;

    calm_count = 0;
    flicker_count += (is_sprite != 0) ? 1 : 2;
    if (flicker_count >= 8)
      flicker_found = 1;
  }
  else
  {
    calm_count++;
    if (calm_count >= 8)
    {
      flicker_count = 0;
      if (calm_count >= 60)
        flicker_found = 0;
    }
  }
}

u32 frame_blend_is_active(void)
{
  return (option_frame_blend == 1) || ((option_frame_blend == 2) && (flicker_found != 0));
}

// Frame blending: average this frame with the last one drawn of the other kind, odd or
// even, like the slow LCD of the GBA did. Some games alternate two images every frame
// counting on that. Everything is done by the GE. Returns the texture to show.

static u16 *blend_frames(void)
{
  static u32 last_frame[2];
  static u8 last_is_valid[2] = { 0, 0 };
  u32 kind = emulated_frame & 1;
  u32 other_kind = kind ^ 1;

  if (option_frame_blend == 2)
    detect_flicker();

  if (frame_blend_is_active() == 0)
  {
    last_is_valid[0] = last_is_valid[1] = 0;
    return screen_texture;
  }

  sceGuStart(GU_DIRECT, display_list_blend);
  sceGuScissor(0, 0, GBA_SCREEN_WIDTH, GBA_SCREEN_HEIGHT);
  sceGuTexFilter(GU_NEAREST, GU_NEAREST);
  sceGuDisable(GU_BLEND);

  sceGuDrawBuffer(GU_PSM_5551, (void *)BLEND_MIX_VRAM_OFFSET, GBA_LINE_SIZE);
  draw_gba_texture(screen_texture);

  // After a pause, the other frame is too old
  if ((last_is_valid[other_kind] != 0) && ((emulated_frame - last_frame[other_kind]) <= (FRAME_BLEND_MAX_AGE * 3)))
  {
    sceGuEnable(GU_BLEND);
    // With 80 in both, the sum is one level brighter in some colors
    sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, 0x00808080u, 0x007F7F7Fu);
    draw_gba_texture((u16 *)(0x4000000 + BLEND_LAST_VRAM_OFFSET + (other_kind * BLEND_SIZE)));
    sceGuDisable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
  }

  // Keep this frame for the next ones
  sceGuDrawBuffer(GU_PSM_5551, (void *)(BLEND_LAST_VRAM_OFFSET + (kind * BLEND_SIZE)), GBA_LINE_SIZE);
  draw_gba_texture(screen_texture);

  sceGuDrawBuffer(GU_PSM_5551, draw_frame, PSP_LINE_SIZE);
  sceGuScissor(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT);
  if (option_screen_filter != FILTER_NEAREST)
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);

  sceGuFinish();

  last_is_valid[kind] = 1;
  last_frame[kind] = emulated_frame;
  return blend_mix_texture;
}

static void bitbilt_gu(void)
{
  u16 *source_texture;

  finish_screen();

  // Drain the CPU write buffer: the last scanlines must be visible to the GE.
  sceKernelDcacheWritebackRange(screen_texture,
    GBA_SCREEN_HEIGHT * GBA_LINE_SIZE * sizeof(u16));

  source_texture = blend_frames();

  if (option_screen_filter >= FILTER_SHARP_BILINEAR)
  {
    u32 i;
    // Smooth: the first pass is filtered too, like a bicubic
    const u32 pass1_filter = (option_screen_filter == FILTER_SMOOTH) ? GU_LINEAR : GU_NEAREST;
    Vertex *v, *vp;

    // Two-pass GPU Sharp Bilinear:
    //   Pass 1: GE nearest-neighbor upscale screen_texture 240×160 → scale2x_buffer 480×320.
    //   Pass 2 (display_list_s2x): GE bilinear render scale2x_buffer 480×320 → framebuffer.
    //
    // Pass 1 is built inline as a GU_DIRECT submission so the draw-buffer change is
    // handled by the normal GU_DIRECT dispatch path.  Using a pre-built GU_CALL list
    // for a render-to-texture pass is non-standard on PSP and caused double-image
    // artifacts; every PSP render-to-texture example uses a dedicated GU_DIRECT submission.
    // Pass 1: GE nearest-neighbor upscale screen_texture → scale2x_buffer.
    sceGuStart(GU_DIRECT, display_list_pass1);
    sceGuDrawBuffer(GU_PSM_5551, (void *)SCALE2X_VRAM_OFFSET, SCALE2X_LINE_SIZE);
    sceGuScissor(0, 0, SCALE2X_W, SCALE2X_H);
    sceGuTexMode(GU_PSM_5551, 0, 0, GU_FALSE);
    sceGuTexImage(0, 256, 256, GBA_LINE_SIZE, source_texture);
    sceGuTexFilter(pass1_filter, pass1_filter);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_TEXTURE_2D);

    v = (Vertex *)sceGuGetMemory(VERTEX_COUNT * sizeof(Vertex));
    if (v != NULL)
    {
      memset(v, 0, VERTEX_COUNT * sizeof(Vertex));
      vp = v;
      for (i = 0; (i + SLICE) < GBA_SCREEN_WIDTH; i += SLICE)
      {
        vp[0].u = (u16)i;                  vp[0].v = 0;
        vp[0].x = (u16)(i * 2);            vp[0].y = 0;
        vp[1].u = (u16)(i + SLICE);        vp[1].v = (u16)GBA_SCREEN_HEIGHT;
        vp[1].x = (u16)((i + SLICE) * 2);  vp[1].y = (u16)SCALE2X_H;
        vp += 2;
      }
      vp[0].u = (u16)i;                    vp[0].v = 0;
      vp[0].x = (u16)(i * 2);              vp[0].y = 0;
      vp[1].u = (u16)GBA_SCREEN_WIDTH;     vp[1].v = (u16)GBA_SCREEN_HEIGHT;
      vp[1].x = (u16)SCALE2X_W;            vp[1].y = (u16)SCALE2X_H;

      sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
                     VERTEX_COUNT, 0, v);
    }
    sceGuFinish();

    // Pass 2: bilinear render scale2x_buffer → framebuffer.
    sceGuStart(GU_DIRECT, display_list);
    sceGuDrawBuffer(GU_PSM_5551, draw_frame, PSP_LINE_SIZE);
    sceGuScissor(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT);
    sceGuTexImage(0, 512, 512, SCALE2X_LINE_SIZE, scale2x_buffer);
    gpu_tex_is_2x = 1;
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexFlush();
    sceGuCallList(display_list_s2x);
    sceGuFinish();
  }
  else
  {
    // Native path: GPU scales 240×160 screen_texture directly to display.
    sceGuStart(GU_DIRECT, display_list);
    if (gpu_tex_is_2x || source_texture != screen_texture) {
      sceGuTexImage(0, 256, 256, GBA_LINE_SIZE, source_texture);
      gpu_tex_is_2x = 0;
    }
    sceGuTexFlush();
    sceGuCallList(display_list_0);
    // The volume icon is drawn from screen_texture, leave it selected
    if (source_texture != screen_texture)
      sceGuTexImage(0, 256, 256, GBA_LINE_SIZE, screen_texture);
    sceGuFinish();
  }

  // Grid overlay: draw darkened strips in PSP screen space via GPU multiply blend.
  apply_grid_overlay_gu();

  screen_is_drawing = 1;
}

// 4:3 display list - fits GBA image into PSP screen with correct 4:3 proportions
// No cropping, no distortion — pillarboxed with black bars on left/right
static void generate_display_list_4x3(void)
{
  u32 i;
  Vertex *vertices, *vertices_tmp;

  // At PSP height 272, a 4:3 width = 272 * 4/3 = ~362px
  // Centre horizontally with ~59px margins each side
  u32 dh = PSP_SCREEN_HEIGHT;             // 272
  u32 dw = (dh * 4) / 3;                 // 362
  u32 dx = (PSP_SCREEN_WIDTH - dw) / 2;  // ~59
  u32 dy = 0;

  sceGuStart(GU_CALL, display_list_0);
  sceGuClearColor(0);
  sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);

  vertices = (Vertex *)sceGuGetMemory(VERTEX_COUNT * sizeof(Vertex));

  if (vertices != NULL)
  {
    memset(vertices, 0, VERTEX_COUNT * sizeof(Vertex));
    vertices_tmp = vertices;

    for (i = 0; (i + SLICE) < GBA_SCREEN_WIDTH; i += SLICE)
    {
      vertices_tmp[0].u = i;
      vertices_tmp[0].v = 0;
      vertices_tmp[0].x = dx + ((i * dw) / GBA_SCREEN_WIDTH);
      vertices_tmp[0].y = dy;

      vertices_tmp[1].u = i + SLICE;
      vertices_tmp[1].v = GBA_SCREEN_HEIGHT;
      vertices_tmp[1].x = dx + (((i + SLICE) * dw) / GBA_SCREEN_WIDTH);
      vertices_tmp[1].y = dy + dh;

      vertices_tmp += 2;
    }

    vertices_tmp[0].u = i;
    vertices_tmp[0].v = 0;
    vertices_tmp[0].x = dx + ((i * dw) / GBA_SCREEN_WIDTH);
    vertices_tmp[0].y = dy;

    vertices_tmp[1].u = GBA_SCREEN_WIDTH;
    vertices_tmp[1].v = GBA_SCREEN_HEIGHT;
    vertices_tmp[1].x = dx + dw;
    vertices_tmp[1].y = dy + dh;

    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
                   VERTEX_COUNT, 0, vertices);
  }

  sceGuFinish();

  // Scale2x companion list for 4:3 mode
  generate_display_list_2x_for_rect(dx, dy, dw, dh);
}

// Stretch display list - stretches GBA screen to fill entire PSP screen (480x272)
static void generate_display_list_stretch(void)
{
  u32 i, dx, dy, dw, dh;
  Vertex *vertices, *vertices_tmp;

  // Stretch to fill entire PSP screen
  dw = PSP_SCREEN_WIDTH;  // 480 (instead of 240*mag)
  dh = PSP_SCREEN_HEIGHT; // 272 (instead of 160*mag)
  
  // No offset for stretch mode - always use full screen
  dx = 0;
  dy = 0;
  
  /*
  FILE *debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "generate_display_list_stretch: stretching to full PSP screen dw=%d, dh=%d\n", dw, dh);
    fclose(debug_log);
  }
  */

  sceGuStart(GU_CALL, display_list_0);
  sceGuClearColor(0);
  sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);

  vertices = (Vertex *)sceGuGetMemory(VERTEX_COUNT * sizeof(Vertex));

  if (vertices != NULL)
  {
    memset(vertices, 0, VERTEX_COUNT * sizeof(Vertex));

    vertices_tmp = vertices;

    for (i = 0; (i + SLICE) < GBA_SCREEN_WIDTH; i += SLICE)
    {
      vertices_tmp[0].u = i;
      vertices_tmp[0].v = 0;
      vertices_tmp[0].x = dx + ((i * dw) / GBA_SCREEN_WIDTH);
      vertices_tmp[0].y = dy;

      vertices_tmp[1].u = i + SLICE;
      vertices_tmp[1].v = GBA_SCREEN_HEIGHT;
      vertices_tmp[1].x = dx + (((i + SLICE) * dw) / GBA_SCREEN_WIDTH);
      vertices_tmp[1].y = dy + dh;

      vertices_tmp += 2;
    }

    vertices_tmp[0].u = i;
    vertices_tmp[0].v = 0;
    vertices_tmp[0].x = dx + ((i * dw) / GBA_SCREEN_WIDTH);
    vertices_tmp[0].y = dy;

    vertices_tmp[1].u = GBA_SCREEN_WIDTH;
    vertices_tmp[1].v = GBA_SCREEN_HEIGHT;
    vertices_tmp[1].x = dx + dw;
    vertices_tmp[1].y = dy + dh;

    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, VERTEX_COUNT, 0, vertices);
  }

  sceGuFinish();

  // Scale2x companion list for stretch mode
  generate_display_list_2x_for_rect(dx, dy, dw, dh);
}


// A copy of a screen without the color options that it was drawn with: colors that give
// the same ones with these options. NULL if there is not enough memory.

u16 *copy_screen_without_color_options(const u16 *screen)
{
  u16 *original = (u16 *)malloc(32768 * sizeof(u16));
  u16 *copy = (u16 *)malloc(GBA_SCREEN_SIZE);
  s32 i;

  if ((original == NULL) || (copy == NULL))
  {
    free(original);
    free(copy);
    return NULL;
  }

  for (i = 0; i < 32768; i++)
    original[i] = i;

  for (i = 32767; i >= 0; i--)
    original[apply_color_options(i) & 0x7FFF] = i;

  for (i = 0; i < (GBA_SCREEN_WIDTH * GBA_SCREEN_HEIGHT); i++)
    copy[i] = original[screen[i] & 0x7FFF];

  free(original);
  return copy;
}

// Draw a screen as the game would do it with the options of now. Without a preview it
// stays in the draw buffer. With it, the center goes there, pixel by pixel.

void draw_screen_with_options(const u16 *screen, u16 *preview)
{
  const u32 filter = (option_screen_filter >= FILTER_SHARP_BILINEAR) ? GU_LINEAR : option_screen_filter;
  u32 x, y;

  finish_screen();

  for (y = 0; y < GBA_SCREEN_HEIGHT; y++)
  {
    for (x = 0; x < GBA_SCREEN_WIDTH; x++)
      screen_texture[(y * GBA_LINE_SIZE) + x] = apply_color_options(*screen++);
  }

  set_gba_resolution();

  sceGuStart(GU_DIRECT, display_list);
  sceGuTexFilter(filter, filter);
  sceGuFinish();
  sceGuSync(0, GU_SYNC_FINISH);

  update_screen();
  finish_screen();

  if (preview == NULL)
    return;

  for (y = 0; y < GBA_SCREEN_HEIGHT; y++)
  {
    memcpy(preview, psp_vram_addr(draw_frame, (PSP_SCREEN_WIDTH - GBA_SCREEN_WIDTH) / 2, y + ((PSP_SCREEN_HEIGHT - GBA_SCREEN_HEIGHT) / 2)),
     GBA_SCREEN_WIDTH * sizeof(u16));
    preview += GBA_SCREEN_WIDTH;
  }
}


#define NORMAL_BLEND(c0, c1) ((c0 & c1) + (((c0 ^ c1) & 0x7bde) >> 1))

static void bitbilt_sw(void)
{
  u32 x, y;
  u16 *vptr, *vptr0;
  u16 *d, *d0;

  sceGuStart(GU_DIRECT, display_list);

  sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);

  sceGuFinish();
  sceGuSync(0, GU_SYNC_FINISH);

  vptr0 = (u16 *)psp_vram_addr(draw_frame, 60, 16);
  d0 = screen_texture;

  for (y = 0; y < (GBA_SCREEN_HEIGHT / 2); y++)
  {
    vptr = vptr0;
    d = d0;

    for (x = 0; x < (GBA_SCREEN_WIDTH / 2); x++, d += 2)
    {
      vptr[0] = d[0];
      vptr[2] = d[1];

      vptr[0 + PSP_LINE_SIZE * 2] = d[0 + GBA_LINE_SIZE];
      vptr[2 + PSP_LINE_SIZE * 2] = d[1 + GBA_LINE_SIZE];

      *++vptr = NORMAL_BLEND(d[0], d[1]);
      vptr += (PSP_LINE_SIZE - 1);

      *vptr++ = NORMAL_BLEND(d[0], d[0 + GBA_LINE_SIZE]);
      *vptr++ = NORMAL_BLEND(NORMAL_BLEND(d[0], d[0 + GBA_LINE_SIZE]), NORMAL_BLEND(d[1], d[1 + GBA_LINE_SIZE]));
      *vptr   = NORMAL_BLEND(d[1], d[1 + GBA_LINE_SIZE]);
      vptr += (PSP_LINE_SIZE - 1);

      *vptr   = NORMAL_BLEND(d[0 + GBA_LINE_SIZE], d[1 + GBA_LINE_SIZE]);
      vptr += (2 - PSP_LINE_SIZE * 2);
    }

    vptr0 += (PSP_LINE_SIZE * 3);
    d0 += (GBA_LINE_SIZE * 2);
  }
  
  cur_disp_dx = 60;
  cur_disp_dy = 16;
  cur_disp_dw = 360;
  cur_disp_dh = 240;
  apply_grid_overlay_gu();

  // Apply overlay after software rendering is complete
  render_overlay();
}


void video_resolution_large(void)
{
}

void video_resolution_small(void)
{
  set_gba_resolution();

  // Map filter option to GU value (GU_NEAREST=0, GU_LINEAR=1).
  // Sharp Bilinear: CPU does 2× pixel double; GU applies bilinear for the 320→272 step.
  // Nearest/Bilinear: pass directly to GU.
  u32 gu_filter = (option_screen_filter >= FILTER_SHARP_BILINEAR) ? GU_LINEAR : option_screen_filter;

  // Clear BOTH PSP framebuffers before returning to gameplay. Without this,
  // the framebuffer that was last displaying the game-selection menu retains
  // its content in the pillarbox area (the ~59 px left/right bars for 4:3 mode).
  // That stale content flickers through on the first 1-2 game frames because the
  // display lists' sceGuClear only catches one buffer per frame — most visible
  // with Sharp Bilinear in 4:3 mode.
  u32 f;
  for (f = 0; f < 2; f++)
  {
    sceGuStart(GU_DIRECT, display_list);
    sceGuClearColor(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);
    sceGuTexFilter(gu_filter, gu_filter);
    sceGuFinish();
    sceGuSync(0, GU_SYNC_FINISH);
    if (f == 0) flip_screen(0);
  }
}

void set_gba_resolution(void)
{
  /*FILE *debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "set_gba_resolution: option_screen_scale=%d, aspect_ratio=%d\n", 
            option_screen_scale, option_aspect_ratio);
    fclose(debug_log);
  }*/
  
  // Handle aspect ratio modes
  if (option_aspect_ratio == 1) {
    // Zoom mode: fill entire screen (480x272) - crops top/bottom
    generate_display_list(2.0); // 240*2=480, 160*2=320 (will be clipped to 272)
    update_screen = bitbilt_gu;
    return;
  }
  else if (option_aspect_ratio == 2) {
    // Stretch mode: stretch to fill entire PSP screen without cropping
    // This distorts the aspect ratio but shows all content
    generate_display_list_stretch(); // Custom stretch function
    update_screen = bitbilt_gu;
    return;
  }
  else if (option_aspect_ratio == 3) {
    // 4:3 mode: pillarboxed, no cropping, no distortion
    generate_display_list_4x3();
    update_screen = bitbilt_gu;
    return;
  }
  
  // Core provided (3:2) - use normal scaling based on scale setting
  switch (option_screen_scale)
  {
    case SCALED_NONE:
      generate_display_list(1.0);
      update_screen = bitbilt_gu;
      break;

    case SCALED_X15_GU:
      generate_display_list(1.5);
      update_screen = bitbilt_gu;
      break;

    case SCALED_X15_SW:
      // If offset is being used, force hardware scaling to support positioning
      if (option_overlay_offset_x != 0 || option_overlay_offset_y != 0) {
        generate_display_list(1.5);
        update_screen = bitbilt_gu;
      } else {
        update_screen = bitbilt_sw;
      }
      break;

    case SCALED_USER:
      generate_display_list(option_screen_mag / 100.0);
      update_screen = bitbilt_gu;
      break;
  }
}


void clear_screen(u32 color)
{
  finish_screen();

  // Used by GUI Menus
  
  // When screen is cleared, overlay needs to be re-applied
  overlay_needs_update = 1;

  // Hardware Clear - results in a blank screen in PPSSPP emulator
  //sceGuStart(GU_DIRECT, display_list);

  //sceGuClearColor(color);
  //sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);

  //sceGuFinish();
  //sceGuSync(0, GU_SYNC_FINISH);

  // Software Clear - work on PPSSPP and real PSP Hardware

  // Convert COLOR32 (8-bit RGB) to COLOR16 (5-bit RGB, 5551 format)
  u32 r8 = (color >>  0) & 0xFF;
  u32 g8 = (color >>  8) & 0xFF;
  u32 b8 = (color >> 16) & 0xFF;
  u16 color16 = ((r8 >> 3) << 0) | ((g8 >> 3) << 5) | ((b8 >> 3) << 10) | 0x8000;

  // Use UNCACHED VRAM (0x44000000) to match print_string()
  // Using cached (0x04000000) causes sync issues in PPSSPP and can mean text doesn't appear (same as Hardware Clear)
  u16 *vram_ptr = (u16 *)((u32)draw_frame | 0x44000000);

  // Write two pixels per store (u32 pair) to halve the loop iteration count
  // PSP_LINE_SIZE * PSP_SCREEN_HEIGHT = 512*272 = 139264, always even
  u32 pair = ((u32)color16 << 16) | color16;
  u32 *vp32 = (u32 *)vram_ptr;
  u32 pixel_pairs = (PSP_LINE_SIZE * PSP_SCREEN_HEIGHT) >> 1;
  for (u32 i = 0; i < pixel_pairs; i++)
  {
    vp32[i] = pair;
  }
}

void clear_texture(u16 color)
{
  u32 x, y;

  // Write two pixels per u32 store; GBA_SCREEN_WIDTH=240 is always even
  u32 pair = ((u32)color << 16) | color;
  for (y = 0; y < GBA_SCREEN_HEIGHT; y++)
  {
    u32 *row = (u32 *)(screen_texture + y * GBA_LINE_SIZE);
    for (x = 0; x < GBA_SCREEN_WIDTH / 2; x++)
      row[x] = pair;
  }
}


u16 *copy_screen(void)
{
  u32 y;
  u16 *copy;
  u16 *p_dest;

  copy = (u16 *)safe_malloc(GBA_SCREEN_SIZE);

  p_dest = copy;

  for (y = 0; y < GBA_SCREEN_HEIGHT; y++)
  {
    memcpy(p_dest, screen_texture + y * GBA_LINE_SIZE, GBA_SCREEN_WIDTH * sizeof(u16));
    p_dest += GBA_SCREEN_WIDTH;
  }

  return copy;
}

void blit_to_screen(u16 *src, u16 w, u16 h, u16 dest_x, u16 dest_y)
{
  u32 x, y;
  u16 *p_src, *p_dest, *p_dest0;

  p_src   = src;
  p_dest0 = (u16 *)psp_vram_addr(draw_frame, dest_x, dest_y);

  for (y = 0; y < h; y++)
  {
    p_dest = p_dest0;

    for (x = 0; x < w; x++, p_src++, p_dest++)
      *p_dest = *p_src;

    p_dest0 += PSP_LINE_SIZE;
  }
}


void draw_box_line(u16 x1, u16 y1, u16 x2, u16 y2, u16 color)
{
  VertexLineCol16 *vertices;

  sceGuStart(GU_DIRECT, display_list);

  sceGuDisable(GU_TEXTURE_2D);

  vertices = (VertexLineCol16 *)sceGuGetMemory(5 * sizeof(VertexLineCol16));

  if (vertices != NULL)
  {
    memset(vertices, 0, 5 * sizeof(VertexLineCol16));

    vertices[0].x = x1;
    vertices[0].y = y1;
    vertices[0].color = color;

    vertices[1].x = x2;
    vertices[1].y = y1;
    vertices[1].color = color;

    vertices[2].x = x2;
    vertices[2].y = y2 + 1;
    vertices[2].color = color;

    vertices[3].x = x1;
    vertices[3].y = y2;
    vertices[3].color = color;

    vertices[4].x = x1;
    vertices[4].y = y1;
    vertices[4].color = color;

    sceGuDrawArray(GU_LINE_STRIP, GU_COLOR_5551 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 5, NULL, vertices);
  }

  sceGuEnable(GU_TEXTURE_2D);

  sceGuFinish();
  sceGuSync(0, GU_SYNC_FINISH);
}

void draw_box_fill(u16 x1, u16 y1, u16 x2, u16 y2, u16 color)
{
  VertexLineCol16 *vertices;

  sceGuStart(GU_DIRECT, display_list);

  sceGuDisable(GU_TEXTURE_2D);

  vertices = (VertexLineCol16 *)sceGuGetMemory(4 * sizeof(VertexLineCol16));

  if (vertices != NULL)
  {
    memset(vertices, 0, 4 * sizeof(VertexLineCol16));

    vertices[0].x = x1;
    vertices[0].y = y1;
    vertices[0].color = color;

    vertices[1].x = x2 + 1;
    vertices[1].y = y1;
    vertices[1].color = color;

    vertices[2].x = x1;
    vertices[2].y = y2 + 1;
    vertices[2].color = color;

    vertices[3].x = x2 + 1;
    vertices[3].y = y2 + 1;
    vertices[3].color = color;

    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_5551 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 4, NULL, vertices);
  }

  sceGuEnable(GU_TEXTURE_2D);

  sceGuFinish();
  sceGuSync(0, GU_SYNC_FINISH);
}

void draw_box_alpha(u16 x1, u16 y1, u16 x2, u16 y2, u32 color)
{
  VertexLineCol32 *vertices;

  sceGuStart(GU_DIRECT, display_list);

  sceGuDisable(GU_TEXTURE_2D);
  sceGuEnable(GU_BLEND);

  vertices = (VertexLineCol32 *)sceGuGetMemory(4 * sizeof(VertexLineCol32));

  if (vertices != NULL)
  {
    memset(vertices, 0, 4 * sizeof(VertexLineCol32));

    vertices[0].x = x1;
    vertices[0].y = y1;
    vertices[0].color = color;

    vertices[1].x = x2 + 1;
    vertices[1].y = y1;
    vertices[1].color = color;

    vertices[2].x = x1;
    vertices[2].y = y2 + 1;
    vertices[2].color = color;

    vertices[3].x = x2 + 1;
    vertices[3].y = y2 + 1;
    vertices[3].color = color;

    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 4, NULL, vertices);
  }

  sceGuDisable(GU_BLEND);
  sceGuEnable(GU_TEXTURE_2D);

  sceGuFinish();
  sceGuSync(0, GU_SYNC_FINISH);
}

void draw_hline(u16 sx, u16 ex, u16 y, u16 color)
{
  VertexLineCol16 *vertices;

  sceGuStart(GU_DIRECT, display_list);

  sceGuDisable(GU_TEXTURE_2D);

  vertices = (VertexLineCol16 *)sceGuGetMemory(2 * sizeof(VertexLineCol16));

  if (vertices != NULL)
  {
    memset(vertices, 0, 2 * sizeof(VertexLineCol16));

    vertices[0].x = sx;
    vertices[0].y = y;
    vertices[0].color = color;

    vertices[1].x = ex + 1;
    vertices[1].y = y;
    vertices[1].color = color;

    sceGuDrawArray(GU_LINES, GU_COLOR_5551 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, vertices);
  }

  sceGuEnable(GU_TEXTURE_2D);

  sceGuFinish();
  sceGuSync(0, GU_SYNC_FINISH);
}

void draw_vline(u16 x, u16 sy, u16 ey, u16 color)
{
  VertexLineCol16 *vertices;

  sceGuStart(GU_DIRECT, display_list);

  sceGuDisable(GU_TEXTURE_2D);

  vertices = (VertexLineCol16 *)sceGuGetMemory(2 * sizeof(VertexLineCol16));

  if (vertices != NULL)
  {
    memset(vertices, 0, 2 * sizeof(VertexLineCol16));

    vertices[0].x = x;
    vertices[0].y = sy;
    vertices[0].color = color;

    vertices[1].x = x;
    vertices[1].y = ey + 1;
    vertices[1].color = color;

    sceGuDrawArray(GU_LINES, GU_COLOR_5551 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, vertices);
  }

  sceGuEnable(GU_TEXTURE_2D);

  sceGuFinish();
  sceGuSync(0, GU_SYNC_FINISH);
}


void print_string(const char *str, s16 x, u16 y, u16 fg_color, s16 bg_color)
{
  finish_screen();

  if (x < 0) x = (PSP_SCREEN_WIDTH - (strlen(str) * FONTWIDTH)) >> 1;

  mh_print(str, x, y, fg_color, bg_color, (u16 *)((u32)draw_frame | 0x44000000), PSP_LINE_SIZE);
}

void print_string_ext(const char *str, s16 x, u16 y, u16 fg_color, s16 bg_color, void *_dest_ptr, u16 pitch)
{
  if (x < 0) x = (pitch - (strlen(str) * FONTWIDTH)) >> 1;

  mh_print(str, x, y, fg_color, bg_color, _dest_ptr, pitch);
}

void print_string_gbk(const char *str, s16 x, u16 y, u16 fg_color, s16 bg_color)
{
  finish_screen();

  if (x < 0) x = (PSP_SCREEN_WIDTH - (strlen(str) * FONTWIDTH)) >> 1;

  ch_print(str, x, y, fg_color, bg_color, (u16 *)((u32)draw_frame | 0x44000000), PSP_LINE_SIZE);
}

void print_string_ext_gbk(const char *str, s16 x, u16 y, u16 fg_color, s16 bg_color, void *_dest_ptr, u16 pitch)
{
  if (x < 0) x = (pitch - (strlen(str) * FONTWIDTH)) >> 1;

  ch_print(str, x, y, fg_color, bg_color, _dest_ptr, pitch);
}


/******************************************************************************/
/* copy from njemu */
/******************************************************************************/

/******************************************************************************
  ���C���{�����[���\��
******************************************************************************/

static void load_volume_icon(int devkit_version)
{
  if (devkit_version >= 0x03050210)
  {
    u32 x, y, alpha;
    u16 *dst, *tex_volicon;

    tex_volicon = screen_texture + (GBA_LINE_SIZE * VOLICON_OFFSET);

    dst = tex_volicon + SPEEKER_X;
    for (y = 0; y < 32; y++)
    {
      for (x = 0; x < 32; x++)
      {
        if ((x & 1) != 0)
          alpha = icon_speeker[y][(x >> 1)] >> 4;
        else
          alpha = icon_speeker[y][(x >> 1)] & 0x0f;

        dst[x] = (alpha << 12) | 0x0fff;
      }
      dst += GBA_LINE_SIZE;
    }

    dst = tex_volicon + SPEEKER_SHADOW_X;
    for (y = 0; y < 32; y++)
    {
      for (x = 0; x < 32; x++)
      {
        if ((x & 1) != 0)
          alpha = icon_speeker_shadow[y][(x >> 1)] >> 4;
        else
          alpha = icon_speeker_shadow[y][(x >> 1)] & 0x0f;

        dst[x] = alpha << 12;
      }
      dst += GBA_LINE_SIZE;
    }

    dst = tex_volicon + VOLUME_BAR_X;
    for (y = 0; y < 32; y++)
    {
      for (x = 0; x < 12; x++)
      {
        if ((x & 1) != 0)
          alpha = icon_bar[y][(x >> 1)] >> 4;
        else
          alpha = icon_bar[y][(x >> 1)] & 0x0f;

        dst[x] = (alpha << 12) | 0x0fff;
      }
      dst += GBA_LINE_SIZE;
    }

    dst = tex_volicon + VOLUME_BAR_SHADOW_X;
    for (y = 0; y < 32; y++)
    {
      for (x = 0; x < 12; x++)
      {
        if ((x & 1) != 0)
          alpha = icon_bar_shadow[y][(x >> 1)] >> 4;
        else
          alpha = icon_bar_shadow[y][(x >> 1)] & 0x0f;

        dst[x] = alpha << 12;
      }
      dst += GBA_LINE_SIZE;
    }

    dst = tex_volicon + VOLUME_DOT_X;
    for (y = 0; y < 32; y++)
    {
      for (x = 0; x < 12; x++)
      {
        if ((x & 1) != 0)
          alpha = icon_dot[y][(x >> 1)] >> 4;
        else
          alpha = icon_dot[y][(x >> 1)] & 0x0f;

        dst[x] = (alpha << 12) | 0x0fff;
      }
      dst += GBA_LINE_SIZE;
    }

    dst = tex_volicon + VOLUME_DOT_SHADOW_X;
    for (y = 0; y < 32; y++)
    {
      for (x = 0; x < 12; x++)
      {
        if ((x & 1) != 0)
          alpha = icon_dot_shadow[y][(x >> 1)] >> 4;
        else
          alpha = icon_dot_shadow[y][(x >> 1)] & 0x0f;

        dst[x] = alpha << 12;
      }
      dst += GBA_LINE_SIZE;
    }
  }
}

/*------------------------------------------------------
  �{�����[����`�� (CFW 3.52�ȍ~�̃��[�U�[���[�h�̂�)
------------------------------------------------------*/

static void draw_volume(int volume)
{
  Vertex *vertices, *vertices_tmp;

  // Drain CPU write buffer for the 32-row volume icon written to screen_texture.
  // (VRAM is uncached so D-cache writeback is a no-op, but the SYNC inside
  //  this call ensures the writes are committed before the GE reads the texture.)
  sceKernelDcacheWritebackRange(screen_texture + GBA_LINE_SIZE * VOLICON_OFFSET,
    32 * GBA_LINE_SIZE * sizeof(u16));

  sceGuStart(GU_DIRECT, display_list);

  sceGuEnable(GU_BLEND);
  sceGuTexMode(GU_PSM_4444, 0, 0, GU_FALSE);

  vertices = (Vertex *)sceGuGetMemory(2 * 31 * 2 * sizeof(Vertex));

  if (vertices != NULL)
  {
    int i, x;

    memset(vertices, 0, 2 * 31 * 2 * sizeof(Vertex));
    vertices_tmp = vertices;

    x = 24;

    vertices_tmp[0].u = SPEEKER_SHADOW_X;
    vertices_tmp[0].v = 0 + VOLICON_OFFSET;
    vertices_tmp[0].x = 3 + x;
    vertices_tmp[0].y = 3 + 230;

    vertices_tmp[1].u = SPEEKER_SHADOW_X + 32;
    vertices_tmp[1].v = 32 + VOLICON_OFFSET;
    vertices_tmp[1].x = 3 + x + 32;
    vertices_tmp[1].y = 3 + 230 + 32;

    vertices_tmp += 2;

    vertices_tmp[0].u = SPEEKER_X;
    vertices_tmp[0].v = 0 + VOLICON_OFFSET;
    vertices_tmp[0].x = x;
    vertices_tmp[0].y = 230;

    vertices_tmp[1].u = SPEEKER_X + 32;
    vertices_tmp[1].v = 32 + VOLICON_OFFSET;
    vertices_tmp[1].x = x + 32;
    vertices_tmp[1].y = 230 + 32;

    vertices_tmp += 2;

    x = 64;

    for (i = 0; i < volume; i++)
    {
      vertices_tmp[0].u = VOLUME_BAR_SHADOW_X;
      vertices_tmp[0].v = 0 + VOLICON_OFFSET;
      vertices_tmp[0].x = 3 + x;
      vertices_tmp[0].y = 3 + 230;

      vertices_tmp[1].u = VOLUME_BAR_SHADOW_X + 12;
      vertices_tmp[1].v = 32 + VOLICON_OFFSET;
      vertices_tmp[1].x = 3 + x + 12;
      vertices_tmp[1].y = 3 + 230 + 32;

      vertices_tmp += 2;

      vertices_tmp[0].u = VOLUME_BAR_X;
      vertices_tmp[0].v = 0 + VOLICON_OFFSET;
      vertices_tmp[0].x = x;
      vertices_tmp[0].y = 230;

      vertices_tmp[1].u = VOLUME_BAR_X + 12;
      vertices_tmp[1].v = 32 + VOLICON_OFFSET;
      vertices_tmp[1].x = x + 12;
      vertices_tmp[1].y = 230 + 32;

      vertices_tmp += 2;

      x += 12;
    }

    for (; i < 30; i++)
    {
      vertices_tmp[0].u = VOLUME_DOT_SHADOW_X;
      vertices_tmp[0].v = 0 + VOLICON_OFFSET;
      vertices_tmp[0].x = 3 + x;
      vertices_tmp[0].y = 3 + 230;

      vertices_tmp[1].u = VOLUME_DOT_SHADOW_X + 12;
      vertices_tmp[1].v = 32 + VOLICON_OFFSET;
      vertices_tmp[1].x = 3 + x + 12;
      vertices_tmp[1].y = 3 + 230 + 32;

      vertices_tmp += 2;

      vertices_tmp[0].u = VOLUME_DOT_X;
      vertices_tmp[0].v = 0 + VOLICON_OFFSET;
      vertices_tmp[0].x = x;
      vertices_tmp[0].y = 230;

      vertices_tmp[1].u = VOLUME_DOT_X + 12;
      vertices_tmp[1].v = 32 + VOLICON_OFFSET;
      vertices_tmp[1].x = x + 12;
      vertices_tmp[1].y = 230 + 32;

      vertices_tmp += 2;

      x += 12;
    }

    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2 * 31 * 2, 0, vertices);
  }

  sceGuDisable(GU_BLEND);
  sceGuTexMode(GU_PSM_5551, 0, 0, GU_FALSE);

  sceGuFinish();
  sceGuSync(0, GU_SYNC_FINISH);
}

/*------------------------------------------------------
  ���C���{�����[���\��
------------------------------------------------------*/

int draw_volume_status(int draw)
{
  static u64 disp_end = 0;
  int volume = kuImposeGetParam(PSP_IMPOSE_MAIN_VOLUME);

  if ((volume < 0) || (volume > 30))
    return 0;

  if (get_pad_input(PSP_CTRL_VOLUP | PSP_CTRL_VOLDOWN | PSP_CTRL_NOTE) != 0)
  {
    disp_end = ticker() + (2 * 1000 * 1000);
    draw = 1;
  }

  if (disp_end != 0)
  {
    if (ticker() < disp_end)
    {
      if (draw != 0)
        draw_volume(volume);
    }
    else
    {
      disp_end = 0;
    }
  }

  return 0;
}

int draw_volume_status_null(int draw)
{
  return 0;
}


#define VIDEO_SAVESTATE_BODY(type)                                            \
  FILE_##type##_ARRAY(savestate_file, affine_reference_x);                    \
  FILE_##type##_ARRAY(savestate_file, affine_reference_y);                    \

void video_read_savestate(SceUID savestate_file)
{
  VIDEO_SAVESTATE_BODY(READ);
}

void video_write_mem_savestate(SceUID savestate_file)
{
  VIDEO_SAVESTATE_BODY(WRITE_MEM);
}

// Overlay system implementation - Full PSP resolution
#define OVERLAY_WIDTH 480
#define OVERLAY_HEIGHT 272
#define OVERLAY_SIZE (OVERLAY_WIDTH * OVERLAY_HEIGHT)

// Overlay buffer - dynamically allocated to save memory when not in use
static u16 *overlay_buffer = NULL;
int overlay_loaded = 0;  // Made non-static for memory.c access
static u32 overlay_enabled = 0;
static int overlay_first_render = 1;
int overlay_needs_update = 0;  // Flag to track when overlay needs re-rendering

// Dynamic overlay system with RLE compression
static int total_opaque_pixels_in_cache = 0;  // Track pixels actually in cache

// RLE-compressed overlay cache for continuous runs
typedef struct {
  u32 framebuffer_offset;  // Starting position
  u16 pixel_color;         // Color to write
  u16 run_length;          // Number of consecutive pixels (1 for single pixel)
} overlay_rle_entry;

static overlay_rle_entry *overlay_rle_cache = NULL;
static int num_rle_entries = 0;
static int max_rle_entries = 0;

// Quality degradation settings
typedef enum {
  OVERLAY_QUALITY_FULL = 0,     // Render every pixel
  OVERLAY_QUALITY_HALF = 1,     // Skip every other pixel  
  OVERLAY_QUALITY_QUARTER = 2,  // Skip 3 of 4 pixels
} overlay_quality_mode;

static overlay_quality_mode current_quality = OVERLAY_QUALITY_FULL;
static int total_overlay_pixels = 0;  // Total opaque pixels in overlay

// Performance thresholds
#define OPTIMAL_PIXEL_LIMIT 20000   // Full quality up to this
#define HALF_QUALITY_LIMIT  40000   // Half quality up to this
#define MAX_CACHE_ENTRIES   20000   // Maximum RLE entries (much smaller with proper RLE)

static int cache_valid = 0;

// Function declaration
static void build_overlay_cache(void);

// Load overlay from file (simple raw binary format for now)
void load_overlay(const char *filename) 
{
  SceUID fd;
  char filepath[MAX_PATH];
  
  
  // Clear overlay first
  clear_overlay();
  
  /*debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "load_overlay: filename='%s'\n", filename ? filename : "NULL");
    fclose(debug_log);
  }*/
  
  if (!filename || strcmp(filename, "None") == 0) {
    return;
  }
  
  // Build full path to overlay file
  sprintf(filepath, "%s%s.ovl", dir_overlay, filename);
  
  /*debug_log = fopen("toadgba_debug.log", "a");
  if (debug_log) {
    fprintf(debug_log, "load_overlay: trying path='%s'\n", filepath);
    fclose(debug_log);
  }*/
  
  // Allocate overlay buffer if not already allocated
  if (overlay_buffer == NULL) {
    overlay_buffer = (u16*)safe_malloc(OVERLAY_SIZE * sizeof(u16));
    if (overlay_buffer == NULL) {
      /*debug_log = fopen("toadgba_debug.log", "a");
      if (debug_log) {
        fprintf(debug_log, "load_overlay: Failed to allocate overlay buffer\n");
        fclose(debug_log);
      }*/
      return;
    }
  }
  
  // Don't allocate cache arrays here - will be done dynamically after counting pixels

  // Try to open overlay file (using .ovl extension for raw overlay data)
  fd = sceIoOpen(filepath, PSP_O_RDONLY, 0777);
  if (fd >= 0) {
    // Read overlay data (480x272 pixels, 2 bytes per pixel = 261,120 bytes)
    int bytes_read = sceIoRead(fd, overlay_buffer, OVERLAY_SIZE * 2);
    sceIoClose(fd);
    
    overlay_loaded = 1;
    overlay_first_render = 1; // Reset first render flag for new overlay
    overlay_needs_update = 1; // Mark that overlay needs to be rendered
    
    /*debug_log = fopen("toadgba_debug.log", "a");
    if (debug_log) {
      fprintf(debug_log, "load_overlay: Set overlay_loaded=1, overlay_needs_update=1, overlay_first_render=1\n");
      fclose(debug_log);
    }*/
    
    
    // Build ultra-fast overlay cache
    build_overlay_cache();
    
    /*debug_log = fopen("toadgba_debug.log", "a");
    if (debug_log) {
      fprintf(debug_log, "load_overlay: SUCCESS! Read %d bytes, overlay_loaded=%d, opaque=%d\n", 
              bytes_read, overlay_loaded, total_opaque_pixels_in_cache);
      fclose(debug_log);
    }*/
  } else {
    // Try PNG format (would need proper PNG loading implementation)
    sprintf(filepath, "%s%s.png", dir_overlay, filename);
    // For now, PNG loading is not implemented
    overlay_loaded = 0;
    
    /*debug_log = fopen("toadgba_debug.log", "a");
    if (debug_log) {
      fprintf(debug_log, "load_overlay: FAILED to open file\n");
      fclose(debug_log);
    }*/
  }
}

// Clear overlay buffer - don't touch framebuffers unless necessary
void clear_overlay(void) 
{
  // Clear overlay buffer state
  overlay_loaded = 0;
  total_opaque_pixels_in_cache = 0; // Reset opaque pixel count
  overlay_needs_update = 0; // Reset update flag
  cache_valid = 0; // Invalidate cache
  
  // Don't clear framebuffers here - let the game re-render naturally
  // The overlay system will just stop applying new overlay pixels
}

// Free overlay memory when not needed
void free_overlay_memory(void) 
{
  if (overlay_buffer != NULL) {
    free(overlay_buffer);
    overlay_buffer = NULL;
  }
  if (overlay_rle_cache != NULL) {
    free(overlay_rle_cache);
    overlay_rle_cache = NULL;
  }
  overlay_loaded = 0;
  num_rle_entries = 0;
  total_overlay_pixels = 0;
  total_opaque_pixels_in_cache = 0;
  current_quality = OVERLAY_QUALITY_FULL;
  cache_valid = 0;
  
}

// Temporarily free overlay memory for save/load operations
static char *temp_overlay_filename = NULL;
void pause_overlay_for_saveload(void) {
  if (!overlay_loaded) return;
  
  // Remember which overlay was loaded so we can restore it
  if (temp_overlay_filename) {
    free(temp_overlay_filename);
    temp_overlay_filename = NULL;
  }
  
  if (option_overlay_selected < 10) { // Assuming max 10 overlays
    temp_overlay_filename = (char*)malloc(64);
    if (temp_overlay_filename) {
      strcpy(temp_overlay_filename, overlay_names[option_overlay_selected]);
    }
  }
  
  // Free all overlay memory
  free_overlay_memory();
}

// Restore overlay after save/load operations
void resume_overlay_after_saveload(void) {
  if (temp_overlay_filename && strlen(temp_overlay_filename) > 0) {
    // Reload the overlay that was previously active
    load_overlay(temp_overlay_filename);
    
    // Clean up temp storage
    free(temp_overlay_filename);
    temp_overlay_filename = NULL;
  }
}

// Force a complete framebuffer refresh - only used when changing positions
void force_screen_refresh(void) 
{
  // Clear both framebuffers to black - the game will redraw everything
  u16 *frame0 = (u16 *)psp_vram_addr((void *)0, 0, 0);
  u16 *frame1 = (u16 *)psp_vram_addr((void *)PSP_FRAME_SIZE, 0, 0);
  
  for (int y = 0; y < PSP_SCREEN_HEIGHT; y++) {
    memset(frame0 + y * PSP_LINE_SIZE, 0, PSP_SCREEN_WIDTH * sizeof(u16));
    memset(frame1 + y * PSP_LINE_SIZE, 0, PSP_SCREEN_WIDTH * sizeof(u16));
  }
}

// Build overlay cache with RLE compression and dynamic allocation
void build_overlay_cache(void) {
  int x, y;
  
  
  // Clear cache
  cache_valid = 0;
  num_rle_entries = 0;
  total_overlay_pixels = 0;
  
  if (!overlay_loaded) {
    return;
  }
  
  // First pass: Count total opaque pixels to determine quality mode
  for (y = 0; y < OVERLAY_HEIGHT && y < PSP_SCREEN_HEIGHT; y++) {
    for (x = 0; x < OVERLAY_WIDTH && x < PSP_SCREEN_WIDTH; x++) {
      u16 pixel = overlay_buffer[y * OVERLAY_WIDTH + x];
      if (pixel & 0x8000) {
        total_overlay_pixels++;
      }
    }
  }
  
  // Determine quality mode based on pixel count
  
  // Force full quality for now - quality degradation causes visual artifacts
  current_quality = OVERLAY_QUALITY_FULL;
  
  // Calculate needed cache size based on quality
  int pixels_to_render = total_overlay_pixels;
  if (current_quality == OVERLAY_QUALITY_HALF) {
    pixels_to_render = (total_overlay_pixels + 1) / 2;
  } else if (current_quality == OVERLAY_QUALITY_QUARTER) {
    pixels_to_render = (total_overlay_pixels + 3) / 4;
  }
  
  // Free old cache if it exists
  if (overlay_rle_cache != NULL) {
    free(overlay_rle_cache);
    overlay_rle_cache = NULL;
  }
  
  // Allocate RLE cache dynamically (estimate max entries as pixels/2 for safety)
  max_rle_entries = (pixels_to_render > MAX_CACHE_ENTRIES) ? MAX_CACHE_ENTRIES : pixels_to_render;
  overlay_rle_cache = (overlay_rle_entry*)safe_malloc(max_rle_entries * sizeof(overlay_rle_entry));
  
  if (overlay_rle_cache == NULL) {
    return;
  }
  
  // Second pass: Build RLE-compressed cache  
  int skip_counter = 0;
  int skip_interval = (current_quality == OVERLAY_QUALITY_HALF) ? 2 : 
                      (current_quality == OVERLAY_QUALITY_QUARTER) ? 4 : 1;
  
  for (y = 0; y < OVERLAY_HEIGHT && y < PSP_SCREEN_HEIGHT; y++) {
    int x = 0;
    while (x < OVERLAY_WIDTH && x < PSP_SCREEN_WIDTH) {
      u16 pixel = overlay_buffer[y * OVERLAY_WIDTH + x];
      
      if (pixel & 0x8000) {
        // Apply quality degradation
        if (skip_interval > 1) {
          skip_counter++;
          if ((skip_counter % skip_interval) != 1) {
            x++;
            continue; // Skip this pixel based on quality mode
          }
        }
        
        if (num_rle_entries >= max_rle_entries) break;
        
        u32 start_offset = (y * PSP_LINE_SIZE) + x;
        u16 run_color = pixel;
        int run_length = 1;
        
        // Look for consecutive pixels of same color on this row
        int next_x = x + 1;
        while (next_x < OVERLAY_WIDTH && next_x < PSP_SCREEN_WIDTH) {
          u16 next_pixel = overlay_buffer[y * OVERLAY_WIDTH + next_x];
          if ((next_pixel & 0x8000) && next_pixel == run_color) {
            // Apply quality degradation to consecutive pixels too
            if (skip_interval > 1) {
              skip_counter++;
              if ((skip_counter % skip_interval) != 1) {
                next_x++;
                continue;
              }
            }
            run_length++;
            next_x++;
          } else {
            break;
          }
        }
        
        // Store RLE entry
        overlay_rle_cache[num_rle_entries].framebuffer_offset = start_offset;
        overlay_rle_cache[num_rle_entries].pixel_color = run_color;
        overlay_rle_cache[num_rle_entries].run_length = run_length;
        
        num_rle_entries++;
        x = next_x; // Skip to end of run
      } else {
        x++; // Move to next pixel
      }
    }
    
    if (num_rle_entries >= max_rle_entries) break;
  }
  
  cache_valid = 1;
  
  // Free the original overlay buffer to save memory (we only need the RLE cache now)
  if (overlay_buffer != NULL) {
    free(overlay_buffer);
    overlay_buffer = NULL;
  }
  
  // Report quality mode if degraded
  if (current_quality != OVERLAY_QUALITY_FULL) {
    char msg[80];
    sprintf(msg, "Overlay: %d pixels, using %s quality", 
            total_overlay_pixels,
            current_quality == OVERLAY_QUALITY_HALF ? "50%" : "25%");
    error_msg(msg, 0);
  }
}

void apply_overlay_borders(void) 
{  
  if (!option_overlay_enabled || !overlay_loaded || !cache_valid) return;
  if (overlay_rle_cache == NULL || num_rle_entries == 0) return;
  
  // Get both framebuffers
  u16 *fb0 = (u16 *)0x04000000;
  u16 *fb1 = (u16 *)0x04044000;
  
  u32 max_offset = PSP_LINE_SIZE * PSP_SCREEN_HEIGHT;
  
  // Ultra-optimized: Process RLE cache with minimal overhead
  overlay_rle_entry *cache = overlay_rle_cache;
  for (int i = 0; i < num_rle_entries; i++) {
    u32 start_offset = cache[i].framebuffer_offset;
    u16 color = cache[i].pixel_color;
    u16 run_length = cache[i].run_length;
    
    // Quick bounds check
    if (start_offset >= max_offset) continue;
    
    // Optimized run writing with pointer arithmetic
    u16 *fb0_ptr = &fb0[start_offset];
    u16 *fb1_ptr = &fb1[start_offset];
    
    // Use memset-style approach for longer runs
    if (run_length >= 16) {
      // Bounds clamp
      if (start_offset + run_length > max_offset) {
        run_length = max_offset - start_offset;
      }
      
      // Fill in chunks of 16 for maximum efficiency
      int chunks = run_length / 16;
      int remainder = run_length % 16;
      
      for (int c = 0; c < chunks; c++) {
        int base = c * 16;
        // Unroll 16 writes
        fb0_ptr[base] = fb0_ptr[base+1] = fb0_ptr[base+2] = fb0_ptr[base+3] = color;
        fb0_ptr[base+4] = fb0_ptr[base+5] = fb0_ptr[base+6] = fb0_ptr[base+7] = color;
        fb0_ptr[base+8] = fb0_ptr[base+9] = fb0_ptr[base+10] = fb0_ptr[base+11] = color;
        fb0_ptr[base+12] = fb0_ptr[base+13] = fb0_ptr[base+14] = fb0_ptr[base+15] = color;
        
        fb1_ptr[base] = fb1_ptr[base+1] = fb1_ptr[base+2] = fb1_ptr[base+3] = color;
        fb1_ptr[base+4] = fb1_ptr[base+5] = fb1_ptr[base+6] = fb1_ptr[base+7] = color;
        fb1_ptr[base+8] = fb1_ptr[base+9] = fb1_ptr[base+10] = fb1_ptr[base+11] = color;
        fb1_ptr[base+12] = fb1_ptr[base+13] = fb1_ptr[base+14] = fb1_ptr[base+15] = color;
      }
      
      // Handle remainder
      int base = chunks * 16;
      for (int j = 0; j < remainder; j++) {
        fb0_ptr[base + j] = color;
        fb1_ptr[base + j] = color;
      }
    } else {
      // Small runs - direct assignment with bounds check
      u16 safe_length = (start_offset + run_length > max_offset) ? 
                        max_offset - start_offset : run_length;
      for (int j = 0; j < safe_length; j++) {
        fb0_ptr[j] = color;
        fb1_ptr[j] = color;
      }
    }
  }
  
}

void render_overlay(void) 
{
  // Apply borders every frame AFTER game content renders
  // This ensures borders persist even if game overwrites framebuffer areas
  if (option_overlay_enabled && overlay_loaded && cache_valid) {
    apply_overlay_borders();
  }
}


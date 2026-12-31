/* ToadGBA - covers of the games
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 */

#include "common.h"
#include "cover.h"

// The image is read line by line and reduced on the way, so its size does not matter for
// the memory: two lines, the sums of one line of the screen, and what zlib needs.

#define PNG_MAX_SIZE     2048
#define PNG_FILE_BUFFER  (32 * 1024)

typedef struct
{
  SceUID file;
  u32 width;
  u32 height;
  u32 color_type;
  u32 bytes_per_pixel;
  u32 chunk_left;         // bytes of the IDAT that is being read
  u8 palette[256][4];
  u8 buffer[PNG_FILE_BUFFER];
} PngReader;

static u32 read_u32(const u8 *data)
{
  return ((u32)data[0] << 24) | ((u32)data[1] << 16) | ((u32)data[2] << 8) | (u32)data[3];
}

// Go to the first IDAT, reading what is before it. Returns 0 if the image is not valid.

static u32 read_png_header(PngReader *png)
{
  static const u8 signature[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
  static const u8 channels[7] = { 1, 0, 3, 1, 2, 0, 4 };
  u8 data[13];
  u32 i;

  if ((sceIoRead(png->file, data, 8) != 8) || (memcmp(data, signature, 8) != 0))
    return 0;

  for (;;)
  {
    u32 length;
    u8 type[4];

    if (sceIoRead(png->file, data, 8) != 8)
      return 0;

    length = read_u32(data);
    memcpy(type, data + 4, 4);

    if (length > 0x7FFFFFFF)
      return 0;

    if (memcmp(type, "IHDR", 4) == 0)
    {
      if ((length != 13) || (sceIoRead(png->file, data, 13) != 13))
        return 0;

      png->width = read_u32(data);
      png->height = read_u32(data + 4);
      png->color_type = data[9];

      // 8 bits and not interlaced, as almost all of them
      if ((png->width == 0) || (png->width > PNG_MAX_SIZE) || (png->height == 0) || (png->height > PNG_MAX_SIZE) ||
          (data[8] != 8) || (png->color_type > 6) || (channels[png->color_type] == 0) || (data[12] != 0))
        return 0;

      png->bytes_per_pixel = channels[png->color_type];
    }
    else if (png->bytes_per_pixel == 0)
    {
      return 0;
    }
    else if (memcmp(type, "PLTE", 4) == 0)
    {
      if ((length > 768) || (sceIoRead(png->file, png->buffer, length) != (int)length))
        return 0;

      for (i = 0; i < (length / 3); i++)
        memcpy(png->palette[i], png->buffer + (i * 3), 3);
    }
    else if (memcmp(type, "tRNS", 4) == 0)
    {
      if ((length > 256) || (sceIoRead(png->file, png->buffer, length) != (int)length))
        return 0;

      for (i = 0; (i < length) && (png->color_type == 3); i++)
        png->palette[i][3] = png->buffer[i];
    }
    else if (memcmp(type, "IDAT", 4) == 0)
    {
      png->chunk_left = length;
      return 1;
    }
    else if (memcmp(type, "IEND", 4) == 0)
    {
      return 0;
    }
    else
    {
      sceIoLseek32(png->file, length, PSP_SEEK_CUR);
    }

    // The checksum
    sceIoLseek32(png->file, 4, PSP_SEEK_CUR);
  }
}

// More compressed data. The IDATs are a single stream. Returns 0 at the end.

static u32 read_png_data(PngReader *png)
{
  u8 data[12];
  u32 length;
  int bytes;

  while (png->chunk_left == 0)
  {
    if ((sceIoRead(png->file, data, 12) != 12) || (memcmp(data + 8, "IDAT", 4) != 0))
      return 0;

    png->chunk_left = read_u32(data + 4);
  }

  length = (png->chunk_left < PNG_FILE_BUFFER) ? png->chunk_left : PNG_FILE_BUFFER;
  bytes = sceIoRead(png->file, png->buffer, length);

  if (bytes <= 0)
    return 0;

  png->chunk_left -= bytes;
  return bytes;
}

static u32 unfilter_line(u8 *line, const u8 *last_line, u32 filter, u32 length, u32 step)
{
  u32 i;

  switch (filter)
  {
    case 0:
      break;

    case 1:
      for (i = step; i < length; i++)
        line[i] += line[i - step];
      break;

    case 2:
      for (i = 0; i < length; i++)
        line[i] += last_line[i];
      break;

    case 3:
      for (i = 0; i < length; i++)
        line[i] += (((i >= step) ? line[i - step] : 0) + last_line[i]) >> 1;
      break;

    case 4:
      for (i = 0; i < length; i++)
      {
        const s32 left    = (i >= step) ? line[i - step] : 0;
        const s32 up      = last_line[i];
        const s32 up_left = (i >= step) ? last_line[i - step] : 0;
        const s32 to_left    = abs(up - up_left);
        const s32 to_up      = abs(left - up_left);
        const s32 to_up_left = abs(left + up - (2 * up_left));

        line[i] += ((to_left <= to_up) && (to_left <= to_up_left)) ? left : ((to_up <= to_up_left) ? up : up_left);
      }
      break;

    default:
      return 0;
  }

  return 1;
}

// Add a line of the image to the sums. The transparent part shows the background.

static void add_png_line(const PngReader *png, const u8 *line, u32 (*sum)[4], u32 width, const u32 *background)
{
  u32 x, i;

  for (x = 0; x < png->width; x++, line += png->bytes_per_pixel)
  {
    u32 *pixel = sum[(x * width) / png->width];
    u32 color[3];
    u32 alpha = 255;

    switch (png->color_type)
    {
      case 0:
      case 4:
        color[0] = color[1] = color[2] = line[0];
        if (png->color_type == 4)
          alpha = line[1];
        break;

      case 3:
        for (i = 0; i < 3; i++)
          color[i] = png->palette[line[0]][i];
        alpha = png->palette[line[0]][3];
        break;

      default:
        for (i = 0; i < 3; i++)
          color[i] = line[i];
        if (png->color_type == 6)
          alpha = line[3];
        break;
    }

    if (alpha == 255)
    {
      for (i = 0; i < 3; i++)
        pixel[i] += color[i];
    }
    else
    {
      for (i = 0; i < 3; i++)
        pixel[i] += ((color[i] * alpha) + (background[i] * (255 - alpha))) / 255;
    }

    pixel[3]++;
  }
}

static u32 read_png_image(PngReader *png, z_stream *stream, u8 *line, u8 *last_line, u32 (*sum)[4], u16 *screen, u16 background, u32 (*must_stop)(void))
{
  const u32 length = png->width * png->bytes_per_pixel;
  const u32 back[3] = { COL15_GET_R8(background), COL15_GET_G8(background), COL15_GET_B8(background) };
  u32 width = GBA_SCREEN_WIDTH;
  u32 height = (png->height * GBA_SCREEN_WIDTH) / png->width;
  u32 line_done = 0;
  u32 x, y;

  if (height > GBA_SCREEN_HEIGHT)
  {
    height = GBA_SCREEN_HEIGHT;
    width = (png->width * GBA_SCREEN_HEIGHT) / png->height;
  }

  // Small images are not enlarged
  if ((width > png->width) || (height > png->height))
  {
    width = png->width;
    height = png->height;
  }

  if ((width == 0) || (height == 0))
    return 0;

  for (x = 0; x < (GBA_SCREEN_WIDTH * GBA_SCREEN_HEIGHT); x++)
    screen[x] = background;

  screen += (((GBA_SCREEN_HEIGHT - height) / 2) * GBA_SCREEN_WIDTH) + ((GBA_SCREEN_WIDTH - width) / 2);

  for (y = 0; y < png->height; y++)
  {
    u8 *swap;

    if ((must_stop != NULL) && (must_stop() != 0))
      return COVER_STOPPED;

    // The type of filter and the pixels
    stream->next_out = line;
    stream->avail_out = length + 1;

    while (stream->avail_out != 0)
    {
      int result;

      if (stream->avail_in == 0)
      {
        stream->next_in = png->buffer;
        stream->avail_in = read_png_data(png);

        if (stream->avail_in == 0)
          return 0;
      }

      result = inflate(stream, Z_NO_FLUSH);

      if ((result != Z_OK) && !((result == Z_STREAM_END) && (stream->avail_out == 0)))
        return 0;
    }

    if (unfilter_line(line + 1, last_line + 1, line[0], length, png->bytes_per_pixel) == 0)
      return 0;

    add_png_line(png, line + 1, sum, width, back);

    // The next line of the image goes to another one of the screen
    if ((((y + 1) * height) / png->height) != line_done)
    {
      for (x = 0; x < width; x++)
      {
        const u32 pixels = sum[x][3];

        screen[x] = COLOR15((sum[x][0] / pixels) >> 3, (sum[x][1] / pixels) >> 3, (sum[x][2] / pixels) >> 3);
      }

      memset(sum, 0, GBA_SCREEN_WIDTH * sizeof(sum[0]));
      screen += GBA_SCREEN_WIDTH;
      line_done++;
    }

    swap = last_line;
    last_line = line;
    line = swap;
  }

  return 1;
}

u32 load_png_image(const char *path, u16 *screen, u16 background, u32 (*must_stop)(void))
{
  PngReader *png;
  u32 is_loaded = 0;
  SceUID file;

  file = sceIoOpen(path, PSP_O_RDONLY, 0777);

  if (file < 0)
    return 0;

  png = (PngReader *)calloc(1, sizeof(PngReader));

  if (png != NULL)
  {
    png->file = file;
    memset(png->palette, 255, sizeof(png->palette));

    if (read_png_header(png) != 0)
    {
      const u32 length = (png->width * png->bytes_per_pixel) + 1;
      u8 *lines = (u8 *)calloc(2, length);
      u32 (*sum)[4] = (u32 (*)[4])calloc(GBA_SCREEN_WIDTH, sizeof(sum[0]));
      z_stream stream;

      memset(&stream, 0, sizeof(stream));

      if ((lines != NULL) && (sum != NULL) && (inflateInit(&stream) == Z_OK))
      {
        is_loaded = read_png_image(png, &stream, lines, lines + length, sum, screen, background, must_stop);
        inflateEnd(&stream);
      }

      free(sum);
      free(lines);
    }

    free(png);
  }

  sceIoClose(file);
  return is_loaded;
}

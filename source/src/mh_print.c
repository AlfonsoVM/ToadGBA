/*****************************************************************************
 * 全角文字列表示ライブラリ     mediumgauge
 *****************************************************************************/

#include "common.h"

#include "shinonomefont.c"

/*****************************************************************************
* prots
*****************************************************************************/
static void draw_char(s32 chr, u16 x, u16 y, u16 col, s16 bg_col, u16 *base_vram, u16 bufferwidth);

static s32 idx_hankaku(u8 ch);
static s32 idx_zenkaku(u8 hi, u8 lo);

static u8 iskanji_hi(u8 c);
static u8 iskanji_lo(u8 c);

/*****************************************************************************
* 文字をVRAMに転送
*****************************************************************************/
static void draw_char(s32 chr, u16 x, u16 y, u16 col, s16 bg_col, u16 *base_vram, u16 bufferwidth)
{
  u32 dx, dy;
  u16 *vptr0, *vptr;
  u8 bit, bitcnt;

  bitcnt = 0;
  bit = 0;
  chr *= 9;

  vptr0 = base_vram + (x + (y * bufferwidth));

  for (dy = 0 ; dy < FONTHEIGHT ; dy++)
  {
    vptr = vptr0;

    for (dx = 0 ; dx < FONTWIDTH ; dx++)
    {
      bitcnt >>= 1;

      if (bitcnt == 0)
      {
        bit = shinonomefont[chr++];
        bitcnt = 0x80;
      }

      if ((bit & bitcnt) != 0)
      {
        *vptr = col;
      }
      else if (bg_col >= 0)
      {
        *vptr = bg_col;
      }

      vptr++;
    }

    vptr0 += bufferwidth;
  }
}

/*****************************************************************************
* The letters of Spanish, in UTF-8: a letter of the font and its mark
*****************************************************************************/
#define MARK_ACUTE     1
#define MARK_TILDE     2
#define MARK_DIAERESIS 3
#define MARK_TURNED    4  // the character upside down

static const struct { u8 lead; u8 code; char base; u8 mark; } latin_letter[] =
{
  { 0xC3, 0xA1, 'a', MARK_ACUTE }, { 0xC3, 0xA9, 'e', MARK_ACUTE }, { 0xC3, 0xAD, 'i', MARK_ACUTE },
  { 0xC3, 0xB3, 'o', MARK_ACUTE }, { 0xC3, 0xBA, 'u', MARK_ACUTE }, { 0xC3, 0xB1, 'n', MARK_TILDE },
  { 0xC3, 0xBC, 'u', MARK_DIAERESIS }, { 0xC3, 0x81, 'A', MARK_ACUTE }, { 0xC3, 0x89, 'E', MARK_ACUTE },
  { 0xC3, 0x8D, 'I', MARK_ACUTE }, { 0xC3, 0x93, 'O', MARK_ACUTE }, { 0xC3, 0x9A, 'U', MARK_ACUTE },
  { 0xC3, 0x91, 'N', MARK_TILDE }, { 0xC2, 0xBF, '?', MARK_TURNED }, { 0xC2, 0xA1, '!', MARK_TURNED }
};

static s32 find_latin_letter(u8 lead, u8 code)
{
  u32 i;

  if ((lead == 0xC2) || (lead == 0xC3))
  {
    for (i = 0; i < (sizeof(latin_letter) / sizeof(latin_letter[0])); i++)
    {
      if ((latin_letter[i].lead == lead) && (latin_letter[i].code == code))
        return i;
    }
  }

  return -1;
}

static void draw_latin_letter(s32 letter, u16 x, u16 y, u16 col, s16 bg_col, u16 *base_vram, u16 bufferwidth)
{
  const u8 *glyph = shinonomefont + (idx_hankaku(latin_letter[letter].base) * 9);
  const char base = latin_letter[letter].base;
  const u32 mark = latin_letter[letter].mark;
  // The marks are in the first two lines, so capitals lose one of their nine lines
  const u32 is_capital = (base >= 'A') && (base <= 'Z');
  u32 dx, dy;

  for (dy = 0; dy < FONTHEIGHT; dy++)
  {
    u16 *vptr = base_vram + x + ((y + dy) * bufferwidth);
    const u32 line = ((is_capital != 0) && (dy < 5) && (dy > 0)) ? (dy - 1) : dy;

    for (dx = 0; dx < FONTWIDTH; dx++, vptr++)
    {
      u32 bit = (line * FONTWIDTH) + dx;
      u32 is_set;

      if (mark == MARK_TURNED)
        bit = ((FONTHEIGHT - dy) * FONTWIDTH) - 1 - dx - 1;

      is_set = (glyph[bit >> 3] >> (7 - (bit & 7))) & 1;

      if ((base == 'i') && (dy < 3))
        is_set = 0;

      if (mark == MARK_ACUTE)
        is_set |= ((dy == 0) && (dx == 3)) || ((dy == 1) && (dx == 2));

      if (mark == MARK_TILDE)
        is_set |= ((dy == 0) && ((dx == 1) || (dx == 2) || (dx == 4))) || ((dy == 1) && ((dx == 0) || (dx == 3)));

      if (mark == MARK_DIAERESIS)
        is_set |= (dy == 1) && ((dx == 1) || (dx == 3));

      if (is_set != 0)
        *vptr = col;
      else if (bg_col >= 0)
        *vptr = bg_col;
    }
  }
}

/*****************************************************************************
* Size of the texts
*****************************************************************************/
u32 print_char_bytes(const char *str)
{
  const u8 ch1 = str[0];
  const u8 ch2 = (ch1 != 0) ? str[1] : 0;

  return ((find_latin_letter(ch1, ch2) >= 0) || ((iskanji_hi(ch1) != 0) && (iskanji_lo(ch2) != 0))) ? 2 : 1;
}

u32 print_char_columns(const char *str)
{
  return (find_latin_letter(str[0], str[1]) >= 0) ? 1 : print_char_bytes(str);
}

u32 print_width(const char *str)
{
  u32 width = 0;

  while (*str != 0)
  {
    width += print_char_columns(str);
    str += print_char_bytes(str);
  }

  return width;
}


/*****************************************************************************
* 半角文字のインデックスを取得
*****************************************************************************/
static s32 idx_hankaku(u8 ch)
{
  // 0x20 - 0x7e (ASCII文字)
  if ((ch >= 0x20) && (ch <= 0x7e))
  {
    return (ch - 0x20);
  }

  // 0xA1 - 0xDF (半角カタカナ)
  if ((ch >= 0xA1) && (ch <= 0xDF))
  {
    return (ch - 0x40);
  }

  // 0xF0 - 0xF7 (Battery ICON), 0xF8 - 0xFA (GBA ICON)
  if ((ch >= 0xF0) && (ch <= 0xFD))
  {
    return (ch - 0x50);
  }

  return 0;
}

/*****************************************************************************
* 全角文字のインデックスを取得
*****************************************************************************/
static s32 idx_zenkaku(u8 hi, u8 lo)
{
  s32 idx;
  static const s32 codetbl[] =
  {
    -1,  0,  1,  2,  3, -1, -1,  4,  5,  6,  7,  8,  9, 10, 11, 12,  /* 0x80 */
    13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28,  /* 0x90 */
    29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, -1, -1, 40, 41, -1   /* 0xe0 */
  };

  /* 上位バイトからインデックスを得る */
  idx = codetbl[hi & 0x3F];

  /* 表にない文字はスペースに変換 */
  if (idx == -1)
  {
    return (16 * 11);
  }

  idx = (16 * 11)           /* 半角文字をスキップ */
      + (idx * 2 * 192)     /* codetbl１個あたり192文字 */
      + ((lo - 0x40) << 1);

  return idx;
}

/*****************************************************************************
* 文字列の描画
*****************************************************************************/
void mh_print(const char *str, u16 x, u16 y, u16 col, s16 bg_col, u16 *base_vram, u16 bufferwidth)
{
  u16 dx, dy;
  u8 ch1, ch2;
  u8 bef = 0;
  s32 idx;

  dx = x;
  dy = y;

  while (*str != 0)
  {
    ch1 = *str++;
    ch2 = *str;

    if (ch1 == '\n')
    {
      dx = x;
      dy += FONTHEIGHT;
      bef = 0;
      continue;
    }

    if (bef != 0)
    {
      if (dx > (PSP_SCREEN_WIDTH - (FONTWIDTH * 2)))
        goto draw_end;

      idx = idx_zenkaku(bef, ch1);
      draw_char(idx,     dx,             dy, col, bg_col, base_vram, bufferwidth);
      draw_char(idx + 1, dx + FONTWIDTH, dy, col, bg_col, base_vram, bufferwidth);

      dx += (FONTWIDTH * 2);
      bef = 0;
    }
    else
    {
      s32 letter = find_latin_letter(ch1, ch2);

      if (letter >= 0)
      {
        if (dx > (PSP_SCREEN_WIDTH - FONTWIDTH))
          goto draw_end;

        draw_latin_letter(letter, dx, dy, col, bg_col, base_vram, bufferwidth);

        dx += FONTWIDTH;
        str++;
      }
      else if ((iskanji_hi(ch1) != 0) && (iskanji_lo(ch2) != 0))
      {
        bef = ch1;
      }
      else
      {
        if (dx > (PSP_SCREEN_WIDTH - FONTWIDTH))
          goto draw_end;

        idx = idx_hankaku(ch1);
        draw_char(idx, dx, dy, col, bg_col, base_vram, bufferwidth);

        dx += FONTWIDTH;
      }
    }
  } /* while */

  draw_end:;
}

/*****************************************************************************
* 全角文字の上位1バイトかどうかを判定  0x81～0x9F、0xe0～0xeF
*****************************************************************************/
static u8 iskanji_hi(u8 c)
{
  return (((c >= 0x81) && (c <= 0x9F)) || ((c >= 0xe0) && (c <= 0xeF)));
}

/*****************************************************************************
* 全角文字の下位1バイトかどうかを判定  0x40～0x7e、 0x80～0xFC
*****************************************************************************/
static u8 iskanji_lo(u8 c)
{
  return (((c >= 0x40) && (c <= 0x7e)) || ((c >= 0x80) && (c <= 0xFC)));
}


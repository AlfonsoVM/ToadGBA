/* ToadGBA - covers of the games
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 */

#ifndef COVER_H
#define COVER_H

// Read a PNG image into a 240x160 screen, reduced to fit and centered. Returns 0 if it
// can not be done, or COVER_STOPPED if must_stop (it can be NULL) returned something other
// than 0 before the end.
#define COVER_STOPPED 2

u32 load_png_image(const char *path, u16 *screen, u16 background, u32 (*must_stop)(void));

#endif /* COVER_H */

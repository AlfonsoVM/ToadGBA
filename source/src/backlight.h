/* ToadGBA - light of the screen
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 */

#ifndef BACKLIGHT_H
#define BACKLIGHT_H

#define BACKLIGHT_SYSTEM 0   // what the PSP has. From there, from less to more light
#define BACKLIGHT_MAX    10

extern u32 option_backlight;

// Call it when the option changes, and when the PSP wakes up. Returns 0 if this PSP
// does not let us do it.
u32 update_backlight(void);

// Leave the light as it was
void restore_backlight(void);

#endif /* BACKLIGHT_H */

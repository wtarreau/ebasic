/* SPDX-License-Identifier: MIT */
/* the LCD console of port/lcd and espux's font, found through the
 * include path set by the Makefile, with the font chosen there
 */
#include "lcdcon.c"
#include "lcdkeys.c"
#if LCD_FONT_H == 16
#include "font8x16.c"
#else
#include "font8x8.c"
#endif

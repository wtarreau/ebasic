/* SPDX-License-Identifier: MIT */
/* espux's font of the LCD console, found through the include path set by
 * the Makefile (<espux>/lib), with the height chosen there
 */
#if LCD_FONT_H == 16
#include "font8x16.c"
#else
#include "font8x8.c"
#endif

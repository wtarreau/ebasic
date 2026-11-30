/* SPDX-License-Identifier: MIT */
/* espux's portable lib used by the core and the LCD console (character
 * set, fonts, graphics, URL, JSON), found through the include path set by
 * the Makefile (<espux>/lib)
 */
#include "cp437.c"
#include "font8x8.c"
#include "font8x16.c"
#include "gfx_fb.c"
#include "url.c"
#include "json.c"
#include "http.c"
#include "httpd.c"
#include "vt.c"
/* the DS1307 / DS3231 driver of RTC (<espux>/drivers) */
#include "rtc_ds.c"
/* the HD44780 driver of CLCD */
#include "hd44780.c"
/* the core's optional unit glue/hw_espux.c, included here like every other
 * file outside this directory (header in include/)
 */
#include "hw_espux.c"

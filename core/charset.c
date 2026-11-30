/* SPDX-License-Identifier: MIT */
/*
 * ebasic - character set. Internally every character is one byte of the
 * IBM PC's code page 437, like in GW-BASIC programs: one byte is one
 * column on the screen. The console may transliterate to and from UTF-8
 * or ISO-8859-1 (BAS_CHARSET), and LOAD/SAVE "file",U to and from UTF-8
 * (BAS_FILE_UTF8). Characters which cannot be represented become 0xff.
 */

#if BAS_CHARSET || BAS_FILE_UTF8

/* the tables and UTF-8 are espux's (lib/cp437.c) */
#include "espux_cp437.h"

static unsigned cp_ucs(int c)
{
	return ux_cp437_unicode(c);
}

/* CP437 code of a Unicode character, 0xff if there is none (controls
 * included: they are no characters of the text)
 */
static int cp_find(unsigned u)
{
	return u < 0x20 || u == 0x7f ? 0xff : ux_cp437_find(u);
}

/* CP437 code of the UTF-8 sequence starting with byte b, its other bytes
 * being read with get(arg), which returns < 0 when there is none
 */
static int utf8_in(int b, int (*get)(void *), void *arg)
{
	long u = ux_utf8_get(b, get, arg);

	return u < 0 ? 0xff : cp_find(u);
}

/* UTF-8 of Unicode character u into buf, returns the length */
static int utf8_out(char *buf, unsigned u)
{
	return ux_utf8_put(buf, u);
}
#endif

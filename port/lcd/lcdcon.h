/* SPDX-License-Identifier: MIT */
/*
 * ebasic - LCD console: a console stream which draws the text on the
 * graphics framebuffer (see bas_gfx()), for boards with a display, while
 * the keys come from another stream (UART, USB) and/or from a function
 * (buttons, keyboard). It understands the VT100 subset the interpreter
 * sends, so the screen editor works unchanged, and shows the CP437
 * characters with its own font.
 *
 *   static struct lcdcon lcd;
 *   bas_init(arena, size, lcdcon_init(&lcd, fb, 320, 240, &uart, NULL));
 *   bas_gfx(fb, 320, 240);
 *
 * Build option: LCD_FONT_H, the height of the 8-pixel wide font, 8 (the
 * default: 40x30 characters on 320x240) or 16 (40x15, more readable on
 * large pixels). BAS_ROWS and BAS_COLS must allow the resulting size.
 */
#ifndef LCDCON_H
#define LCDCON_H

#include "basic.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef LCD_FONT_H
#define LCD_FONT_H 8
#endif

struct lcdcon {
	struct bas_stream s;             /* the console given to the interpreter */
	struct bas_stream *in;           /* keys from there, may be NULL */
	int (*key)(void);                /* or from there: byte, <0 if none */
	uint8_t *fb;
	int w, h, cols, rows;
	int cx, cy, top, bot;            /* cursor, scrolling region (rows) */
	uint8_t fg, bg, wrap, hidden;    /* wrap: at the right edge, pending */
	uint8_t st, np, priv;            /* escape sequence parser */
	int par[6];
	char rep[16];                    /* answer to ESC[6n, read as keys */
	uint8_t rlen, rpos;
	uint8_t under[16];               /* pixels under the cursor */
	int dx0, dy0, dx1, dy1;          /* changed area, empty if dx0 > dx1 */
};

struct bas_stream *lcdcon_init(struct lcdcon *l, void *fb, int w, int h,
                               struct bas_stream *in, int (*key)(void));

#ifdef __cplusplus
}
#endif

#endif

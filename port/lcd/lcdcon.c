/* SPDX-License-Identifier: MIT */
/*
 * ebasic - LCD console, see lcdcon.h.
 */
#include <string.h>
#include "lcdcon.h"

#if LCD_FONT_H == 16
extern const uint8_t lcd_font8x16[256 * 16];
#define FONT lcd_font8x16
#else
extern const uint8_t lcd_font8x8[256 * 8];
#define FONT lcd_font8x8
#endif

#define FH LCD_FONT_H

/* ANSI color numbers to CGA ones */
static const uint8_t ansi2cga[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

static void dirty(struct lcdcon *l, int x0, int y0, int x1, int y1)
{
	if (x0 < l->dx0)
		l->dx0 = x0;
	if (y0 < l->dy0)
		l->dy0 = y0;
	if (x1 > l->dx1)
		l->dx1 = x1;
	if (y1 > l->dy1)
		l->dy1 = y1;
}

static void flush(struct lcdcon *l)
{
	if (l->dx0 <= l->dx1) {
		port_gfx_flush(l->dx0, l->dy0, l->dx1 - l->dx0 + 1, l->dy1 - l->dy0 + 1);
		l->dx0 = l->dy0 = 0x7fff;
		l->dx1 = l->dy1 = -1;
	}
}

/* address of pixel row y, column x (x even with 4 bits per pixel) */
static uint8_t *pix(struct lcdcon *l, int x, int y)
{
	return l->fb + ((unsigned)y * l->w + x) * BAS_GFX_BPP / 8;
}

/* fills character rows r0 to r1 (included) with the background */
static void clear_rows(struct lcdcon *l, int r0, int r1)
{
	int y;

	for (y = r0 * FH; y < (r1 + 1) * FH; y++)
		memset(pix(l, 0, y), BAS_GFX_BPP == 4 ? l->bg * 0x11 : l->bg, (unsigned)l->w * BAS_GFX_BPP / 8);
	dirty(l, 0, r0 * FH, l->w - 1, (r1 + 1) * FH - 1);
}

/* draws character c at cell (col, row), with colors fg and bg */
static void put_cell(struct lcdcon *l, int col, int row, int c, int fg, int bg)
{
	const uint8_t *g = FONT + c * FH;
	uint8_t *p;
	int y, x, b;

	for (y = 0; y < FH; y++) {
		p = pix(l, col * 8, row * FH + y);
		b = g[y];
		for (x = 0; x < 8; x++, b <<= 1) {
#if BAS_GFX_BPP == 4
			if (x & 1)
				*p = (*p & 0xf0) | (b & 0x80 ? fg : bg), p++;
			else
				*p = (*p & 0x0f) | (b & 0x80 ? fg : bg) << 4;
#else
			*p++ = b & 0x80 ? fg : bg;
#endif
		}
	}
	dirty(l, col * 8, row * FH, col * 8 + 7, row * FH + FH - 1);
}

/* moves the rows of the scrolling region up (n > 0) or down (n < 0) */
static void scroll(struct lcdcon *l, int r0, int r1, int n)
{
	unsigned rowb = (unsigned)l->w * BAS_GFX_BPP / 8 * FH;

	if (r1 < r0)
		return;
	if (n > 0) {
		memmove(pix(l, 0, r0 * FH), pix(l, 0, (r0 + 1) * FH), rowb * (r1 - r0));
		clear_rows(l, r1, r1);
	} else {
		memmove(pix(l, 0, (r0 + 1) * FH), pix(l, 0, r0 * FH), rowb * (r1 - r0));
		clear_rows(l, r0, r0);
	}
	dirty(l, 0, r0 * FH, l->w - 1, (r1 + 1) * FH - 1);
}

static void line_feed(struct lcdcon *l)
{
	if (l->cy == l->bot)
		scroll(l, l->top, l->bot, 1);
	else if (l->cy < l->rows - 1)
		l->cy++;
}

static void put_char(struct lcdcon *l, int c)
{
	if (l->wrap) {
		l->cx = 0;
		line_feed(l);
		l->wrap = 0;
	}
	put_cell(l, l->cx, l->cy, c, l->fg, l->bg);
	if (l->cx == l->cols - 1)
		l->wrap = 1;
	else
		l->cx++;
}

static char *put_num(char *p, int v)
{
	if (v >= 10)
		p = put_num(p, v / 10);
	*p++ = '0' + v % 10;
	return p;
}

static int clamp(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

static void sgr(struct lcdcon *l)
{
	int i, p;

	for (i = 0; i < l->np || i == 0; i++) {
		p = l->np ? l->par[i] : 0;
		if (p == 0)
			l->fg = 7, l->bg = 0;
		else if (p >= 30 && p <= 37)
			l->fg = ansi2cga[p - 30];
		else if (p >= 90 && p <= 97)
			l->fg = ansi2cga[p - 90] + 8;
		else if (p >= 40 && p <= 47)
			l->bg = ansi2cga[p - 40];
		else if (p >= 100 && p <= 107)
			l->bg = ansi2cga[p - 100] + 8;
		else if (p == 1)
			l->fg |= 8;
		else if (p == 39)
			l->fg = 7;
		else if (p == 49)
			l->bg = 0;
	}
}

/* the final character of a CSI sequence */
static void csi(struct lcdcon *l, int c)
{
	int a = l->np > 0 && l->par[0] ? l->par[0] : 1;
	int b = l->np > 1 && l->par[1] ? l->par[1] : 1;
	int x;

	if (l->priv) {
		/* ESC[?25l / ESC[?25h: cursor shown or not */
		if (l->np && l->par[0] == 25 && (c == 'l' || c == 'h'))
			l->hidden = c == 'l';
		return;
	}
	l->wrap = 0;
	switch (c) {
	case 'H':
	case 'f':
		l->cy = clamp(a - 1, 0, l->rows - 1);
		l->cx = clamp(b - 1, 0, l->cols - 1);
		break;
	case 'A':
		l->cy = clamp(l->cy - a, 0, l->rows - 1);
		break;
	case 'B':
		l->cy = clamp(l->cy + a, 0, l->rows - 1);
		break;
	case 'C':
		l->cx = clamp(l->cx + a, 0, l->cols - 1);
		break;
	case 'D':
		l->cx = clamp(l->cx - a, 0, l->cols - 1);
		break;
	case 'J':
		/* 0: to the end of the screen, 1: from its start, 2: all */
		a = l->np ? l->par[0] : 0;
		if (a == 2) {
			clear_rows(l, 0, l->rows - 1);
			break;
		}
		for (x = a ? 0 : l->cx; a ? x <= l->cx : x < l->cols; x++)
			put_cell(l, x, l->cy, ' ', l->fg, l->bg);
		if (a && l->cy > 0)
			clear_rows(l, 0, l->cy - 1);
		else if (!a && l->cy < l->rows - 1)
			clear_rows(l, l->cy + 1, l->rows - 1);
		break;
	case 'K':
		a = l->np ? l->par[0] : 0;
		for (x = a ? 0 : l->cx; x < l->cols && (a != 1 || x <= l->cx); x++)
			put_cell(l, x, l->cy, ' ', l->fg, l->bg);
		break;
	case 'L':
		/* inserts lines at the cursor, inside the scrolling region */
		while (a-- && l->cy >= l->top && l->cy <= l->bot)
			scroll(l, l->cy, l->bot, -1);
		break;
	case 'M':
		while (a-- && l->cy >= l->top && l->cy <= l->bot)
			scroll(l, l->cy, l->bot, 1);
		break;
	case 'r':
		l->top = l->np > 0 && l->par[0] ? clamp(l->par[0] - 1, 0, l->rows - 1) : 0;
		l->bot = l->np > 1 && l->par[1] ? clamp(l->par[1] - 1, 0, l->rows - 1) : l->rows - 1;
		if (l->bot <= l->top)
			l->top = 0, l->bot = l->rows - 1;
		l->cx = l->cy = 0;
		break;
	case 'm':
		sgr(l);
		break;
	case 'n':
		/* ESC[6n: the cursor position, answered as typed keys */
		if (l->np && l->par[0] == 6) {
			char *p = l->rep;

			*p++ = 27, *p++ = '[';
			p = put_num(p, l->cy + 1);
			*p++ = ';';
			p = put_num(p, l->cx + 1);
			*p++ = 'R';
			l->rlen = p - l->rep;
			l->rpos = 0;
		}
		break;
	}
}

static void sample_keys(struct lcdcon *l);

static int lcd_write(struct bas_stream *s, const void *buf, int len)
{
	struct lcdcon *l = s->priv;
	const uint8_t *p = buf;
	int i, c;

	for (i = 0; i < len; i++) {
		c = p[i];
		switch (l->st) {
		case 1:		/* after ESC */
			if (c == '[') {
				l->st = 2;
				l->np = l->priv = 0;
				l->par[0] = 0;
			} else
				l->st = 0;	/* other sequences are ignored */
			continue;
		case 2:		/* in ESC[ ... */
			if (c == '?') {
				l->priv = 1;
			} else if (c >= '0' && c <= '9') {
				if (!l->np)
					l->np = 1;
				if (l->par[l->np - 1] < 1000)
					l->par[l->np - 1] = l->par[l->np - 1] * 10 + c - '0';
			} else if (c == ';') {
				if (!l->np)
					l->np = 1;
				if (l->np < 6)
					l->par[l->np++] = 0;
			} else {
				l->st = 0;
				if (c >= 0x40 && c <= 0x7e)
					csi(l, c);
			}
			continue;
		}
		switch (c) {
		case 27:
			l->st = 1;
			break;
		case 13:
			l->cx = 0;
			l->wrap = 0;
			break;
		case 10:
			line_feed(l);
			l->wrap = 0;
			break;
		case 8:
			if (l->cx > 0)
				l->cx--;
			l->wrap = 0;
			break;
		case 9:
			l->cx = clamp((l->cx + 8) & ~7, 0, l->cols - 1);
			break;
		case 7:
		case 0:
			break;
		default:
			put_char(l, c);
		}
	}
	flush(l);
	sample_keys(l);
	return len;
}

/* the cursor: the two bottom pixel rows of the cell, drawn with the
 * foreground color while waiting for a key
 */

static void cursor(struct lcdcon *l, int on)
{
	int x, y, i = 0, cx = l->cx * 8;
	int col = l->fg == l->bg ? 15 - l->bg : l->fg;

	for (y = (l->cy + 1) * FH - 2; y < (l->cy + 1) * FH; y++) {
		for (x = cx; x < cx + 8; x++, i++) {
#if BAS_GFX_BPP == 4
			uint8_t *p = pix(l, x & ~1, y);
			int sh = x & 1 ? 0 : 4;

			if (on)
				l->under[i] = *p >> sh & 15;
			*p = (*p & ~(15 << sh)) | (on ? col : l->under[i]) << sh;
#else
			uint8_t *p = pix(l, x, y);

			if (on)
				l->under[i] = *p;
			*p = on ? col : l->under[i];
#endif
		}
	}
	dirty(l, cx, (l->cy + 1) * FH - 2, cx + 7, (l->cy + 1) * FH - 1);
	flush(l);
}

/* The function is only read when keys are asked for: while a program
 * prints, the interpreter looks for ^C every 50 ms at best, and a short
 * press of a button could be missed. So it is also read while writing,
 * every 20 ms, the bytes being kept until asked for (^C replacing the
 * last one when full).
 */
static void sample_keys(struct lcdcon *l)
{
	unsigned long now = port_ms();
	int c;

	if (!l->key || now - l->kms < 20)
		return;
	l->kms = now;
	while ((c = l->key()) >= 0) {
		if ((uint8_t)(l->kqt - l->kqh) < sizeof(l->kq))
			l->kq[l->kqt++ % sizeof(l->kq)] = c;
		else if (c == 3)
			l->kq[(l->kqt - 1) % sizeof(l->kq)] = c;
	}
}

/* a key from the stream or the function, waiting at most <to> ms */
static int get_key(struct lcdcon *l, int to)
{
	unsigned long end = port_ms() + to;
	int c, slice;

	if (l->kqh != l->kqt) {
		l->key_lcd = 1;
		return l->kq[l->kqh++ % sizeof(l->kq)];
	}
	for (;;) {
		if (l->key && (c = l->key()) >= 0) {
			l->kms = port_ms();
			l->key_lcd = 1;
			return c;
		}
		/* no wait: the stream is still read */
		if (!to) {
			c = l->in ? l->in->getch(l->in, 0) : BAS_TIMEOUT;
			if (c >= 0)
				l->key_lcd = 0;
			return c;
		}
		slice = to < 0 ? 20 : (int)(end - port_ms());
		if (slice <= 0)
			return BAS_TIMEOUT;
		/* the function is polled every 20 ms */
		if (l->key && slice > 20)
			slice = 20;
		if (l->in) {
			c = l->in->getch(l->in, slice);
			if (c >= 0)
				l->key_lcd = 0;
			if (c != BAS_TIMEOUT)
				return c;
		} else {
			port_sleep_ms(slice);
		}
	}
}

static int lcd_getch(struct bas_stream *s, int to)
{
	struct lcdcon *l = s->priv;
	unsigned long t0;
	int c, on = 0, left, slice;

	if (l->rpos < l->rlen)
		return (uint8_t)l->rep[l->rpos++];
	if (!to || l->hidden)
		return get_key(l, to);
	/* blinks the cursor while waiting */
	t0 = port_ms();
	for (;;) {
		cursor(l, on = !on);
		slice = 400;
		if (to >= 0) {
			left = to - (int)(port_ms() - t0);
			if (left <= 0) {
				c = BAS_TIMEOUT;
				break;
			}
			if (slice > left)
				slice = left;
		}
		c = get_key(l, slice);
		if (c != BAS_TIMEOUT)
			break;
	}
	if (on)
		cursor(l, 0);
	return c;
}

/* BAUDRATE applies to the stream the keys come from; the keys of the
 * function alone may be read, without the stream
 */
static int lcd_ctl(struct bas_stream *s, int op, long *val)
{
	struct lcdcon *l = s->priv;

	if (op == BAS_CTL_LOCAL_KEY) {
		if (l->kqh != l->kqt)
			*val = l->kq[l->kqh++ % sizeof(l->kq)];
		else
			*val = l->key ? l->key() : -1;
		return 0;
	}
	return l->in && l->in->ctl ? l->in->ctl(l->in, op, val) : -1;
}

/* the terminal console: the text on <in>, the keys as for the LCD */
static int term_getch(struct bas_stream *s, int to)
{
	return get_key(s->priv, to);
}

static int term_write(struct bas_stream *s, const void *buf, int len)
{
	struct lcdcon *l = s->priv;

	len = l->in->write(l->in, buf, len);
	sample_keys(l);
	return len;
}

static struct lcdcon *lcd_main;   /* the one CONSOLE acts on */

struct bas_stream *lcdcon_init(struct lcdcon *l, void *fb, int w, int h,
                               struct bas_stream *in, int (*key)(void))
{
	memset(l, 0, sizeof(*l));
	l->fb = fb;
	l->w = w;
	l->h = h;
	l->cols = w / 8;
	l->rows = h / FH;
	l->bot = l->rows - 1;
	l->fg = 7;
	l->in = in;
	l->key = key;
	l->dx0 = l->dy0 = 0x7fff;
	l->dx1 = l->dy1 = -1;
	l->s.getch = lcd_getch;
	l->s.write = lcd_write;
	l->s.flags = BAS_STREAM_TTY | BAS_STREAM_CRLF | BAS_STREAM_CP437;
	l->s.priv = l;
	l->s.ctl = lcd_ctl;
	if (in) {
		l->t.getch = term_getch;
		l->t.write = term_write;
		l->t.flags = in->flags;
		l->t.priv = l;
		l->t.ctl = lcd_ctl;
	}
	l->on_lcd = 1;
	lcd_main = l;
	return &l->s;
}

struct bas_stream *lcdcon_auto(struct lcdcon *l, int ms)
{
	static const char note[] =
		"The console is on the serial port.\r\n"
		"CONSOLE \"LCD\" brings it here.\r\n";
	unsigned long t0 = port_ms();
	int c, n = 0, left;

	if (!l->in)
		return &l->s;
	l->in->write(l->in, "\x1b[6n", 4);
	/* the answer is ESC [ row ; col R */
	while ((left = ms - (int)(port_ms() - t0)) > 0) {
		c = l->in->getch(l->in, left);
		if (c == BAS_TIMEOUT)
			break;
		if (c == 27)
			n = 1;
		else if (n == 1)
			n = c == '[' ? 2 : 0;
		else if (n == 2 && c == 'R') {
			/* what the terminal shows is kept, the prompt below */
			l->in->write(l->in, "\r\n", 2);
			lcd_write(&l->s, note, sizeof(note) - 1);
			l->on_lcd = 0;
			return &l->t;
		} else if (n == 2 && c != ';' && (c < '0' || c > '9'))
			n = 0;
	}
	return &l->s;
}

int lcdcon_select(struct lcdcon *l, int lcd)
{
	struct bas_stream *cur = bas_console_cur();
	int from;

	lcd = !!lcd;
	if (!lcd && !l->in)
		return -1;
	if (cur == (lcd ? &l->s : &l->t))
		return 0;
	/* the output may also be elsewhere (a telnet session), which saves
	 * its own state
	 */
	from = cur == &l->s ? 1 : cur == &l->t ? 0 : -1;
	bas_console_switch(lcd ? &l->s : &l->t, from >= 0 ? l->state[from] : NULL,
	                   l->saved[lcd] ? l->state[lcd] : NULL);
	if (from >= 0)
		l->saved[from] = 1;
	l->on_lcd = lcd;
	return 0;
}

/* CONSOLE "LCD" | "SERIAL" | "NET": where the text goes (all of them
 * type); CONSOLE alone: to the one which typed last (the buttons and a
 * keyboard type on the LCD). CONSOLE returns 1 while on the LCD.
 */
void lcdcon_x_console(int func)
{
	static const char *const names[] = { "SERIAL", "UART", "USB", "LCD", "NET" };
	char buf[8];
	int n, i, j;

	if (!lcd_main)
		bas_error(5);
	if (func) {
		bas_ret_int(bas_console_cur() == &lcd_main->s);
		return;
	}
	if (bas_arg_end()) {
		if (bas_console_net(1) <= 0 && lcdcon_select(lcd_main, lcd_main->key_lcd) < 0)
			bas_error(68);
		return;
	}
	n = bas_arg_str(buf, sizeof(buf));
	for (i = 0; i < 5; i++) {
		for (j = 0; j < n && names[i][j] && (buf[j] & ~0x20) == names[i][j]; j++)
			;
		if (j == n && !names[i][j])
			break;
	}
	if (i == 5)
		bas_error(5);
	if (i == 4 ? bas_console_net(0) < 0 : lcdcon_select(lcd_main, i == 3) < 0)
		bas_error(68);
}

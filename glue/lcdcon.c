/* SPDX-License-Identifier: MIT */
/*
 * ebasic - LCD console, see lcdcon.h.
 */
#include <string.h>
#include "lcdcon.h"

/* the area the terminal changed, sent to the display */
static void flush(void *arg, int x, int y, int w, int h)
{
	(void)arg;
	port_gfx_flush(x, y, w, h);
}

static void sample_keys(struct lcdcon *l);

static int lcd_write(struct bas_stream *s, const void *buf, int len)
{
	struct lcdcon *l = s->priv;

	ux_vt_write(&l->v, buf, len);
	sample_keys(l);
	return len;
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

	if ((c = ux_vt_reply(&l->v)) >= 0)
		return c;
	if (!to || l->v.hidden)
		return get_key(l, to);
	/* blinks the cursor while waiting */
	t0 = port_ms();
	for (;;) {
		ux_vt_cursor(&l->v, on = !on);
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
		ux_vt_cursor(&l->v, 0);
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
	ux_fb_init(&l->f, fb, w, h, BAS_GFX_BPP, NULL, flush, NULL);
	ux_vt_init(&l->v, &l->f, LCD_FONT_H);
	l->in = in;
	l->key = key;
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

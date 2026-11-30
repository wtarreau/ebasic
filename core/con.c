/* SPDX-License-Identifier: MIT */
/*
 * ebasic - console: output, keys, ^C polling and the full-screen editor.
 *
 * A VT100 terminal cannot be read back, so on interactive consoles all
 * output goes through a shadow copy of the screen (B.scr) with, for each
 * row, a flag telling that it continues the previous one (a wrapped
 * logical line), as GW-BASIC does. The cursor can then be moved anywhere
 * with the arrows; Enter takes the logical line under the cursor from the
 * shadow screen, so that a listed line can simply be modified and entered
 * again. The scrolling region is limited to the rows we know about, so
 * that larger terminals stay in sync.
 */

#define SCR(y) (B.scr + (y) * B.cols)

/* Characters are CP437 bytes taking one cell each, so that the shadow
 * screen always matches the terminal (see charset.c). The PC's glyphs of
 * the control codes which the console does not act on (smileys, card
 * suits, arrows...) are characters too; in CP437 mode they are sent as
 * they are, which CP437 terminals display. DEL is only shown transliterated.
 */
static int is_print(int c)
{
	if (c == 0x7f)
		return BAS_CHARSET && B.charset;   /* sent as U+2302 */
	return c >= 0x20 || (c && c != 7 && c != 8 && c != 9 && c != 10 && c != 12 && c != 13 && c != 27);
}

static void con_setup(void);

static void con_flush(void)
{
	gfx_flush();
	if (B.olen)
		B.con->write(B.con, B.obuf, B.olen);
	B.olen = 0;
}

/* any output loses track of the terminal's cursor */
static void con_raw(const char *s, int n)
{
	B.ty = 0xff;
	while (n--) {
		if (B.olen == sizeof(B.obuf))
			con_flush();
		B.obuf[B.olen++] = *s++;
	}
}

#if BAS_CHARSET
/* Latin-1 has no box drawing: the lines of forms become '-' and '|',
 * the corners and crossings '+', other characters '?'
 */
static unsigned box_ascii(unsigned u)
{
	if (u < 0x2500 || u > 0x257f)
		return '?';
	u -= 0x2500;
	/* single, heavy and dashed straight lines, then the double ones */
	if (u <= 0x0b || (u >= 0x4c && u <= 0x4f))
		return u >> 1 & 1 ? '|' : '-';
	if (u == 0x50 || u == 0x51)
		return u & 1 ? '|' : '-';
	/* half lines, then the diagonals */
	if (u >= 0x74)
		return u & 1 ? '|' : '-';
	if (u >= 0x71)
		return "/\\X"[u - 0x71];
	return '+';
}
#endif

/* characters, transliterated for the terminal */
static void con_text(const uint8_t *s, int n)
{
#if BAS_CHARSET
	char buf[3];
	unsigned u;

	if (B.charset) {
		for (; n--; s++) {
			u = *s >= ' ' && *s < 0x7f ? *s : *s == 0xff ? '?' : cp_ucs(*s);
			if (B.charset == CS_LATIN1 && u > 0xff)
				u = box_ascii(u);
			if (B.charset == CS_LATIN1 || u < 0x80) {
				buf[0] = u;
				con_raw(buf, 1);
			} else
				con_raw(buf, utf8_out(buf, u));
		}
		return;
	}
#endif
	con_raw((const char *)s, n);
}

static void con_esc(const char *s)
{
	if (B.tty)
		con_raw(s, strlen(s));
}

static void con_nl(void)
{
	int crlf = !!(B.con->flags & BAS_STREAM_CRLF);

	con_raw(&"\r\n"[!crlf], 1 + crlf);
}

/* ESC [ a ; b <c>; the rows of positions (H) and of the scrolling
 * region (r) are ours, below those of a terminal taller than BAS_ROWS
 */
static void con_csi(int a, int b, int c)
{
	char buf[16], *p = buf;

	if (c == 'H' || c == 'r')
		a += B.top;
	if (c == 'r')
		b += B.top;

	*p++ = 27;
	*p++ = '[';
	p += fmt_uint(p, a, 10);
	if (b >= 0) {
		*p++ = ';';
		p += fmt_uint(p, b, 10);
	}
	*p++ = c;
	*p = 0;
	con_esc(buf);
}

/* places the terminal's cursor at B.cy, B.cx */
static void con_goto(void)
{
	if (B.ty == B.cy && B.tx == B.cx)
		return;
	con_csi(B.cy + 1, (B.cx < B.cols ? B.cx : B.cols - 1) + 1, 'H');
	B.ty = B.cy;
	B.tx = B.cx;
}

static void scroll_up(void)
{
	memmove(B.scr, SCR(1), (B.rows - 1) * B.cols);
	memset(SCR(B.rows - 1), ' ', B.cols);
	memmove(B.cont, B.cont + 1, B.rows - 1);
	B.cont[B.rows - 1] = 0;
	if (B.in_row)
		B.in_row--;
}

/* to the start of the next row, which continues the current one if <cont> */
static void row_down(int cont)
{
	con_nl();
	B.cx = 0;
	if (B.cy < B.rows - 1)
		B.cy++;
	else
		scroll_up();
	B.cont[B.cy] = cont;
}

/* clears the text screen, not the graphics */
static void scr_clear(void)
{
	memset(B.scr, ' ', sizeof(B.scr));
	memset(B.cont, 0, sizeof(B.cont));
	/* the whole terminal: on a taller one, its rows above ours too */
	con_esc("\x1b[2J");
	con_csi(1, 1, 'H');
	B.cx = B.cy = 0;
}

static void con_cls(void)
{
	scr_clear();
	con_flush();	/* the screen is cleared before drawing on it */
	gfx_cls();
}

static void con_putc(int c)
{
	char ch = c;
	uint8_t *p;
	int i;

	if (!B.cols)
		con_setup();
	if (!B.tty) {
		/* only the column is followed */
		if (c == '\n' || c == '\r') {
			con_nl();
			B.cx = 0;
			return;
		}
		if (c == '\t') {
			do
				con_putc(' ');
			while (B.cx & 7);
			return;
		}
		if (is_print(c)) {
			if (B.cx < 255)
				B.cx++;
			con_text((uint8_t *)&ch, 1);
		} else
			con_raw(&ch, 1);
		return;
	}
	if (B.escp) {
		/* escape sequences printed by the program go to the terminal */
		con_raw(&ch, 1);
		B.escp = B.escp == 1 && c == '[' ? 2 : B.escp == 2 && (c < '@' || c > '~') ? 2 : 0;
		return;
	}
	switch (c) {
	case '\n':
	case '\r':
		/* clears the rest of the row */
		p = SCR(B.cy);
		for (i = B.cx; i < B.cols && p[i] == ' '; i++)
			;
		if (i < B.cols) {
			memset(p + B.cx, ' ', B.cols - B.cx);
			con_esc("\x1b[K");
		}
		row_down(0);
		break;
	case '\t':
		do
			con_putc(' ');
		while (B.cx & 7);
		break;
	case '\b':
		if (B.cx) {
			B.cx--;
			con_raw(&ch, 1);
		}
		break;
	case 7:
		con_raw(&ch, 1);
		break;
	case 12:
		con_cls();
		break;
	case 27:
		B.escp = 1;
		con_raw(&ch, 1);
		break;
	default:
		if (is_print(c)) {
			if (B.cx >= B.cols)
				row_down(1);
			SCR(B.cy)[B.cx++] = c;
			con_text((uint8_t *)&ch, 1);
		}
	}
}

static void con_locate(int r, int c)
{
	B.cy = r;
	B.cx = c;
	con_goto();
}

/* COLOR f[,b] with the CGA colors 0-15, f+16 blinks */
static void con_color(int f, int b)
{
	static const char cga[] = "04261537";
	char buf[24], *p = buf;

	*p++ = 27;
	*p++ = '[';
	*p++ = '0';
	if (f >= 0) {
		if (f & 16)
			*p++ = ';', *p++ = '5';
		*p++ = ';';
		*p++ = f & 8 ? '9' : '3';
		*p++ = cga[f & 7];
	}
	if (b >= 0) {
		*p++ = ';';
		*p++ = '4';
		*p++ = cga[b & 7];
	}
	*p++ = 'm';
	*p = 0;
	con_esc(buf);
}

/* ---- input ---- */

/* ---- function keys: KEY n, "text" ---- */

/* the defaults of GW-BASIC, but FILES on F6 (no printer) */
static const char fkey_def[] =
	"LIST \0RUN\r\0LOAD\"\0SAVE\"\0CONT\r\0FILES\r\0TRON\r\0TROFF\r\0"
	"KEY \0SCREEN 0,0,0\r";

void bas_key_set(int n, const char *s)
{
	if (n >= 1 && n <= 10) {
		strncpy(B.fkey[n - 1], s, sizeof(B.fkey[0]) - 1);
		B.fkey[n - 1][sizeof(B.fkey[0]) - 1] = 0;
	}
}

void bas_hint(const char *s)
{
	B.hint = s;
}

void bas_serial(struct bas_stream *s)
{
	B.ser = s;
}

static void fkey_init(void)
{
	const char *s = fkey_def;
	int n;

	for (n = 1; n <= 10; n++, s += strlen(s) + 1)
		bas_key_set(n, s);
}

static int stream_getc(int timeout);
#if BAS_NET
static int net_getch(int timeout);
static void net_poll_accept(void);
static void net_switch(void **save, const void **restore, struct bas_stream *to);
#else
int bas_console_net(int last)
{
	(void)last;
	return -1;
}
#endif

/* a byte from all the consoles which type (a telnet client too). At the
 * prompt with events trapped, it is waited for in slices of 10 ms, their
 * handlers running between them.
 */
static int con_byte(int timeout)
{
	int c;

	if (timeout < 0 && !B.running && B.ev_any) {
		for (;;) {
			ev_idle();
#if BAS_NET
			net_poll_accept();
			c = net_getch(10);
#else
			c = B.con->getch(B.con, 10);
#endif
			if (c != BAS_TIMEOUT)
				return c;
		}
	}
#if BAS_NET
	return net_getch(timeout);
#else
	return B.con->getch(B.con, timeout);
#endif
}

/* after an Esc from the stream: the function key sequences of xterm (ESC
 * O P to S, ESC [ 1 1 ~ to 2 1 ~) and of the Linux console (ESC [ [ A to
 * E) start the key's text; other bytes are put back, and so is a key
 * without text, which con_key() then returns as K_F1...
 */
static int fkey_seq(void)
{
	int c, d, f = 0, n = 0;

	c = con_byte(20);
	if (c < 0)
		return 27;
	B.pb[n++] = c;
	if (c == 'O' || c == '[') {
		d = con_byte(20);
		if (d >= 0)
			B.pb[n++] = d;
		if (c == 'O' && d >= 'P' && d <= 'S')
			f = d - 'P' + 1;
		else if (c == '[' && d == '[') {
			d = con_byte(20);
			if (d >= 0)
				B.pb[n++] = d;
			if (d >= 'A' && d <= 'E')
				f = d - 'A' + 1;
		} else if (c == '[' && (d == '1' || d == '2')) {
			c = d - '0';
			d = con_byte(20);
			if (d >= 0)
				B.pb[n++] = d;
			if (is_digit(d)) {
				c = c * 10 + d - '0';
				d = con_byte(20);
				if (d >= 0)
					B.pb[n++] = d;
				if (d == '~')
					f = c >= 11 && c <= 15 ? c - 10 : c >= 17 && c <= 21 ? c - 11 : 0;
			}
		}
	}
	if (f && B.fkey[f - 1][0] && !ev_key_trapped(f - 1)) {
		B.fx = B.fkey[f - 1];
		return stream_getc(0);
	}
	B.pb_len = n;
	return 27;
}

/* a byte from the console stream, function keys expanded */
static int stream_getc(int timeout)
{
	int c;

	if (B.fx) {
		c = (uint8_t)*B.fx++;
		if (!*B.fx)
			B.fx = NULL;
		return c;
	}
	if (B.pb_len) {
		c = B.pb[0];
		memmove(B.pb, B.pb + 1, --B.pb_len);
		return c;
	}
	c = con_byte(timeout);
	return c == 27 ? fkey_seq() : c;
}

/* a byte from the console, keys typed while running first */
static int raw_getc(int timeout)
{
	if (B.ka_len) {
		int c = B.ka[0];

		memmove(B.ka, B.ka + 1, --B.ka_len);
		return c;
	}
	con_flush();
	return stream_getc(timeout);
}

#if BAS_CHARSET
static int cont_getc(void *arg)
{
	(void)arg;
	return raw_getc(50);
}
#endif

/* a character from the console, transliterated to CP437 */
static int con_getc(int timeout)
{
	int c = raw_getc(timeout);

#if BAS_CHARSET
	if (c >= 0x80 && B.charset == CS_UTF8) {
		c = utf8_in(c, cont_getc, NULL);
		if (c < ' ')
			c |= K_GLYPH;
	}
	else if (c >= 0x80 && B.charset == CS_LATIN1)
		c = c < 0xa0 ? 0xff : cp_find(c);
#endif
	return c;
}

/* A key: a byte, K_* for VT100 sequences, BAS_EOF or BAS_TIMEOUT.
 * Unknown sequences (e.g. a late answer to the size query) are ignored.
 */
static int con_key(int timeout)
{
	int c, n;

	for (;;) {
		c = con_getc(timeout);
		if (c != 27)
			return c;
		c = con_getc(50);
		if (c != '[' && c != 'O')
			return c == BAS_TIMEOUT ? 27 : c;
		for (n = 0;;) {
			c = con_getc(50);
			if (is_digit(c))
				n = n * 10 + c - '0';
			else if (c != ';')
				break;
		}
		switch (c) {
		case 'A': return K_UP;
		case 'B': return K_DOWN;
		case 'C': return K_RIGHT;
		case 'D': return K_LEFT;
		case 'H': return K_HOME;
		case 'F': return K_END;
		case 'P': case 'Q': case 'R': case 'S':
			return K_F1 + c - 'P';
		case '~':
			switch (n) {
			case 1: case 7: return K_HOME;
			case 4: case 8: return K_END;
			case 2: return K_INS;
			case 3: return K_DEL;
			}
			if (n >= 11 && n <= 21 && n != 16)
				return K_F1 + n - (n < 16 ? 11 : 12);
		}
		if (timeout >= 0)
			return BAS_TIMEOUT;
	}
}

/* waits for a byte for INPUT$ or SLEEP; ^C stops the program */
/* ^C read by a program (INKEY$, INPUT$) stops it as between statements:
 * a program reading keys often would else almost always get it first
 */
static void key_break(int c)
{
	if (c == 3 && B.tty) {
		do_break();
		B.running = 0;
		LONGJMP(B.jb);
	}
}

static int wait_key(void)
{
	int c;

	do
		c = con_key(-1);
	while (c > 255 && c < K_GLYPH);
	key_break(c);
	return c & ~K_GLYPH;
}

/* the keys waiting in the stream kept for INKEY$ and INPUT; 1 on ^C */
static int ka_fill(void)
{
	int c;

	/* when full, the rest waits in the stream */
	while (B.ka_len < sizeof(B.ka) && (c = stream_getc(0)) >= 0) {
		if (c == 3) {
			B.ka_len = 0;
			return 1;
		}
		B.ka[B.ka_len++] = c;
	}
	return 0;
}

/* Called between statements: looks for ^C every 50 ms on interactive
 * consoles, keeping other keys for INKEY$ and INPUT.
 */
static int poll_break(void)
{
	unsigned long now;

	if (!B.tty)
		return 0;
	now = port_ms();
	if (now - B.brk_ms < 50)
		return 0;
	B.brk_ms = now;
	port_yield();
	con_flush();
	return ka_fill();
}

/* ---- the screen editor ---- */

/* first and last rows of the logical line on row y */
static int lstart(int y)
{
	while (y > 0 && B.cont[y])
		y--;
	return y;
}

static int lend(int y)
{
	while (y < B.rows - 1 && B.cont[y + 1])
		y++;
	return y;
}

/* rows y0 to y1 from column x0 of the first one */
static void redraw(int y0, int x0, int y1)
{
	uint8_t *p;
	int n;

	for (; y0 <= y1; y0++, x0 = 0) {
		p = SCR(y0);
		for (n = B.cols; n > x0 && p[n - 1] == ' '; n--)
			;
		con_csi(y0 + 1, x0 + 1, 'H');
		con_text(p + x0, n - x0);
		if (n < B.cols)
			con_esc("\x1b[K");
	}
}

/* Adds a continuation row after row y, scrolling if it is the last one.
 * Returns the (possibly moved) row y.
 */
static int add_row(int y)
{
	if (y == B.rows - 1) {
		con_csi(B.rows, 1, 'H');
		con_nl();
		scroll_up();
		B.cy--;
		y--;
	} else {
		memmove(SCR(y + 2), SCR(y + 1), (B.rows - y - 2) * B.cols);
		memmove(B.cont + y + 2, B.cont + y + 1, B.rows - y - 2);
		memset(SCR(y + 1), ' ', B.cols);
		con_csi(y + 2, 1, 'H');
		con_esc("\x1b[L");
	}
	B.cont[y + 1] = 1;
	return y;
}

/* inserts (ins) or overwrites with c at the cursor */
static void ed_put(int c)
{
	int r = lstart(B.cy), e = lend(B.cy), pos, total;
	uint8_t *base;

	if (B.ins && SCR(e)[B.cols - 1] != ' ') {
		e = add_row(e);
		r = lstart(B.cy);
		e++;
	}
	base = SCR(r);
	pos = (B.cy - r) * B.cols + B.cx;
	total = (e - r + 1) * B.cols;
	if (B.ins) {
		memmove(base + pos + 1, base + pos, total - pos - 1);
		base[pos] = c;
		redraw(B.cy, B.cx, e);
	} else {
		base[pos] = c;
		con_goto();
		con_text(base + pos, 1);
		B.ty = B.cy;
		B.tx = B.cx + 1;
	}
	if (++B.cx == B.cols) {
		if (B.cy == e)
			add_row(B.cy);
		B.cy++;
		B.cx = 0;
	}
}

/* deletes the character at the cursor */
static void ed_del(void)
{
	int r = lstart(B.cy), e = lend(B.cy), pos, total;
	uint8_t *base = SCR(r);

	pos = (B.cy - r) * B.cols + B.cx;
	total = (e - r + 1) * B.cols;
	memmove(base + pos, base + pos + 1, total - pos - 1);
	base[total - 1] = ' ';
	redraw(B.cy, B.cx, e);
}

/* clears the logical line from the cursor (all of it if <all>) */
static void ed_clear(int all)
{
	int r = lstart(B.cy), e = lend(B.cy);

	if (all) {
		B.cy = r;
		B.cx = 0;
	}
	memset(SCR(B.cy) + B.cx, ' ', (e - B.cy + 1) * B.cols - B.cx);
	redraw(B.cy, B.cx, e);
}

/* Enter: copies the logical line under the cursor into B.lbuf, from the
 * input start if it is on that line, and moves to the next row.
 */
static int take_line(void)
{
	int r = lstart(B.cy), e = lend(B.cy), pos = 0, n;
	uint8_t *base = SCR(r);

	B.inpart = B.in_row >= r && B.in_row <= e;
	if (B.inpart)
		pos = (B.in_row - r) * B.cols + B.in_col;
	n = (e - r + 1) * B.cols - pos;
	while (n && base[pos + n - 1] == ' ')
		n--;
	if (n > LINE_MAX)
		n = LINE_MAX;
	memcpy(B.lbuf, base + pos, n);
	B.lbuf[n] = 0;
	B.cy = e;
	con_goto();
	row_down(0);
	con_goto();
	return n;
}

static int con_resize(void);

/* Reads a line into B.lbuf after what is already displayed. Returns its
 * length, -1 at end of file, -2 if cancelled with ^C.
 */
static int con_line(void)
{
	int n = 0, c, r, e;

	if (!B.cols)
		con_setup();
	if (!B.tty) {
		B.inpart = 1;
		for (;;) {
			c = con_getc(-1);
			if (c == BAS_EOF && !n)
				return -1;
			if (c == BAS_EOF || c == '\n') {
				while (n && B.lbuf[n - 1] == '\r')
					n--;
				B.lbuf[n] = 0;
				B.cx = 0;
				return n;
			}
			if (n < LINE_MAX)
				B.lbuf[n++] = c & 0xff;
		}
	}
	/* shows the cursor, a program may have hidden it */
	con_esc("\x1b[?25h");
	if (B.cx >= B.cols)
		row_down(1);
	B.in_row = B.cy;
	B.in_col = B.cx;
	for (;;) {
		con_goto();
		c = con_key(-1);
		switch (c) {
		case BAS_EOF:
			return -1;
		case '\r':
		case '\n':
			return take_line();
		case 3:
			B.cy = lend(B.cy);
			B.cx = B.cols;
			con_goto();
			row_down(0);
			return -2;
		case K_UP:
			if (B.cy)
				B.cy--;
			break;
		case K_DOWN:
			if (B.cy < B.rows - 1)
				B.cy++;
			break;
		case K_LEFT:
		case 2:      /* ^B */
			if (B.cx)
				B.cx--;
			else if (B.cy)
				B.cy--, B.cx = B.cols - 1;
			break;
		case K_RIGHT:
		case 6:      /* ^F */
			if (B.cx < B.cols - 1)
				B.cx++;
			else if (B.cy < B.rows - 1)
				B.cy++, B.cx = 0;
			break;
		case K_HOME:
		case 1:      /* ^A */
			B.cy = lstart(B.cy);
			B.cx = 0;
			break;
		case K_END:
			/* after the last non-blank character */
			r = lstart(B.cy);
			e = (lend(B.cy) - r + 1) * B.cols;
			for (n = e; n && SCR(r)[n - 1] == ' '; n--)
				;
			if (n == e)
				n--;
			B.cy = r + n / B.cols;
			B.cx = n % B.cols;
			break;
		case K_INS:
			B.ins ^= 1;
			break;
		case K_DEL:
		case 4:      /* ^D */
			ed_del();
			break;
		case 8:
		case 127:
			if (B.cx) {
				B.cx--;
			} else if (B.cont[B.cy]) {
				B.cy--;
				B.cx = B.cols - 1;
			} else
				break;
			ed_del();
			break;
		case 5:      /* ^E */
		case 11:     /* ^K */
			ed_clear(0);
			break;
		case 27:     /* Esc */
		case 21:     /* ^U */
			ed_clear(1);
			break;
		case 12:     /* ^L */
			if (con_resize())
				break;
			con_esc("\x1b[2J");
			redraw(0, 0, B.rows - 1);
			break;
		case '\t':
			do
				ed_put(' ');
			while (B.cx & 7);
			break;
		default:
			if (c & K_GLYPH)
				ed_put(c & 0xff);
			else if (c >= ' ' && is_print(c))
				ed_put(c);
		}
	}
}

/* asks the terminal the cursor position, returns 0 without answer */
static int con_probe(int *r, int *c)
{
	int ch, *v = r;

	*r = *c = 0;
	con_esc("\x1b[6n");
	while ((ch = con_getc(500)) >= 0 && ch != 'R') {
		if (ch == ';')
			v = c;
		else if (is_digit(ch))
			*v = *v * 10 + ch - '0';
		else if (ch != 27 && ch != '[')
			*r = *c = 0;
	}
	return *r && *c;
}

/* ^L: asks the terminal its size again (it may have been resized), and
 * when it changed, starts again on a cleared screen: returns 1 if so
 */
static int con_resize(void)
{
	int r, c, rows, cols;

	con_esc("\x1b[999;999H");
	if (!con_probe(&r, &c))
		return 0;
	rows = r < BAS_ROWS ? r : BAS_ROWS;
	cols = c < BAS_COLS ? c : BAS_COLS;
	if (rows == B.rows && cols == B.cols && r - rows == B.top)
		return 0;
	B.rows = rows;
	B.cols = cols;
	B.top = r - rows < 256 ? r - rows : 0;
	con_esc("\x1b[r");
	con_csi(1, B.rows, 'r');
	scr_clear();
	return 1;
}

/* Asks the terminal its size and character set, sets the scrolling region
 * and clears it, which also hides what the probes printed. Done before
 * the first use since the terminal must be in raw mode.
 */
static void con_setup(void)
{
	int r, c;

	B.cols = BAS_COLS;
	con_esc("\x1b[999;999H");
	if (!con_probe(&r, &c))
		r = 24, c = 80;
#if BAS_CHARSET
	/* an e acute in UTF-8 moves one column on UTF-8 terminals, two on
	 * single-byte ones
	 */
	else if (B.tty && !(B.con->flags & BAS_STREAM_CP437)) {
		int x, y;

		/* on a new line when it is not cleared after */
		if (B.noclr)
			con_raw("\n", 1);
		con_raw("\r\xc3\xa9", 3);
		if (con_probe(&y, &x) && x > 1)
			B.charset = x == 2 ? CS_UTF8 : CS_LATIN1;
		if (B.noclr)
			con_esc("\r\x1b[K");
	}
#endif
	/* a taller terminal: its last rows, where prompts usually are */
	B.rows = r < BAS_ROWS ? r : BAS_ROWS;
	B.top = r - B.rows < 256 ? r - B.rows : 0;
	B.cols = c < BAS_COLS ? c : BAS_COLS;
	con_csi(1, B.rows, 'r');
	if (!B.noclr) {
		/* the graphics are already blank at startup, and are kept
		 * when the console is elsewhere
		 */
		scr_clear();
		return;
	}
	/* bas_console_switch(): what the screen shows is kept but unknown
	 * to the editor, the text starts on its last row
	 */
	B.noclr = 0;
	memset(B.scr, ' ', sizeof(B.scr));
	memset(B.cont, 0, sizeof(B.cont));
	B.cx = 0;
	B.cy = B.rows - 1;
	B.ty = 0xff;
}

/* leaves the terminal usable after us */
static void con_restore(void)
{
	if (B.tty) {
		con_esc("\x1b[r");
		con_csi(B.rows, 1, 'H');
		con_nl();
	}
	con_flush();
}

static void con_init(void)
{
	B.tty = !!(B.con->flags & BAS_STREAM_TTY);
	B.cx = B.cy = B.escp = B.noclr = B.top = 0;
#if BAS_CHARSET
	B.charset = B.con->flags & BAS_STREAM_CP437 ? CS_CP437 : CS_UTF8;
#endif
	/* an interactive terminal is set up on first use */
	B.cols = B.tty ? 0 : BAS_COLS;
	B.rows = BAS_ROWS;
}

/* what bas_console_switch() saves of a console */
struct con_state {
	struct bas_stream *con;
	uint8_t tty, cx, cy, cols, rows, top, charset;
	uint8_t cont[BAS_ROWS];
	uint8_t scr[BAS_ROWS * BAS_COLS];
};

typedef char con_state_fits[sizeof(struct con_state) <= BAS_CON_STATE ? 1 : -1];

struct bas_stream *bas_console_cur(void)
{
	return B.con;
}

void bas_console_switch(struct bas_stream *con, void *save, const void *restore)
{
	struct con_state *s;
	const struct con_state *r;

#if BAS_NET
	net_switch(&save, &restore, con);
#endif
	s = save;
	r = restore;

	con_flush();
	if (s) {
		s->con = B.con;
		s->tty = B.tty;
		s->cx = B.cx;
		s->cy = B.cy;
		s->cols = B.cols;
		s->rows = B.rows;
		s->top = B.top;
		s->charset = B.charset;
		memcpy(s->cont, B.cont, sizeof(s->cont));
		memcpy(s->scr, B.scr, sizeof(s->scr));
	}
	B.con = con;
	if (r && r->con == con && r->cols) {
		B.tty = r->tty;
		B.cx = r->cx;
		B.cy = r->cy;
		B.cols = r->cols;
		B.rows = r->rows;
		B.top = r->top;
		B.charset = r->charset;
		memcpy(B.cont, r->cont, sizeof(B.cont));
		memcpy(B.scr, r->scr, sizeof(B.scr));
		B.escp = 0;
		B.ty = 0xff;    /* the cursor was moved meanwhile */
		return;
	}
	con_init();
	B.noclr = B.tty;
}

/* ---- output channel: console or file ---- */

static void outc(int c)
{
	if (B.och) {
		file_putc(och_file(), c);
		return;
	}
	con_putc(c);
}

static void outs(const char *s, int n)
{
	while (n--)
		outc((uint8_t)*s++);
}

static void out_nl(void)
{
	outc('\n');
}

static void out_str(const char *s)
{
	outs(s, strlen(s));
}

/*
 * ebasic - console: output, keys, line input and ^C polling.
 */

static void con_flush(void)
{
	if (B.olen)
		B.con->write(B.con, B.obuf, B.olen);
	B.olen = 0;
}

static void con_raw(const char *s, int n)
{
	while (n--) {
		if (B.olen == sizeof(B.obuf))
			con_flush();
		B.obuf[B.olen++] = *s++;
	}
}

static void con_nl(void)
{
	int crlf = !!(B.con->flags & BAS_STREAM_CRLF);

	con_raw(&"\r\n"[!crlf], 1 + crlf);
}

static void con_putc(int c)
{
	char ch = c;

	switch (c) {
	case '\r':
	case '\n':
		con_nl();
		B.cx = 0;
		return;
	case '\t':
		do
			con_putc(' ');
		while (B.cx & 7);
		return;
	case '\b':
		if (B.cx)
			B.cx--;
		break;
	case 7:
		break;
	default:
		if (B.cx < 255)
			B.cx++;
	}
	con_raw(&ch, 1);
}

/* a byte from the console, keys typed while running first */
static int con_getc(int timeout)
{
	int c;

	if (B.ka_len) {
		c = B.ka[0];
		memmove(B.ka, B.ka + 1, --B.ka_len);
		return c;
	}
	con_flush();
	c = B.con->getch(B.con, timeout);
	return c;
}

/* a key: a byte, K_* for VT100 sequences, BAS_EOF or BAS_TIMEOUT */
static int con_key(int timeout)
{
	int c = con_getc(timeout), n = 0;

	if (c != 27)
		return c;
	c = con_getc(50);
	if (c != '[' && c != 'O')
		return c == BAS_TIMEOUT ? 27 : c;
	for (;;) {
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
	case '~':
		switch (n) {
		case 1: case 7: return K_HOME;
		case 4: case 8: return K_END;
		case 2: return K_INS;
		case 3: return K_DEL;
		}
	}
	return BAS_TIMEOUT;
}

/* Called between statements: looks for ^C every 50 ms on interactive
 * consoles, keeping other keys for INKEY$ and INPUT.
 */
static int poll_break(void)
{
	unsigned long now;
	int c;

	if (!B.tty)
		return 0;
	now = port_ms();
	if (now - B.brk_ms < 50)
		return 0;
	B.brk_ms = now;
	port_yield();
	con_flush();
	while ((c = B.con->getch(B.con, 0)) >= 0) {
		if (c == 3) {
			B.ka_len = 0;
			return 1;
		}
		if (B.ka_len < sizeof(B.ka))
			B.ka[B.ka_len++] = c;
	}
	return 0;
}

/* Reads a line into B.lbuf after what is already displayed. Returns its
 * length, -1 at end of file, -2 if cancelled with ^C.
 */
static int con_line(void)
{
	int n = 0, c;

	for (;;) {
		c = con_key(-1);
		if (c == BAS_EOF) {
			if (!n)
				return -1;
			c = '\r';
		}
		if (c == '\r' || c == '\n') {
			if (B.tty)
				con_putc('\n');
			B.lbuf[n] = 0;
			return n;
		}
		if (c == 3) {
			outs("^C\n", 3);
			return -2;
		}
		if ((c == 8 || c == 127) && n) {
			n--;
			if (B.tty)
				outs("\b \b", 3);
		} else if (c >= ' ' && c < 256 && c != 127 && n < LINE_MAX) {
			B.lbuf[n++] = c;
			if (B.tty)
				con_putc(c);
		}
	}
}

static void con_init(void)
{
	B.tty = !!(B.con->flags & BAS_STREAM_TTY);
	B.cx = B.cy = 0;
	B.cols = BAS_COLS;
	B.rows = BAS_ROWS;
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
		outc(*s++);
}

static void out_nl(void)
{
	outc('\n');
}

static void out_str(const char *s)
{
	outs(s, strlen(s));
}

/* ---- screen control ---- */

static void con_esc(const char *s)
{
	if (B.tty)
		con_raw(s, strlen(s));
}

static void con_cls(void)
{
	con_esc("\x1b[H\x1b[J");
	B.cx = B.cy = 0;
}

static void con_locate(int r, int c)
{
	char buf[16], *p = buf;

	B.cy = r;
	B.cx = c;
	*p++ = 27;
	*p++ = '[';
	p += fmt_uint(p, r + 1, 10);
	*p++ = ';';
	p += fmt_uint(p, c + 1, 10);
	*p++ = 'H';
	*p = 0;
	con_esc(buf);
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

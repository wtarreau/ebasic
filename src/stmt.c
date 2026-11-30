/* SPDX-License-Identifier: MIT */
/*
 * ebasic - statements, the run loop, errors and the direct mode.
 *
 * The program is executed from its tokenized text. B.tp walks the current
 * line B.line. The direct mode line is a record placed at the top of the
 * arena with line number 65535, followed by an empty record, so that it is
 * executed exactly like a program line (GOTO from it simply continues in
 * the program).
 */

#define DLINE 262   /* room for the direct line at the top of the arena */

static const uint8_t endrec[2];

/* packed "<code><message>\0" */
static const char errmsg[] =
	"\1NEXT without FOR\0\2Syntax error\0\3RETURN without GOSUB\0"
	"\4Out of DATA\0\5Illegal function call\0\6Overflow\0\7Out of memory\0"
	"\10Undefined line number\0\11Subscript out of range\0"
	"\12Duplicate Definition\0\13Division by zero\0\14Illegal direct\0"
	"\15Type mismatch\0\16Out of string space\0\17String too long\0"
	"\20String formula too complex\0\21Can't continue\0"
	"\22Undefined user function\0\23No RESUME\0\24RESUME without error\0"
	"\27Line buffer overflow\0\30Device Timeout\0\32FOR without NEXT\0"
	"\35WHILE without WEND\0\36WEND without WHILE\0\64Bad file number\0\65File not found\0"
	"\66Bad file mode\0\67File already open\0\71Device I/O Error\0"
	"\72File already exists\0\75Disk full\0\76Input past end\0"
	"\100Bad file name\0\102Direct statement in file\0\103Too many files\0"
	"\104Device unavailable\0\106Permission Denied\0\113Path/File access error\0\114Path not found\0\120Device in use\0";

static int in_prog(void)
{
	return B.line >= B.mem && B.line < B.mem + B.prog_end - 1;
}

static void out_uint(unsigned n)
{
	char buf[12];

	outs(buf, fmt_uint(buf, n, 10));
}

/* " in 120" for program lines */
static void out_in(void)
{
	if (in_prog()) {
		out_str(" in ");
		out_uint(rd16(B.line + 1));
	}
	out_nl();
}

static void line_start(void)
{
	B.och = 0;
	if (B.cx)
		out_nl();
}

static void stop_run(void)
{
	B.line = B.tp = (uint8_t *)endrec;
}

static void err(int code)
{
	const char *m = errmsg;

	B.err = code;
	B.erl = in_prog() ? rd16(B.line + 1) : 65535;
	B.sp = B.depth = 0;
	if (B.running && B.onerr && !B.in_err && in_prog()) {
		uint8_t *p = find_line(B.onerr);

		if (*p && rd16(p + 1) == B.onerr) {
			B.in_err = 1;
			B.err_line = B.line;
			B.err_stmt = B.stmt;
			B.line = p;
			B.tp = p + 3;
			B.sep = 0;
			LONGJMP(B.rj);
		}
	}
	if (B.tf.h) {
		port_fs_close(B.tf.h);
		B.tf.h = NULL;
	}
	if (code == E_SYNTAX && in_prog())
		B.edit = B.line;
	line_start();
	while (*m && *m != code)
		m += strlen(m) + 1;
	out_str(*m ? m + 1 : "Unprintable error");
	out_in();
	B.running = B.in_err = 0;
	B.cont_line = NULL;
	LONGJMP(B.jb);
}

static void do_break(void)
{
	line_start();
	out_str("Break");
	if (in_prog()) {
		B.cont_line = B.line;
		B.cont_tp = B.stmt;
	}
	out_in();
	stop_run();
}

/* ---- text helpers ---- */

static unsigned linenum(void)
{
	unsigned n = 0;

	if (!is_digit(peek()))
		err(E_SYNTAX);
	while (is_digit(*B.tp)) {
		n = n * 10 + *B.tp++ - '0';
		if (n > LMAX)
			err(E_SYNTAX);
	}
	return n;
}

static void jump(unsigned n)
{
	B.line = goto_line(n);
	B.tp = B.line + 3;
	B.sep = 0;
}

/* skips to the end of the statement */
static void skip_stmt(void)
{
	int c;

	while ((c = *B.tp) && c != ':') {
		B.tp++;
		if (c == '"')
			while (*B.tp && *B.tp++ != '"')
				;
	}
}

static void next_line(int code)
{
	B.line += *B.line;
	if (!*B.line)
		err(code);
	B.tp = B.line + 3;
}

/* Skips to after the <close> token matching an <open> one (FOR/NEXT,
 * WHILE/WEND), across lines. For NEXT, "NEXT J,I" closes two levels and
 * B.tp is left on the variable of the level found.
 */
static void skip_block(int open, int close, int code)
{
	uint8_t *p;
	int d = 1, c;

	for (;;) {
		c = *B.tp++;
		if (!c || c == '\'' || c == T_REM) {
			next_line(code);
		} else if (c == '"' || c == T_DATA) {
			B.tp--;
			if (c == T_DATA)
				B.tp++;
			skip_stmt();
		} else if (c == open)
			d++;
		else if (c == close) {
			while (--d) {
				if (close != T_NEXT)
					break;
				p = B.tp;
				while (*p == ' ')
					p++;
				while (is_alnum(*p) || *p == '.' || *p == '$' || *p == '%' || *p == '!' || *p == '#')
					p++;
				if (*p != ',')
					break;
				B.tp = p + 1;
			}
			if (!d)
				return;
		}
	}
}

/* ---- control stack ---- */

static struct cse *cs_push(int type)
{
	struct cse *e;

	if (B.csp >= BAS_CSTACK)
		err(E_MEM);
	e = &B.cs[B.csp++];
	e->type = type;
	e->vt = 0;
	e->tp = B.tp;
	e->line = B.line;
	return e;
}

static int for_done(const struct cse *e)
{
	if (e->vt == T_INT)
		return e->step.i >= 0 ? e->var->i > e->lim.i : e->var->i < e->lim.i;
	return e->step.f >= 0 ? e->var->f > e->lim.f : e->var->f < e->lim.f;
}

static void st_next(void);

static void st_for(void)
{
	struct cse *e;
	union slot *v, lim, step;
	int t, i;

	v = var_ref(1, &t);
	if (t == T_STR)
		err(E_TYPE);
	expect('=');
	expr();
	assign(v, t);
	expect(T_TO);
	expr();
	push_int(1);
	if (accept(T_STEP)) {
		B.sp--;
		expr();
	}
	/* converts the limit and step to the variable's type */
	assign(&step, t);
	assign(&lim, t);
	/* a FOR on the same variable replaces the previous one */
	for (i = B.csp - 1; i >= 0; i--)
		if (B.cs[i].type == CS_FOR && B.cs[i].var == v)
			B.csp = i;
	e = cs_push(CS_FOR);
	e->var = v;
	e->vt = t;
	e->lim = lim;
	e->step = step;
	if (for_done(e)) {
		B.csp--;
		skip_block(T_FOR, T_NEXT, E_FORNEXT);
		/* past our variable in the NEXT list */
		if (is_alpha(peek()))
			var_ref(0, &t);
		if (accept(','))
			st_next();
	}
}

static void st_next(void)
{
	union slot *v;
	struct cse *e;
	int t, i;

	do {
		v = NULL;
		if (is_alpha(peek()))
			v = var_ref(0, &t);
		for (i = B.csp - 1; i >= 0 && B.cs[i].type == CS_FOR; i--)
			if (!v || B.cs[i].var == v)
				break;
		if (i < 0 || B.cs[i].type != CS_FOR)
			err(E_NEXT);
		B.csp = i + 1;
		e = &B.cs[i];
		v = e->var;
		if (e->vt == T_INT) {
			if (__builtin_add_overflow(v->i, e->step.i, &v->i))
				err(E_OV);
		} else
			v->f += e->step.f;
		if (!for_done(e)) {
			B.tp = e->tp;
			B.line = e->line;
			return;
		}
		B.csp = i;
	} while (accept(','));
}

/* ---- PRINT, INPUT ---- */

static int out_col(void)
{
	return B.och ? och_file()->col : B.cx;
}

static void print_val(void)
{
	struct val *v = top();
	char buf[32], *p;
	unsigned n;

	if (TYPE(v->t) == T_STR) {
		p = (char *)top_str(&n);
		outs(p, n);
	} else {
		n = v->t == T_INT ? fmt_int(buf, v->v.i) : fmt_num(buf, v->v.f);
		if (*buf != '-')
			outc(' ');
		outs(buf, n);
		outc(' ');
	}
	B.sp--;
}

#if BAS_USING
/* PRINT USING numeric field: [+][**|$$|**$]#[#,]...[.#...][^^^^][+|-] */
struct nfmt {
	int8_t plus, trail, star, dollar, comma, expo, before, after;
};

/* parses a numeric field, returns its length or 0 */
static int num_field(const uint8_t *f, int n, struct nfmt *s)
{
	int i = 0;

	memset(s, 0, sizeof(*s));
	s->after = -1;
	if (n > 1 && *f == '+')
		s->plus = i = 1;
	if (i + 1 < n && f[i] == '*' && f[i + 1] == '*') {
		s->star = 1;
		s->before = 2;
		i += 2;
		if (i < n && f[i] == '$')
			s->dollar = 1, i++;
	} else if (i + 1 < n && f[i] == '$' && f[i + 1] == '$') {
		s->dollar = s->before = 1;
		i += 2;
	}
	for (; i < n && (f[i] == '#' || (f[i] == ',' && s->before)); i++) {
		s->comma |= f[i] == ',';
		s->before++;
	}
	if (i < n && f[i] == '.' && (s->before || (i + 1 < n && f[i + 1] == '#')))
		for (s->after = 0, i++; i < n && f[i] == '#'; i++)
			s->after++;
	if (!s->before && s->after <= 0)
		return 0;
	if (i + 3 < n && !memcmp(f + i, "^^^^", 4))
		s->expo = 1, i += 4;
	if (!s->plus && i < n && (f[i] == '+' || f[i] == '-'))
		s->trail = f[i++];
	return i;
}

/* string field: '!', '&' or '\  \', returns its length or 0, sets width */
static int str_field(const uint8_t *f, int n, int *w)
{
	int i = 1;

	if (*f == '!' || *f == '&') {
		*w = *f == '!' ? 1 : 255;
		return 1;
	}
	if (*f != '\\')
		return 0;
	while (i < n && f[i] == ' ')
		i++;
	if (i == n || f[i] != '\\')
		return 0;
	*w = i + 1;
	return i + 1;
}

static void using_num(const struct nfmt *s, num x)
{
	char d[24], o[48], *p = o + sizeof(o);
	int neg = x < 0, nd = 0, b = s->before, e = 0, i, w;
	mant_t m;

	if (neg)
		x = -x;
	if (!s->plus && !s->trail && (neg || s->expo))
		b--;        /* the sign takes a digit position */
	if (s->expo && x != 0) {
		/* b digits before the point */
		e = ilog10(x) - (b - 1);
		x = scale10(x, -e);
	}
	x = scale10(x, s->after > 0 ? s->after : 0) + (num)0.5;
	if (x >= (num)((mant_t)-1 / 2))
		x = 0, b = -1;  /* does not fit: '%' */
	m = (mant_t)x;
	if (s->expo && m >= (mant_t)pow10i(b + (s->after > 0 ? s->after : 0)))
		m /= 10, e++;
	if (s->expo) {
		*--p = '0' + (e < 0 ? -e : e) % 10;
		*--p = '0' + (e < 0 ? -e : e) / 10 % 10;
		*--p = e < 0 ? '-' : '+';
		*--p = 'E';
	}
	if (s->trail)
		*--p = neg ? '-' : s->trail == '+' ? '+' : ' ';
	do {
		d[nd++] = '0' + m % 10;
		m /= 10;
	} while (m || nd <= s->after);
	for (i = 0; i < nd; i++) {
		e = i - (s->after > 0 ? s->after : 0);    /* integer digit index */
		if (!e && s->after >= 0)
			*--p = '.';
		if (s->comma && e > 0 && e % 3 == 0)
			*--p = ',';
		*--p = d[i];
	}
	if (s->after == nd)
		*--p = '.';
	if (s->dollar)
		*--p = '$';
	if (s->plus || (neg && !s->trail))
		*--p = neg ? '-' : '+';
	w = s->before + s->dollar + s->plus + !!s->trail + (s->after >= 0 ? s->after + 1 : 0) + 4 * s->expo;
	i = o + sizeof(o) - p;
	if (b < 0 || i > w)
		outc('%');
	for (; i < w; i++)
		outc(s->star ? '*' : ' ');
	outs(p, o + sizeof(o) - p);
}

/* PRINT USING fmt$; items: the format is reused for all the items */
static int print_using(void)
{
	struct nfmt s;
	unsigned flen, len;
	int fs, pos = 0, any = 0, n, w = 0, c = 0;
	uint8_t *f;

	expr();
	top_str(&flen);
	fs = B.sp - 1;
	expect(';');
	for (;;) {
		f = B.mem + B.vs[fs].v.s.off;
		while (pos < (int)flen) {
			if (f[pos] == '_' && pos + 1 < (int)flen) {
				outc(f[pos + 1]);
				pos += 2;
				continue;
			}
			if (num_field(f + pos, flen - pos, &s) || str_field(f + pos, flen - pos, &w))
				break;
			outc(f[pos++]);
		}
		if (eos(peek()))
			break;
		if (pos >= (int)flen) {
			if (!any)
				err(E_FUNC);
			pos = any = 0;
			continue;
		}
		any = 1;
		n = num_field(f + pos, flen - pos, &s);
		if (!n)
			n = str_field(f + pos, flen - pos, &w);
		pos += n;
		expr();
		if (TYPE(top()->t) == T_STR) {
			if (s.before || s.after >= 0)
				err(E_TYPE);
			f = top_str(&len);
			outs((char *)f, len < (unsigned)w ? len : (unsigned)w);
			for (; w != 255 && (int)len < w; len++)
				outc(' ');
		} else {
			if (!s.before && s.after < 0)
				err(E_TYPE);
			using_num(&s, to_num(top()));
		}
		B.sp--;
		c = peek();
		if (c == ',' || c == ';')
			B.tp++;
	}
	B.sp--;
	return c != ',' && c != ';';
}
#endif

static void st_print(void)
{
	int c, nl = 1, n;

	if (accept('#')) {
		file_out(eval_int());
		expect(',');
	}
#if BAS_USING
	if (accept(T_USING)) {
		if (print_using())
			out_nl();
		B.och = 0;
		return;
	}
#endif
	for (;;) {
		c = peek();
		if (eos(c))
			break;
		nl = 0;
		B.tp++;
		if (c == ';')
			continue;
		if (c == ',') {
			do
				outc(' ');
			while (out_col() % 14);
			continue;
		}
		nl = 1;
		if (c == T_TAB || c == T_SPC) {
			expect('(');
			n = eval_range(0, 255);
			expect(')');
			if (c == T_TAB && out_col() > --n)
				out_nl();
			while (c == T_TAB ? out_col() < n : n-- > 0)
				outc(' ');
			continue;
		}
		B.tp--;
		expr();
		print_val();
	}
	if (nl)
		out_nl();
	B.och = 0;
}

/* Parses one item of an INPUT line, a DATA statement or a file into the
 * value stack: a quoted or unquoted string, or a number (an empty one is
 * 0). Returns 0 if the item is followed by something else than <stop>,
 * ',' or the end.
 */
static int parse_item(const uint8_t **pp, int t, int stop)
{
	const uint8_t *p = *pp, *q;
	struct val *v;
	int n, neg;

	while (*p == ' ')
		p++;
	if (t == T_STR) {
		if (*p == '"') {
			q = ++p;
			while (*p && *p != '"')
				p++;
			n = p - q;
			if (*p)
				p++;
		} else {
			q = p;
			while (*p && *p != ',' && *p != stop)
				p++;
			for (n = p - q; n && q[n - 1] == ' '; n--)
				;
		}
		push_bytes(q, n);
	} else {
		neg = *p == '-';
		if (*p == '-' || *p == '+')
			p++;
		v = push(T_INT);
		v->v.i = 0;
		parse_num(&p, v);
		if (neg) {
			if (v->t == T_INT)
				v->v.i = -v->v.i;
			else
				v->v.f = -v->v.f;
		}
	}
	while (*p == ' ')
		p++;
	*pp = p;
	return !*p || *p == ',' || *p == stop;
}

/* reads a line from the console for INPUT, ^C breaks the program */
static int input_line(void)
{
	int n = con_line();

	if (n == -1)
		err(E_PASTEND);
	if (n == -2) {
		do_break();
		B.sep = 0;
	}
	return n;
}

/* INPUT [;]["prompt";|,] vars and LINE INPUT [;]["prompt";] var */
static void st_input(int line)
{
	const uint8_t *p, *prompt = NULL;
	uint8_t *vars;
	union slot *v;
	int t, qm = !line, plen = 0, ok, more;

	if (accept('#')) {
		file_input(line);
		return;
	}
	accept(';');
	if (peek() == '"') {
		prompt = ++B.tp;
		while (*B.tp && *B.tp != '"')
			B.tp++;
		plen = B.tp - prompt;
		if (*B.tp)
			B.tp++;
		if (accept(','))
			qm = 0;
		else
			expect(';');
	}
	vars = B.tp;
	for (;;) {
		outs((const char *)prompt, plen);
		if (qm)
			outs("? ", 2);
		if (input_line() < 0)
			return;
		B.tp = vars;
		p = (const uint8_t *)B.lbuf;
		if (line) {
			v = var_ref(1, &t);
			if (t != T_STR)
				err(E_TYPE);
			push_bytes(p, strlen(B.lbuf));
			assign(v, t);
			return;
		}
		do {
			v = var_ref(1, &t);
			ok = parse_item(&p, t, 0);
			if (!ok) {
				B.sp--;
				break;
			}
			assign(v, t);
			more = accept(',');
			if (*p == ',')
				p++;
			else if (more)
				ok = 0;
		} while (ok && more);
		if (ok && !*p)
			return;
		out_str("?Redo from start\n");
	}
}

/* ---- DATA ---- */

static void st_read(void)
{
	union slot *v;
	uint8_t *save;
	int t, c;

	do {
		v = var_ref(1, &t);
		save = B.tp;
		/* looks for the next item */
		B.tp = B.data_tp ? B.data_tp : B.data_line + 3;
		while (!B.data_in) {
			if (!*B.data_line)
				err(E_DATA);
			c = *B.tp++;
			if (c == '"') {
				while (*B.tp && *B.tp++ != '"')
					;
			} else if (!c || c == T_REM || c == '\'') {
				B.data_line += *B.data_line;
				B.tp = B.data_line + 3;
			} else if (c == T_DATA)
				B.data_in = 1;
		}
		if (!parse_item((const uint8_t **)&B.tp, t, ':'))
			err(E_SYNTAX);
		if (!accept(','))
			B.data_in = 0;
		B.data_tp = B.tp;
		B.tp = save;
		assign(v, t);
	} while (accept(','));
}

static void st_restore(void)
{
	B.data_line = is_digit(peek()) ? find_line(linenum()) : B.mem;
	B.data_tp = NULL;
	B.data_in = 0;
}

/* ---- program lines ---- */

/* [a][-[b]] */
static void get_range(unsigned *a, unsigned *b)
{
	*a = 0;
	*b = LMAX;
	if (is_digit(peek()))
		*a = *b = linenum();
	if (accept('-'))
		*b = is_digit(peek()) ? linenum() : LMAX;
}

static void st_list(void)
{
	unsigned a, b;
	uint8_t *p;

	get_range(&a, &b);
	for (p = find_line(a); *p && rd16(p + 1) <= b; p += *p) {
		list_line(p);
		if (poll_break())
			break;
	}
}

/* ---- extensions: the core's statements without keyword (the tokens
 * are all taken), then the port's
 */
/* TYPE "name": shows a text file, UTF-8 sequences converted, other
 * control characters than line ends and tabs as '.', ^C stops
 */
static void x_type(int func)
{
	char name[FNAME_MAX];
	struct bfile f;
	int c, d;

	if (func)
		err(E_SYNTAX);
	file_name(name, 0);
	if (!bas_arg_end())
		err(E_SYNTAX);
	f.h = NULL;
	file_open(&f, name, 'I');
	line_start();
	while ((c = file_getc(&f)) >= 0) {
		if (c == '\n') {
			out_nl();
			if (bas_break()) {
				file_close(&f);
				LONGJMP(B.jb);
			}
			continue;
		}
#if BAS_CHARSET && BAS_FILE_UTF8
		/* UTF-8 when a continuation byte follows, else CP437 */
		if (c >= 0xc2 && c < 0xf0) {
			d = file_getc(&f);
			if (d >= 0)
				f.pos--;
			if ((d & 0xc0) == 0x80)
				c = utf8_in(c, file_getc_v, &f);
		}
#endif
		if (c == '\r')
			continue;
		con_putc(c < 0x20 && c != '\t' ? '.' : c);
	}
	file_close(&f);
	line_start();
	(void)d;
}

static int copy_dir_cb(void *arg, const char *name, long size)
{
	(void)arg;
	(void)name;
	(void)size;
	return 1;
}

/* COPY "src", "dst": copies a file, possibly to another device; dst
 * may be a device or a directory ("SD:", "RAM:", "dir/"), the file then
 * keeping its name. An existing dst is replaced; ^C stops.
 */
static void x_copy(int func)
{
	char src[FNAME_MAX], dst[FNAME_MAX], *b;
	void *in, *out;
	unsigned size, n;
	int r;

	if (func)
		err(E_SYNTAX);
	file_name(src, 0);
	if (!bas_arg_next())
		err(E_SYNTAX);
	file_name(dst, 0);
	if (!bas_arg_end())
		err(E_SYNTAX);
	n = strlen(dst);
	/* a device, a directory: the source's name in it */
	if (!n || dst[n - 1] == ':' || dst[n - 1] == '/' || port_fs_list(dst, copy_dir_cb, NULL) >= 0) {
		b = base_name(src);
		if (n && dst[n - 1] != ':' && dst[n - 1] != '/')
			dst[n++] = '/';
		if (n + strlen(b) >= sizeof(dst))
			err(E_FNAME);
		strcpy(dst + n, b);
	}
	/* the same file (devices may ignore the case) would be truncated */
	for (n = 0; src[n] && (src[n] | 32) == (dst[n] | 32); n++)
		;
	if (src[n] == dst[n])
		err(E_EXISTS);
	size = mem_free() >= 4096 + 512 ? 4096 : 512;
	need(size);
	in = port_fs_open(src, "r");
	if (!in)
		err(E_NOFILE);
	out = port_fs_open(dst, "w");
	if (!out) {
		port_fs_close(in);
		err(E_FNAME);
	}
	for (;;) {
		r = port_fs_read(in, B.mem + B.arr_end, size);
		if (r > 0 && port_fs_write(out, B.mem + B.arr_end, r) != r)
			r = -E_DISKFULL;
		else if (r > 0 && poll_break())
			r = -1000;
		if (r <= 0)
			break;
	}
	port_fs_close(in);
	port_fs_close(out);
	if (r < 0) {
		/* no partial copy left behind */
		port_fs_remove(dst);
		if (r == -1000) {
			do_break();
			LONGJMP(B.jb);
		}
		err(r == -E_DISKFULL ? E_DISKFULL : E_IO);
	}
}

/* CHDIR "dir": the directory of the names without device nor '/', and
 * of FILES; "SD:", "FLASH:"... change the device too. CHDIR alone shows
 * it.
 */
static void x_chdir(int func)
{
	char dir[FNAME_MAX];
	int n;

	if (func)
		err(E_SYNTAX);
	if (bas_arg_end()) {
		line_start();
		out_str(*B.cwd ? B.cwd : "/");
		out_nl();
		return;
	}
	file_name(dir, 0);
	if (!bas_arg_end())
		err(E_SYNTAX);
	n = strlen(dir);
	if (n && dir[n - 1] == '/')
		dir[--n] = 0;
	if (port_fs_list(dir, copy_dir_cb, NULL) < 0)
		err(E_PATH);
	strcpy(B.cwd, dir);
}

/* VERSION shows the interpreter's version, VERSION$ returns it */
static void x_version(int func)
{
	if (func) {
		bas_ret_str(BAS_VERSION, strlen(BAS_VERSION));
		return;
	}
	if (!bas_arg_end())
		err(E_SYNTAX);
	line_start();
	out_str("ebasic " BAS_VERSION "\n");
}

/* ENVIRON "NAME=value" sets a variable of the environment ("NAME="
 * removes it), as in GW-BASIC; TZ gives the time zone of DATE$ and
 * TIME$. ENVIRON$("NAME") returns it, "" when not set.
 */
static void x_environ(int func)
{
	char s[256], *eq;
	const char *v;

	if (bas_arg_str(s, sizeof(s)) <= 0)
		err(E_FUNC);
	if (func) {
		v = port_getenv(s);
		bas_ret_str(v ? v : "", v ? strlen(v) : 0);
		return;
	}
	eq = strchr(s, '=');
	if (!eq || eq == s)
		err(E_FUNC);
	*eq++ = 0;
	if (port_setenv(s, eq) < 0)
		err(E_FUNC);
}

/* days since 1970-01-01 of a date, and back (Howard Hinnant's
 * algorithms)
 */
static long days_from(int y, int m, int d)
{
	long era;
	unsigned yoe, doy;

	y -= m <= 2;
	era = (y >= 0 ? y : y - 399) / 400;
	yoe = y - era * 400;
	doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

static void days_to(long z, int *v)
{
	long era;
	unsigned doe, yoe, doy, mp;

	z += 719468;
	era = (z >= 0 ? z : z - 146096) / 146097;
	doe = z - era * 146097;
	yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	mp = (5 * doy + 2) / 153;
	v[1] = doy - (153 * mp + 2) / 5 + 1;
	v[0] = mp < 10 ? mp + 3 : mp - 9;
	v[2] = yoe + era * 400 + (v[0] <= 2);
}

/* the up to 3 numbers of s separated by one of seps: their count, or 0
 * if something else is there
 */
static int date_fields(const char *s, const char *seps, int *v)
{
	int n = 0, d;

	while (*s == ' ')
		s++;
	while (n < 3) {
		for (d = 0, v[n] = 0; is_digit(*s) && d < 4; d++)
			v[n] = v[n] * 10 + *s++ - '0';
		if (!d)
			return 0;
		n++;
		if (!*s || !strchr(seps, *s))
			break;
		s++;
	}
	while (*s == ' ')
		s++;
	return *s ? 0 : n;
}

/* DATE$ = "MM-DD-YY[YY]" (or with /), TIME$ = "HH[:MM[:SS]]": the
 * port's clock set, as in GW-BASIC; years 0 to 79 are 2000 to 2079
 */
static void set_date_time(int date)
{
	char s[24];
	int v[3] = { 0, 0, 0 }, n;
	long long t = port_time();
	long z = (long)(t / 86400);

	expect('=');
	bas_arg_str(s, sizeof(s));
	if (date) {
		n = date_fields(s, "-/", v);
		if (v[2] < 100)
			v[2] += v[2] < 80 ? 2000 : 1900;
		if (n != 3 || v[0] < 1 || v[0] > 12 || v[1] < 1 || v[1] > 31 || v[2] < 1970 ||
		    v[2] > 2099)
			err(E_FUNC);
		z = days_from(v[2], v[0], v[1]);
		t = z * 86400LL + t % 86400;
	} else {
		n = date_fields(s, ":", v);
		if (!n || v[0] > 23 || v[1] > 59 || v[2] > 59)
			err(E_FUNC);
		t = z * 86400LL + v[0] * 3600L + v[1] * 60 + v[2];
	}
	if (port_set_time(t) < 0)
		err(E_FUNC);
}

/* DATE$ ("MM-DD-YYYY") and TIME$ ("HH:MM:SS") of the port's clock in
 * local time, as in GW-BASIC
 */
static void date_time(int func, int date)
{
	long long t;
	int v[3], i;
	char b[10], *p = b;

	if (!func) {
		set_date_time(date);
		return;
	}
	t = port_time();
	if (date)
		days_to((long)(t / 86400), v);
	else {
		v[0] = t % 86400 / 3600;
		v[1] = t % 3600 / 60;
		v[2] = t % 60;
	}
	for (i = 0; i < 3; i++) {
		if (i)
			*p++ = date ? '-' : ':';
		if (date && i == 2) {
			*p++ = '0' + v[i] / 1000 % 10;
			*p++ = '0' + v[i] / 100 % 10;
		}
		*p++ = '0' + v[i] / 10 % 10;
		*p++ = '0' + v[i] % 10;
	}
	bas_ret_str(b, p - b);
}

static void x_date(int func)
{
	date_time(func, 1);
}

static void x_time(int func)
{
	date_time(func, 0);
}

/* the directory named by the statement's argument, without final '/' */
static void dir_arg(char *dir)
{
	int n;

	file_name(dir, 0);
	if (!bas_arg_end())
		err(E_SYNTAX);
	n = strlen(dir);
	if (n && dir[n - 1] == '/')
		dir[--n] = 0;
}

/* MKDIR "dir": "Path/File access error" if it exists, "Path not found"
 * if its parent does not (or the device has no directories)
 */
static void x_mkdir(int func)
{
	char dir[FNAME_MAX];
	void *h;

	if (func)
		err(E_SYNTAX);
	dir_arg(dir);
	h = port_fs_open(dir, "r");
	if (h)
		port_fs_close(h);
	if (h || port_fs_list(dir, copy_dir_cb, NULL) >= 0)
		err(E_PATHACC);
	if (port_fs_mkdir(dir))
		err(E_PATH);
}

/* RMDIR "dir": only an empty one, which must not hold the current
 * directory ("Path/File access error")
 */
static void x_rmdir(int func)
{
	char dir[FNAME_MAX];
	int n;

	if (func)
		err(E_SYNTAX);
	dir_arg(dir);
	if (port_fs_list(dir, copy_dir_cb, NULL) < 0)
		err(E_PATH);
	n = strlen(dir);
	if (!n || dir[n - 1] == ':' ||
	    (!strncmp(B.cwd, dir, n) && (!B.cwd[n] || B.cwd[n] == '/')))
		err(E_PATHACC);
	if (port_fs_rmdir(dir))
		err(E_PATHACC);
}

#if BAS_XMODEM
static void x_xrecv(int func)
{
	if (func)
		err(E_SYNTAX);
	st_xrecv();
}

static void x_xsend(int func)
{
	if (func)
		err(E_SYNTAX);
	st_xsend(0);
}

static void x_ysend(int func)
{
	if (func)
		err(E_SYNTAX);
	st_xsend(1);
}

#endif

static const struct bas_ext core_ext[] = {
	{ "TYPE", x_type, BAS_STMT }, { "COPY", x_copy, BAS_STMT },
	{ "CHDIR", x_chdir, BAS_STMT }, { "MKDIR", x_mkdir, BAS_STMT },
	{ "RMDIR", x_rmdir, BAS_STMT },
	{ "VERSION", x_version, BAS_STMT }, { "VERSION$", x_version, BAS_FUNC },
	{ "DATE$", x_date, BAS_FUNC }, { "TIME$", x_time, BAS_FUNC },
	{ "ENVIRON", x_environ, BAS_STMT }, { "ENVIRON$", x_environ, BAS_FUNC },
#if BAS_XMODEM
	{ "XRECV", x_xrecv, BAS_STMT }, { "XSEND", x_xsend, BAS_STMT },
	{ "YSEND", x_ysend, BAS_STMT },
#endif
#if BAS_NET
	NET_EXT
#endif
};
#define CORE_EXT (int)(sizeof(core_ext) / sizeof(core_ext[0]))

static int ext_count(void)
{
	return CORE_EXT + B.next;
}

static const struct bas_ext *ext_at(int i)
{
	return i < CORE_EXT ? &core_ext[i] : &B.ext[i - CORE_EXT];
}

/* HELP: the keywords of each group in alphabetical order */
static int help_group(int t, int g)
{
	return g == 0 ? t < T_ELSE : g == 1 ? t >= T_INKEYS || t == T_MIDS : t >= T_ELSE && t < T_INKEYS;
}

/* names in columns of 10 */
/* in columns of 10, at least one space apart (BRIGHTNESS fills one) */
static void help_name(const char *s)
{
	int col = B.cx ? (B.cx + 10) / 10 * 10 : 0;

	if (B.cx && col + 10 > B.cols)
		out_nl();
	else
		while (B.cx < col)
			outc(' ');
	out_str(s);
}

/* the extensions in the statements' group (0) or the functions' (1),
 * none in the others' (2)
 */
static int ext_group(const struct bas_ext *e, int g)
{
	if (g == 2)
		return 0;
	return e->kind == BAS_BOTH || e->kind == (g ? BAS_FUNC : BAS_STMT);
}

static void st_help(void)
{
	static const char *const title[] = { "Statements:", "Functions:", "Others:" };
	char last[12], cur[12], best[12];
	int g, t;

	for (g = 0; g < 3; g++) {
		line_start();
		out_str(title[g]);
		out_nl();
		for (*last = 0;; strcpy(last, best)) {
			*best = 0;
			/* the keywords, then the core's and the port's extensions */
			for (t = T_FIRST + 1; t < T_LAST + ext_count(); t++) {
				if (t < T_LAST)
					kw_copy(t, cur);
				else if (ext_group(ext_at(t - T_LAST), g))
					strcpy(cur, ext_at(t - T_LAST)->name);
				else
					continue;
				if ((t >= T_LAST || help_group(t, g)) && strcmp(cur, last) > 0 &&
				    (!*best || strcmp(cur, best) < 0))
					strcpy(best, cur);
			}
			if (!*best)
				break;
			help_name(best);
		}
	}
	line_start();
}

/* BAUDRATE [speed] */
static void st_baudrate(void)
{
	long v;
	int op = BAS_CTL_GET_SPEED;

	if (!eos(peek())) {
		v = eval_int();
		op = BAS_CTL_SET_SPEED;
		con_flush();
	}
	if (!B.con->ctl || B.con->ctl(B.con, op, &v) < 0)
		err(E_FUNC);
	if (op == BAS_CTL_GET_SPEED) {
		out_uint(v);
		out_nl();
	}
}

#if BAS_CHARSET
/* CHARSET ["CP437" | "LATIN1" | "UTF8"]: the terminal's character set */
static void st_charset(void)
{
	static const char names[] = "CP437\0LATIN1\0UTF8\0";
	const char *n = names;
	char buf[8];
	unsigned len, i;
	uint8_t *p;
	int cs = 0;

	/* after the detection done at the first use of the terminal */
	if (!B.cols)
		con_setup();
	if (eos(peek())) {
		for (cs = B.charset; cs--; n += strlen(n) + 1)
			;
		out_str(n);
		out_nl();
		return;
	}
	expr();
	p = top_str(&len);
	B.sp--;
	for (i = 0; i < len && i < sizeof(buf) - 1; i++)
		buf[i] = p[i] >= 'a' && p[i] <= 'z' ? p[i] - 32 : p[i];
	buf[i] = 0;
	for (; *n && strcmp(n, buf); n += strlen(n) + 1)
		cs++;
	if (!*n || len >= sizeof(buf))
		err(E_FUNC);
	B.charset = cs;
	if (B.tty) {
		/* shows the screen in the new character set */
		con_esc("\x1b[H\x1b[J");
		redraw(0, 0, B.rows - 1);
		con_goto();
	}
}
#endif

/* DELETE [a][-[b]] */
static void st_delete(void)
{
	unsigned a, b;
	uint8_t *p, *q;

	if (eos(peek()))
		err(E_FUNC);
	get_range(&a, &b);
	p = find_line(a);
	for (q = p; *q && rd16(q + 1) <= b; q += *q)
		;
	/* a single line must exist */
	if (a == b && q == p)
		err(E_FUNC);
	memmove(p, q, B.mem + B.prog_end - q);
	B.prog_end -= q - p;
	clear_vars();
	stop_run();
}

/* RENUM: new number of line n when lines from <old> start at <nw> */
static unsigned renum_map(unsigned n, unsigned nw, unsigned old, unsigned inc, unsigned in)
{
	uint8_t *p;

	if (n < old || !n)
		return n;
	for (p = find_line(old); *p && rd16(p + 1) < n; p += *p)
		nw += inc;
	if (*p && rd16(p + 1) == n)
		return nw;
	out_str("Undefined line ");
	out_uint(n);
	out_str(" in ");
	out_uint(in);
	out_nl();
	return n;
}

/* RENUM [new][,[old][,inc]] */
static void st_renum(void)
{
	unsigned nw = 10, old = 0, inc = 10, n, ln, len, cnt = 0, ref;
	uint8_t *p, *q, *o;
	int c, quote;

	if (is_digit(peek()))
		nw = linenum();
	if (accept(',')) {
		if (is_digit(peek()))
			old = linenum();
		if (accept(','))
			inc = linenum();
	}
	/* the order of the lines must not change */
	for (p = B.mem, q = NULL; *p && rd16(p + 1) < old; p += *p)
		q = p;
	for (; *p; p += *p)
		cnt++;
	if (!inc || (q && rd16(q + 1) >= nw) || (cnt && nw + (cnt - 1) * (unsigned long)inc > LMAX))
		err(E_FUNC);
	/* references after GOTO, GOSUB, THEN, ELSE, RESTORE, RESUME, RUN */
	for (p = B.mem; *p; p += *p) {
		ln = rd16(p + 1);
		o = B.cbuf;
		quote = ref = 0;
		for (q = p + 3; (c = *q); ) {
			if (c == '"')
				quote ^= 1;
			if (!quote && (c == T_REM || c == '\'' || c == T_DATA)) {
				while (*q && (c != T_DATA || *q != ':'))
					*o++ = *q++;
				continue;
			}
			if (!quote && ref && is_digit(c)) {
				for (n = 0; is_digit(*q); q++)
					n = n * 10 + *q - '0';
				o += fmt_uint((char *)o, renum_map(n, nw, old, inc, ln), 10);
				continue;
			}
			if (!quote && c >= 0x80)
				ref = c == T_GOTO || c == T_GOSUB || c == T_THEN || c == T_ELSE ||
				      c == T_RESTORE || c == T_RESUME || c == T_RUN;
			else if (c != ' ' && c != ',')
				ref = 0;
			*o++ = *q++;
			if (o >= B.cbuf + LINE_MAX - 6)
				err(E_LBUF);
		}
		len = o - B.cbuf;
		if (len != (unsigned)*p - 4 || memcmp(B.cbuf, p + 3, len)) {
			store_line(ln, B.cbuf, len);
			p = find_line(ln);
		}
	}
	for (p = find_line(old); *p; p += *p, nw += inc) {
		p[1] = nw;
		p[2] = nw >> 8;
	}
	clear_vars();
	stop_run();
}

/* ---- the run loop ---- */

static void st_run(void)
{
	unsigned n = 0;

	if (peek() == '"') {
		st_load(1);
		return;
	}
	if (is_digit(peek()))
		n = linenum();
	clear_vars();
	files_close();
	B.line = n ? goto_line(n) : B.mem;
	B.tp = B.line + 3;
	B.sep = 0;
	if (!*B.line)
		stop_run();
}

static void st_if(void)
{
	int c, d = 0, cond;

	expr();
	cond = pop_num() != 0;
	c = peek();
	if (c != T_THEN && c != T_GOTO)
		err(E_SYNTAX);
	B.tp++;
	if (!cond) {
		/* looks for the matching ELSE on the line */
		for (;;) {
			c = *B.tp;
			if (!c)
				return;
			B.tp++;
			if (c == '"') {
				while (*B.tp && *B.tp++ != '"')
					;
			} else if (c == T_REM || c == '\'') {
				B.tp--;
				return;
			} else if (c == T_IF)
				d++;
			else if (c == T_ELSE && !d--)
				break;
		}
	}
	B.sep = 0;
	if (is_digit(peek()))
		jump(linenum());
}

/* ---- event trapping: ON TIMER(s) / ON HTTPD(port [, #n]) / ON KEY(n) /
 * ON PIN(n [, edge]) GOSUB line ----
 *
 * As in GW-BASIC, ON ... GOSUB names the handler, TIMER ON (HTTPD ON)
 * enables it, STOP holds the events until ON, OFF ignores them. An event
 * is held while its handler runs, and RETURN re-arms it. Events are
 * looked for every 10 ms between statements (SLEEP ends for one) and,
 * unlike GW-BASIC, at the prompt too: a program may set them up and end,
 * leaving the machine serving. RUN, CLEAR, NEW and editing the program
 * turn them off, like the variables.
 *
 * KEY 1 to 10 are F1 to F10, 11 to 14 the arrows up, left, right, down,
 * 15 to 20 characters given by KEY n, c$; they are trapped only while a
 * program runs (the prompt keeps them for editing), taken from what the
 * break poll collected, so that INKEY$ does not see them. PIN events
 * come from the port's edge latches; the edges seen while their handler
 * runs are dropped, a button's bounces with them.
 */

static void ev_any_set(void)
{
	int i;

	B.ev_any = B.ev_keys = 0;
	for (i = 0; i < EV_N; i++)
		if (B.ev[i].line) {
			B.ev_any = 1;
			if (i >= EV_KEY && i < EV_KEY + EV_KEYS)
				B.ev_keys = 1;
		}
}

static void ev_reset(void)
{
	int i;

	for (i = EV_PIN; i < EV_N; i++)
		if (B.ev[i].line)
			port_pin_unwatch(B.ev[i].pin);
	memset(B.ev, 0, sizeof(B.ev));
	B.ev_any = B.ev_keys = 0;
#if BAS_NET
	net_httpd_reset();
#endif
}

/* KEY n (0-based) has a handler, not OFF, and a program runs */
static int ev_key_trapped(int n)
{
	struct bev *e = &B.ev[EV_KEY + n];

	return B.running && e->line && e->state != EVS_OFF;
}

/* the KEY (0-based) of the VT100 sequence at p (n bytes), its length in
 * *len; -1 if none, -2 if cut
 */
static int ev_seq(const uint8_t *p, int n, int *len)
{
	int i = 2, v = 0;

	if (n < 3)
		return -2;
	if (p[1] != '[' && p[1] != 'O')
		return -1;
	/* the Linux console's F1 to F5: ESC [ [ A to E */
	if (p[1] == '[' && p[2] == '[') {
		if (n < 4)
			return -2;
		*len = 4;
		return p[3] >= 'A' && p[3] <= 'E' ? p[3] - 'A' : -1;
	}
	for (; i < n && (is_digit(p[i]) || p[i] == ';'); i++)
		v = p[i] == ';' ? 0 : v * 10 + p[i] - '0';
	if (i == n)
		return -2;
	*len = i + 1;
	switch (p[i]) {
	case 'A': return 10;
	case 'D': return 11;
	case 'C': return 12;
	case 'B': return 13;
	case 'P': case 'Q': case 'R': case 'S':
		return p[i] - 'P';
	case '~':
		if (v >= 11 && v <= 21 && v != 16)
			return v - (v < 16 ? 11 : 12);
	}
	return -1;
}

/* the trapped keys taken out of those typed while running, the others
 * left for INKEY$ and INPUT in their order
 */
static void ev_keys(void)
{
	int i = 0, k, len, j;

	while (i < B.ka_len) {
		len = 1;
		k = -1;
		if (B.ka[i] == 27)
			k = ev_seq(B.ka + i, B.ka_len - i, &len);
		else
			for (j = 0; j < EV_KEYS - 14; j++)
				if (B.ukey[j] && B.ukey[j] == B.ka[i])
					k = 14 + j;
		if (k < 0 || !ev_key_trapped(k)) {
			i += k == -2 ? B.ka_len : len;
			continue;
		}
		memmove(B.ka + i, B.ka + i + len, B.ka_len - i - len);
		B.ka_len -= len;
		B.ev[EV_KEY + k].pending = 1;
	}
}

/* the event whose handler is to run now, -1 if none; the timer, the
 * network, the keys and the pins are looked at every 10 ms, or at once
 * after a RETURN
 */
static int ev_check(void)
{
	unsigned long now = port_ms();
	struct bev *e;
	int i;

	if (B.ev_now || now - B.ev_ms >= 10) {
		B.ev_ms = now;
		B.ev_now = 0;
		e = &B.ev[EV_TIMER];
		if (e->line && e->state != EVS_OFF && (long)(now - B.tm_next) >= 0) {
			/* late ones are not caught up */
			B.tm_next += B.tm_period;
			if ((long)(now - B.tm_next) >= 0)
				B.tm_next = now + B.tm_period;
			e->pending = 1;
		}
		for (i = EV_PIN; i < EV_N; i++) {
			e = &B.ev[i];
			/* asked even while busy: those edges are dropped */
			if (e->line && port_pin_edge(e->pin) && e->state != EVS_OFF && !e->busy)
				e->pending = 1;
		}
		if (B.ev_keys && B.running)
			ev_keys();
#if BAS_NET
		e = &B.ev[EV_HTTPD];
		if (e->line && e->state == EVS_ON && !e->busy && !e->pending && net_httpd_poll())
			e->pending = 1;
#endif
	}
	for (i = 0; i < EV_N; i++) {
		e = &B.ev[i];
		if (e->line && e->pending && e->state == EVS_ON && !e->busy)
			return i;
	}
	return -1;
}

/* its handler called like a GOSUB from the statement about to run (B.tp) */
static void ev_fire(int i)
{
	struct bev *e = &B.ev[i];
	uint8_t *p = find_line(e->line);

	e->pending = 0;
	if (!*p || rd16(p + 1) != e->line) {
		e->line = 0;
		ev_any_set();
#if BAS_NET
		if (i == EV_HTTPD)
			net_httpd_end();
#endif
		err(E_LINE);
	}
	cs_push(CS_GOSUB)->vt = 0x80 | i;
	e->busy = 1;
	B.line = p;
	B.tp = p + 3;
	B.sep = 0;
}

/* its handler returned, or its program stopped */
static void ev_done(int i)
{
	B.ev[i].busy = 0;
	/* a button's bounces during the handler */
	if (i >= EV_PIN)
		port_pin_edge(B.ev[i].pin);
#if BAS_NET
	if (i == EV_HTTPD)
		net_httpd_end();
#endif
	/* more may wait already: a page's other parts */
	B.ev_now = 1;
}

static void ev_cleanup(void)
{
	int i;

	for (i = 0; i < EV_N; i++)
		if (B.ev[i].busy)
			ev_done(i);
}

/* at the prompt, while waiting for a key: the handler of an event run
 * there, in direct mode, leaving what was typed and CONT as they were
 */
static void ev_idle(void)
{
	uint8_t *line = B.line, *tp = B.tp, *stmt = B.stmt, *cl = B.cont_line, *ct = B.cont_tp;
	int i, och = B.och, sep = B.sep;

	if (B.running || (i = ev_check()) < 0)
		return;
	/* an empty direct line (length, number, its end, then the end of
	 * the lines), the handler returning to its end
	 */
	B.dline[0] = 4;
	B.dline[1] = B.dline[2] = 0xff;
	B.dline[3] = B.dline[4] = 0;
	B.line = B.dline;
	B.tp = B.dline + 3;
	B.sep = 0;
	B.och = 0;
	ev_fire(i);
	stmt_loop();
	ev_cleanup();
	B.line = line, B.tp = tp, B.stmt = stmt, B.sep = sep, B.och = och;
	B.cont_line = cl, B.cont_tp = ct;
}

/* "OFF" (not a keyword) is the next word */
static int at_off(void)
{
	return peek() == 'O' && B.tp[1] == 'F' && B.tp[2] == 'F' && !is_alnum(B.tp[3]) &&
	       B.tp[3] != '$' && B.tp[3] != '%' && B.tp[3] != '!' && B.tp[3] != '#';
}

static int accept_off(void)
{
	if (!at_off())
		return 0;
	B.tp += 3;
	return 1;
}

/* TIMER/HTTPD/KEY(n)/PIN(n) ON, OFF or STOP: 0 if none of them follows */
static int ev_ctl(int i)
{
	struct bev *e = &B.ev[i];

	if (accept(T_ON)) {
		if (i == EV_TIMER && e->state == EVS_OFF)
			B.tm_next = port_ms() + B.tm_period;
		/* edges from before are forgotten */
		if (i >= EV_PIN && e->state == EVS_OFF)
			port_pin_edge(e->pin);
		e->state = EVS_ON;
	} else if (accept(T_STOP))
		e->state = EVS_STOP;
	else if (accept_off()) {
		e->state = EVS_OFF;
		e->pending = 0;
	} else
		return 0;
	B.ev_now = 1;
	return 1;
}

/* ON TIMER(s) GOSUB line: every s seconds (0.01 to 86400) */
static void st_on_timer(void)
{
	num s;

	expect('(');
	expr();
	s = pop_num();
	expect(')');
	expect(T_GOSUB);
	if (s < (num)0.01 || s > 86400)
		err(E_FUNC);
	B.tm_period = (unsigned long)(s * 1000 + (num)0.5);
	B.tm_next = port_ms() + B.tm_period;
	B.ev[EV_TIMER].line = linenum();
	B.ev[EV_TIMER].pending = 0;
	ev_any_set();
}

/* "(n)" then GOSUB line, n from lo to hi: line, and n in *n */
static unsigned ev_on_args(int lo, int hi, int *n, int *edge)
{
	expect('(');
	*n = eval_range(lo, hi);
	if (edge) {
		*edge = 2;
		if (accept(','))
			*edge = eval_range(0, 2);
	}
	expect(')');
	expect(T_GOSUB);
	return linenum();
}

/* the slot of ON PIN(n), -1 if none */
static int ev_pin_slot(int n)
{
	int i;

	for (i = EV_PIN; i < EV_N; i++)
		if (B.ev[i].line && B.ev[i].pin == n)
			return i;
	return -1;
}

/* ON PIN(n [, edge]) GOSUB line: edge 0 falling, 1 rising, 2 (default)
 * both; line 0 forgets it
 */
static void st_on_pin(void)
{
	unsigned line;
	int n, edge, i;

	line = ev_on_args(0, 127, &n, &edge);
	i = ev_pin_slot(n);
	if (i >= 0) {
		port_pin_unwatch(n);
		B.ev[i].line = 0;
	}
	if (line) {
		for (i = EV_PIN; i < EV_N && B.ev[i].line; i++)
			;
		if (i == EV_N || port_pin_watch(n, edge) < 0)
			err(E_FUNC);
		memset(&B.ev[i], 0, sizeof(B.ev[i]));
		B.ev[i].pin = n;
		B.ev[i].line = line;
	}
	ev_any_set();
}

/* PIN(n) ON, OFF or STOP after PIN's token (B.tp past it): 0 if not that */
static int ev_pin_ctl(void)
{
	uint8_t *save = B.tp;
	int n, i;

	if (peek() == '(') {
		B.tp++;
		expr();
		n = (int)pop_num();
		if (accept(')') && (peek() == T_ON || peek() == T_STOP || at_off())) {
			i = ev_pin_slot(n);
			if (i < 0)
				err(E_FUNC);
			ev_ctl(i);
			return 1;
		}
	}
	B.tp = save;
	return 0;
}

/* the extension whose index byte is at p is called name */
static int ext_is(const uint8_t *p, const char *name)
{
	int i = p[0] - 0x40;

	return i >= 0 && i < ext_count() && !strcmp(ext_at(i)->name, name);
}

static void st_on(void)
{
	unsigned n, i, l, target = 0;
	int c;

	if (accept(T_TIMER)) {
		st_on_timer();
		return;
	}
	if (accept(T_KEY)) {
		int n;
		unsigned line = ev_on_args(1, EV_KEYS, &n, NULL);

		B.ev[EV_KEY + n - 1].line = line;
		B.ev[EV_KEY + n - 1].pending = 0;
		ev_any_set();
		return;
	}
	if (peek() == T_EXT && ext_is(B.tp + 1, "PIN")) {
		B.tp += 2;
		st_on_pin();
		return;
	}
#if BAS_NET
	/* ON HTTPD(...): the extension's token */
	if (peek() == T_EXT && B.tp[1] >= 0x40 && B.tp[1] - 0x40 < ext_count() &&
	    ext_at(B.tp[1] - 0x40)->fn == x_httpd) {
		B.tp += 2;
		net_on_httpd();
		ev_any_set();
		return;
	}
#endif
	if (accept(T_ERROR)) {
		expect(T_GOTO);
		B.onerr = linenum();
		if (!B.onerr && B.in_err) {
			B.in_err = 0;
			err(B.err);
		}
		return;
	}
	n = eval_range(0, 255);
	c = peek();
	if (c != T_GOTO && c != T_GOSUB)
		err(E_SYNTAX);
	B.tp++;
	for (i = 1;; i++) {
		l = linenum();
		if (i == n)
			target = l;
		if (!accept(','))
			break;
	}
	if (!target)
		return;
	if (c == T_GOSUB)
		cs_push(CS_GOSUB);
	jump(target);
}

static void st_def(void)
{
	uint8_t name[NAMELEN];
	union slot *fn;
	int t, n;

	if (!in_prog())
		err(E_DIRECT);
	expect(T_FN);
	n = get_name(name, &t);
	fn = var_get(V_FN | t, name, n, 1);
	fn->i = B.tp - B.mem;
	/* creates the parameters now so that calls never create variables */
	if (accept('(')) {
		do
			var_ref(1, &t);
		while (accept(','));
		expect(')');
	}
	expect('=');
	skip_stmt();
}

static void st_dim(void)
{
	uint8_t name[NAMELEN];
	int32_t dim[MAXDIM];
	int t, n, nd;

	do {
		n = get_name(name, &t);
		expect('(');
		nd = 0;
		do {
			if (nd == MAXDIM)
				err(E_SUBS);
			dim[nd++] = eval_int();
		} while (accept(','));
		expect(')');
		if (ent_find(t, name, n, B.arrs, B.arr_end))
			err(E_DUP);
		arr_new(t, name, n, nd, dim);
	} while (accept(','));
}

static void st_erase(void)
{
	uint8_t name[NAMELEN], *p;
	int t, n, sz;

	do {
		n = get_name(name, &t);
		p = ent_find(t, name, n, B.arrs, B.arr_end);
		if (!p)
			err(E_FUNC);
		sz = ENT_SIZE(p);
		memmove(p, p + sz, B.mem + B.arr_end - p - sz);
		B.arr_end -= sz;
	} while (accept(','));
}

static void st_swap(void)
{
	union slot *a, *b, tmp;
	uint8_t *save = B.tp, *end;
	int ta, tb;

	var_ref(1, &ta);
	expect(',');
	b = var_ref(1, &tb);
	if (ta != tb)
		err(E_TYPE);
	/* the second one may have moved the arrays */
	end = B.tp;
	B.tp = save;
	a = var_ref(1, &ta);
	B.tp = end;
	tmp = *a;
	*a = *b;
	*b = tmp;
}

static void st_deftype(int t)
{
	int a, b;

	do {
		a = peek();
		if (!is_alpha(a))
			err(E_SYNTAX);
		b = a;
		B.tp++;
		if (accept('-')) {
			b = peek();
			if (!is_alpha(b))
				err(E_SYNTAX);
			B.tp++;
		}
		for (; a <= b; a++)
			B.deftype[a - 'A'] = t;
	} while (accept(','));
}

static void st_resume(void)
{
	int c = peek();

	if (!B.in_err)
		err(E_RESUME);
	B.in_err = 0;
	if (is_digit(c) && c != '0') {
		jump(linenum());
		return;
	}
	B.line = B.err_line;
	B.tp = B.err_stmt;
	B.sep = 0;
	if (c == T_NEXT) {
		B.tp++;
		skip_stmt();
		B.sep = 1;
	}
}

/* MID$(v$, start [, len]) = string */
static void st_mid(void)
{
	union slot *v;
	unsigned len, n, m;
	int t;
	uint8_t *p, *s;

	expect('(');
	v = var_ref(1, &t);
	if (t != T_STR)
		err(E_TYPE);
	expect(',');
	n = eval_range(1, 255);
	m = 255;
	if (accept(','))
		m = eval_range(0, 255);
	expect(')');
	expect('=');
	expr();
	top_str(&len);
	len = v->s.len;
	if (n > len)
		err(E_FUNC);
	if (v->s.off < B.str_bot || v->s.off >= B.str_top) {
		/* not in the string space: makes it a copy first */
		p = str_alloc(len);
		memcpy(p, B.mem + v->s.off, len);
		v->s.off = p - B.mem;
	}
	s = top_str(&len);
	if (m > len)
		m = len;
	if (m > v->s.len - n + 1)
		m = v->s.len - n + 1;
	memmove(B.mem + v->s.off + n - 1, s, m);
	B.sp--;
}

static void st_sleep(void)
{
	unsigned long end;

	if (eos(peek())) {
		wait_key();
		return;
	}
	end = port_ms() + (unsigned long)(eval_num() * 1000);
	while ((long)(end - port_ms()) > 0) {
		if (poll_break()) {
			do_break();
			return;
		}
		/* its handler runs at the next statement */
		if (B.ev_any && ev_check() >= 0)
			return;
		port_sleep_ms(10);
	}
}

static void st_write(void)
{
	int c;

	if (accept('#')) {
		file_out(eval_int());
		expect(',');
	}
	while (!eos(peek())) {
		expr();
		if (TYPE(top()->t) == T_STR) {
			outc('"');
			print_val();
			outc('"');
		} else {
			char buf[32];
			struct val *v = top();

			outs(buf, v->t == T_INT ? fmt_int(buf, v->v.i) : fmt_num(buf, v->v.f));
			B.sp--;
		}
		c = peek();
		if (c == ',' || c == ';') {
			B.tp++;
			outc(',');
		}
	}
	out_nl();
	B.och = 0;
}

static void st_color(void)
{
	int f = -1, b = -1;

	/* alone, restores the terminal's colors */
	if (!eos(peek()) && peek() != ',')
		f = eval_range(0, 31);
	if (accept(','))
		b = eval_range(0, 15);
#if BAS_GRAPHICS
	/* also the default colors of the graphics statements */
	B.gfg = f < 0 ? 15 : f & 15;
	B.gbg = b < 0 ? 0 : b;
#endif
	con_color(f, b);
}

/* KEY n, s$ sets the text of function key n, KEY LIST shows them as
 * KEY statements; KEY ON and KEY OFF are accepted (GW-BASIC's line of
 * the keys at the bottom of the screen is not shown)
 */
static void st_key(void)
{
	const char *s;
	unsigned len;
	uint8_t *p;
	int n, q;

	if (accept(T_ON))
		return;
	if ((*B.tp & ~0x20) == 'O' && (B.tp[1] & ~0x20) == 'F' &&
	    (B.tp[2] & ~0x20) == 'F' && !is_alnum(B.tp[3])) {
		B.tp += 3;
		return;
	}
	if (accept(T_LIST)) {
		for (n = 1; n <= 10; n++) {
			out_str("KEY ");
			out_uint(n);
			out_str(", ");
			s = B.fkey[n - 1];
			if (!*s)
				out_str("\"\"");
			/* "text" and CHR$(n) pieces joined with '+' */
			for (q = 0; *s; s++) {
				if (*s >= ' ' && *s != '"' && *s != 127) {
					if (!q && s != B.fkey[n - 1])
						outc('+');
					if (!q)
						outc('"');
					q = 1;
					outc(*s);
					continue;
				}
				if (q)
					outc('"');
				if (s != B.fkey[n - 1])
					outc('+');
				q = 0;
				out_str("CHR$(");
				out_uint((uint8_t)*s);
				outc(')');
			}
			if (q)
				outc('"');
			out_nl();
		}
		return;
	}
	n = eval_range(1, EV_KEYS);
	/* KEY(n) ON | OFF | STOP: its events */
	if (!accept(',')) {
		if (!ev_ctl(EV_KEY + n - 1))
			err(E_SYNTAX);
		return;
	}
	expr();
	p = top_str(&len);
	if (n > 14) {
		/* the character trapped as KEY n */
		B.ukey[n - 15] = len ? p[0] : 0;
		B.sp--;
		return;
	}
	if (n > 10)
		err(E_FUNC);
	if (len > sizeof(B.fkey[0]) - 1)
		len = sizeof(B.fkey[0]) - 1;
	memcpy(B.fkey[n - 1], p, len);
	B.fkey[n - 1][len] = 0;
	B.sp--;
}

static void st_locate(void)
{
	int r = B.cy + 1, c = B.cx + 1;

	if (peek() != ',')
		r = eval_range(1, B.rows);
	if (accept(',') && !eos(peek()))
		c = eval_range(1, B.cols);
	while (accept(','))
		expr(), B.sp--;
	con_locate(r - 1, c - 1);
}

static void statement(int c)
{
	union slot *v;
	struct cse *e;
	int t;

	switch (c) {
	case T_END:
		files_close();
		B.cont_line = NULL;
		stop_run();
		break;
	case T_STOP:
		B.stmt = B.tp;
		do_break();
		break;
	case T_FOR:
		st_for();
		break;
	case T_NEXT:
		st_next();
		break;
	case T_DATA:
		skip_stmt();
		break;
	case T_INPUT:
		st_input(0);
		break;
	case T_LINE:
#if BAS_GRAPHICS
		if (!accept(T_INPUT)) {
			st_graphics(c);
			break;
		}
#else
		expect(T_INPUT);
#endif
		st_input(1);
		break;
#if BAS_GRAPHICS
	case T_PSET:
	case T_PRESET:
	case T_CIRCLE:
	case T_PAINT:
	case T_DRAW:
	case T_PALETTE:
	case T_SCREEN:
		st_graphics(c);
		break;
#endif
	case T_DIM:
		st_dim();
		break;
	case T_READ:
		st_read();
		break;
	case T_LET:
		v = var_ref(1, &t);
		expect('=');
		expr();
		assign(v, t);
		break;
	case T_GOTO:
		jump(linenum());
		break;
	case T_RUN:
		st_run();
		break;
	case T_IF:
		st_if();
		break;
	case T_RESTORE:
		st_restore();
		break;
	case T_TIMER:
		if (!ev_ctl(EV_TIMER))
			err(E_SYNTAX);
		break;
	case T_GOSUB:
		t = linenum();
		cs_push(CS_GOSUB);
		jump(t);
		break;
	case T_RETURN:
		while (B.csp && B.cs[B.csp - 1].type != CS_GOSUB)
			B.csp--;
		if (!B.csp)
			err(E_RETURN);
		e = &B.cs[--B.csp];
		if (e->vt & 0x80)
			ev_done(e->vt & 0x7f);
		if (is_digit(peek()))
			jump(linenum());
		else {
			B.tp = e->tp;
			B.line = e->line;
			/* an event's: back before the statement it came before */
			if (e->vt & 0x80)
				B.sep = 0;
		}
		break;
	case T_REM:
		while (*B.tp)
			B.tp++;
		break;
	case T_PRINT:
		st_print();
		break;
	case T_CLEAR:
		while (!eos(peek()))
			B.tp++;
		files_close();
		clear_vars();
		break;
	case T_LIST:
		st_list();
		break;
	case T_NEW:
		files_close();
		prog_new();
		stop_run();
		break;
	case T_ON:
		st_on();
		break;
	case T_DEF:
		st_def();
		break;
#if BAS_PEEKPOKE
	case T_POKE:
		t = eval_int();
		expect(',');
		if (port_poke((unsigned long)t, eval_range(0, 255)) < 0)
			err(E_FUNC);
		break;
#endif
	case T_CONT:
		if (!B.cont_line)
			err(E_CONT);
		B.line = B.cont_line;
		B.tp = B.cont_tp;
		B.sep = 0;
		break;
	case T_CLS:
		con_cls();
		break;
	case T_EDIT:
		B.edit = goto_line(linenum());
		B.noprompt = 1;
		break;
	case T_DELETE:
		st_delete();
		break;
	case T_HELP:
		st_help();
		break;
#if BAS_CHARSET
	case T_CHARSET:
		st_charset();
		break;
#endif
	case T_BAUDRATE:
		st_baudrate();
		break;
	case T_EXT:
		if (ext_is(B.tp, "PIN")) {
			B.tp++;
			if (ev_pin_ctl())
				break;
			B.tp--;
		}
		ext_call(0);
		break;
	case T_RENUM:
		st_renum();
		break;
	case T_AUTO:
		B.autonum = is_digit(peek()) ? linenum() : 10;
		B.autoinc = accept(',') ? linenum() : 10;
		if (!B.autoinc)
			err(E_FUNC);
		B.autoon = 1;
		B.noprompt = 1;
		break;
	case T_LOCATE:
		st_locate();
		break;
	case T_KEY:
		st_key();
		break;
	case T_COLOR:
		st_color();
		break;
	case T_BEEP:
		outc(7);
		break;
	case T_TRON:
	case T_TROFF:
		B.trace = c == T_TRON;
		break;
	case T_SYSTEM:
#if BAS_NET
		/* in a session from LISTEN: it ends, the local console stays */
		if (net_system())
			break;
#endif
		B.quit = 1;
		stop_run();
		break;
	case T_WHILE:
		expr();
		if (pop_num() != 0) {
			e = cs_push(CS_WHILE);
			e->tp = B.stmt;
		} else
			skip_block(T_WHILE, T_WEND, E_WHILE);
		break;
	case T_WEND:
		if (!B.csp || B.cs[B.csp - 1].type != CS_WHILE)
			err(E_WEND);
		e = &B.cs[--B.csp];
		B.tp = e->tp;
		B.line = e->line;
		B.sep = 0;
		break;
	case T_SWAP:
		st_swap();
		break;
	case T_ERASE:
		st_erase();
		break;
	case T_RANDOMIZE:
		B.seed = eos(peek()) ? port_ms() : (uint32_t)(eval_num() * 1000) * 2654435761u;
		B.seed |= 1;
		break;
	case T_ERROR:
		err(eval_range(1, 255));
	case T_RESUME:
		st_resume();
		break;
	case T_DEFINT:
		st_deftype(T_INT);
		break;
	case T_DEFSNG:
	case T_DEFDBL:
		st_deftype(T_SNG);
		break;
	case T_DEFSTR:
		st_deftype(T_STR);
		break;
	case T_WRITE:
		st_write();
		break;
	case T_SLEEP:
		st_sleep();
		break;
	case T_MIDS:
		st_mid();
		break;
	case T_OPEN:
		st_open();
		break;
	case T_CLOSE:
		st_close();
		break;
	case T_LOAD:
	case T_MERGE:
		st_load(c == T_MERGE ? 2 : 0);
		break;
	case T_SAVE:
		st_save();
		break;
	case T_FILES:
		st_files();
		break;
	case T_KILL:
	case T_NAME:
		st_kill(c);
		break;
	default:
		err(E_SYNTAX);
	}
}

static void stmt_loop(void)
{
	int c, t;

	B.running = 1;
	SETJMP(B.rj);
	for (;;) {
		c = peek();
		if (c == ':') {
			B.tp++;
			B.sep = 0;
			continue;
		}
		if (eos(c)) {
			if (!B.line[*B.line]) {
				/* end of the program, or END/STOP/break */
				if (B.line != endrec)
					B.cont_line = NULL;
				break;
			}
			B.line += *B.line;
			B.tp = B.line + 3;
			B.sep = 0;
			continue;
		}
		if (B.sep)
			err(E_SYNTAX);
		/* TRON: the number of each line entered at its start, however */
		if (B.trace && in_prog()) {
			uint8_t *p = B.line + 3;

			while (*p == ' ')
				p++;
			if (p == B.tp) {
				outc('[');
				out_uint(rd16(B.line + 1));
				outc(']');
			}
		}
		B.stmt = B.tp;
		if (poll_break()) {
			do_break();
			break;
		}
		if (B.ev_any && (t = ev_check()) >= 0) {
			ev_fire(t);
			continue;
		}
		B.sep = 1;
		if (c >= 0x80) {
			B.tp++;
			statement(c);
		} else {
			statement(T_LET);
		}
	}
	B.running = 0;
}

/* ---- direct mode ---- */

/* a typed line or a line of a program file: stored if it starts with a
 * number, otherwise executed if <exec>.
 */
static void do_line(const char *s, int exec)
{
	unsigned n = 0;
	int len;

	while (*s == ' ')
		s++;
	if (is_digit(*s)) {
		while (is_digit(*s)) {
			n = n * 10 + *s++ - '0';
			if (n > LMAX)
				err(E_SYNTAX);
		}
		if (*s == ' ')
			s++;
		len = crunch(s);
		while (len && B.cbuf[len - 1] == ' ')
			len--;
		store_line(n, B.cbuf, len);
		B.lastnum = n;
		B.noprompt = 1;
		return;
	}
	if (!exec)
		err(*s ? E_DIRSTMT : 0);
	len = crunch(s);
	if (len > 255 - 4)
		err(E_LBUF);
	B.dline[0] = len + 4;
	B.dline[1] = B.dline[2] = 0xff;
	memcpy(B.dline + 3, B.cbuf, len);
	B.dline[3 + len] = 0;
	B.dline[4 + len] = 0;
	B.line = B.dline;
	B.tp = B.dline + 3;
	B.sep = 0;
	stmt_loop();
}

/* lists a line and puts the cursor on it */
static void show_edit(void)
{
	line_start();
	list_line(B.edit);
	B.edit = NULL;
	if (B.tty) {
		B.cy = lstart(B.cy - 1);
		B.cx = 0;
	}
}

/* AUTO: the typed text after the proposed line number */
static void auto_line(int n)
{
	char buf[LINE_MAX + 8];
	uint8_t *p = find_line(B.autonum);
	int len = 0;

	if (n == -2 || !B.inpart) {
		/* ^C, or another line was entered */
		B.autoon = n != -2;
		if (n >= 0)
			do_line(B.lbuf, 1);
	} else {
		while (B.lbuf[len] == ' ')
			len++;
		if (!B.lbuf[len]) {
			/* nothing typed: keeps an existing line, otherwise stops */
			B.lastnum = B.autonum;
			B.autoon = *p && rd16(p + 1) == B.autonum;
		} else {
			len = fmt_uint(buf, B.autonum, 10);
			buf[len++] = ' ';
			memcpy(buf + len, B.lbuf, strlen(B.lbuf) + 1);
			do_line(buf, 1);
		}
	}
	B.autonum = B.lastnum + B.autoinc;
	if (B.autonum > LMAX)
		B.autoon = 0;
	B.noprompt = B.autoon;
}

int bas_repl(void)
{
	uint8_t *p;
	int n;

	B.quit = 0;
	if (B.tty) {
		out_str("ebasic " BAS_VERSION "\n");
		out_uint(mem_free());
		out_str(" Bytes free\n");
		if (B.hint)
			out_str(B.hint);
	}
	out_str("Ok\n");
	for (;;) {
		if (!SETJMP(B.jb)) {
			B.noprompt = 0;
			ev_cleanup();
			if (B.autoon) {
				out_uint(B.autonum);
				p = find_line(B.autonum);
				outc(*p && rd16(p + 1) == B.autonum ? '*' : ' ');
			}
			n = con_line();
			if (n == -1)
				break;
			if (B.autoon)
				auto_line(n);
			else if (n >= 0 && memcmp(B.lbuf, "Ok", 3))
				do_line(B.lbuf, 1);
			else
				B.noprompt = 1;
		} else
			B.autoon = 0;
		if (B.quit)
			break;
		if (!B.noprompt) {
			line_start();
			out_str("Ok\n");
		}
		if (B.edit)
			show_edit();
	}
	con_restore();
	return B.quit;
}

int bas_exec(const char *line)
{
	int ret = -1;

	if (!SETJMP(B.jb)) {
		do_line(line, 1);
		ret = 0;
	}
	con_flush();
	return ret;
}

void bas_run(void)
{
	bas_exec("RUN");
}

int bas_load(const char *text, int len)
{
	int n;

	if (SETJMP(B.jb)) {
		con_flush();
		return -1;
	}
	prog_new();
	while (len > 0) {
		for (n = 0; n < len && text[n] != '\n'; n++)
			;
		load_text_line(text, n);
		text += n + 1;
		len -= n + 1;
	}
	return 0;
}

int bas_init(void *arena, unsigned int size, struct bas_stream *con)
{
	if (size < 1024 || size > 65535)
		return -1;
	memset(&B, 0, sizeof(B));
	B.mem = arena;
	B.size = size;
	B.str_top = size - DLINE;
	B.dline = B.mem + B.str_top;
	B.seed = 1;
	B.line = (uint8_t *)endrec;
	strcpy(B.cwd, BAS_HOME);
#if BAS_GRAPHICS
	B.gfg = 15;
	gfx_palette_reset();
#endif
	bas_console(con);
	fkey_init();
	prog_new();
	return 0;
}

void bas_console(struct bas_stream *con)
{
	B.con = con;
	con_init();
}

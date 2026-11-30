/* SPDX-License-Identifier: MIT */
/*
 * ebasic - expressions. Values live on an explicit stack (B.vs) so that
 * the string garbage collector sees the temporary strings.
 */

/* ---- text scanning ---- */

static int peek(void)
{
	while (*B.tp == ' ')
		B.tp++;
	return *B.tp;
}

static int accept(int c)
{
	if (peek() != c)
		return 0;
	B.tp++;
	return 1;
}

static void expect(int c)
{
	if (!accept(c))
		err(E_SYNTAX);
}

/* end of statement */
static int eos(int c)
{
	return !c || c == ':' || c == '\'' || c == T_ELSE;
}

/* ---- value stack ---- */

static struct val *push(int t)
{
	struct val *v;

	if (B.sp >= BAS_VSTACK)
		err(E_COMPLEX);
	v = &B.vs[B.sp++];
	v->t = t;
	return v;
}

static void push_num(num f)
{
	push(T_SNG)->v.f = f;
}

static void push_int(int32_t i)
{
	push(T_INT)->v.i = i;
}

static struct val *top(void)
{
	return &B.vs[B.sp - 1];
}

static num to_num(const struct val *v)
{
	if (v->t == T_INT)
		return (num)v->v.i;
	if (TYPE(v->t) == T_STR)
		err(E_TYPE);
	return v->v.f;
}

/* rounds to the nearest integer */
static int32_t to_int(const struct val *v)
{
	num f;

	if (v->t == T_INT)
		return v->v.i;
	f = to_num(v);
	f += f < 0 ? (num)-0.5 : (num)0.5;
	if (f >= (num)2147483648.0 || f <= (num)-2147483649.0)
		err(E_OV);
	return (int32_t)f;
}

static num pop_num(void)
{
	return to_num(&B.vs[--B.sp]);
}

static int32_t pop_int(void)
{
	return to_int(&B.vs[--B.sp]);
}

/* string on top of the stack: data pointer and length; stays pushed */
static uint8_t *top_str(unsigned *len)
{
	struct val *v = top();

	if (TYPE(v->t) != T_STR)
		err(E_TYPE);
	*len = v->v.s.len;
	return B.mem + v->v.s.off;
}

/* pushes a new string of n bytes, returns where to write it */
static uint8_t *push_str(unsigned n)
{
	uint8_t *p = n ? str_alloc(n) : B.mem;
	struct val *v = push(T_STR);

	v->v.s.len = n;
	v->v.s.off = p - B.mem;
	return p;
}

static void push_bytes(const void *s, unsigned n)
{
	memcpy(push_str(n), s, n);
}

static num eval_num(void)
{
	expr();
	return pop_num();
}

static int32_t eval_int(void)
{
	expr();
	return pop_int();
}

/* integer in [lo, hi] */
static int32_t eval_range(int32_t lo, int32_t hi)
{
	int32_t v = eval_int();

	if (v < lo || v > hi)
		err(E_FUNC);
	return v;
}

/* ---- variables ---- */

/* reads a name and its type at B.tp, returns the length */
static int get_name(uint8_t *name, int *t)
{
	int n = 0;

	if (!is_alpha(peek()))
		err(E_SYNTAX);
	do {
		if (n < NAMELEN)
			name[n++] = *B.tp;
		B.tp++;
	} while (is_alnum(*B.tp) || *B.tp == '.');
	switch (*B.tp++) {
	case '$': *t = T_STR; break;
	case '%': *t = T_INT; break;
	case '!': case '#': *t = T_SNG; break;
	default: B.tp--; *t = B.deftype[name[0] - 'A'];
	}
	return n;
}

/* Variable or array element at B.tp. Simple variables are only created if
 * <create>, arrays are created with 11 elements per dimension when they
 * are first used.
 */
static union slot *var_ref(int create, int *t)
{
	uint8_t name[NAMELEN], *p;
	uint16_t *d;
	int32_t idx[MAXDIM];
	uint32_t off = 0;
	int n = get_name(name, t), nd = 0, i;

	if (!accept('('))
		return var_get(*t, name, n, create);
	do {
		if (nd == MAXDIM)
			err(E_SUBS);
		idx[nd++] = eval_int();
	} while (accept(','));
	expect(')');
	p = ent_find(*t, name, n, B.arrs, B.arr_end);
	if (p)
		d = (uint16_t *)ENT_DATA(p);
	else {
		int32_t dim[MAXDIM];

		for (i = 0; i < nd; i++)
			dim[i] = 10;
		d = (uint16_t *)arr_new(*t, name, n, nd, dim);
	}
	if (*d != nd)
		err(E_SUBS);
	for (i = 0; i < nd; i++) {
		if ((uint32_t)idx[i] >= d[i + 1])
			err(E_SUBS);
		off = off * d[i + 1] + idx[i];
	}
	return (union slot *)((uint8_t *)d + ALIGN(2 + 2 * nd)) + off;
}

/* assigns the value on top of the stack to a variable of type t, pops it */
static void assign(union slot *d, int t)
{
	struct val *v = top();
	uint8_t *p;

	if (t == T_STR) {
		if (TYPE(v->t) != T_STR)
			err(E_TYPE);
		/* strings of other variables or of the direct line are copied */
		if (v->v.s.len && (v->v.s.off >= B.str_top || (v->t & TF_REF && v->v.s.off >= B.str_bot))) {
			p = str_alloc(v->v.s.len);
			memcpy(p, B.mem + v->v.s.off, v->v.s.len);
			v->v.s.off = p - B.mem;
		}
		d->s = v->v.s;
	} else if (t == T_INT)
		d->i = to_int(v);
	else
		d->f = to_num(v);
	B.sp--;
}

/* ---- functions ---- */

static void push_fmt_num(const struct val *v, int space)
{
	char buf[32], *p = buf + 1;
	int n = v->t == T_INT ? fmt_int(p, v->v.i) : fmt_num(p, v->v.f);

	if (space && *p != '-')
		*--p = ' ', n++;
	push_bytes(p, n);
}

static uint32_t rnd_next(void)
{
	/* xorshift32 */
	B.seed ^= B.seed << 13;
	B.seed ^= B.seed >> 17;
	B.seed ^= B.seed << 5;
	return B.seed;
}

/* FN name(args): parameters are swapped with the arguments on the value
 * stack while the body is evaluated, which also protects their old
 * strings from the garbage collector.
 */
static void call_fn(void)
{
	uint8_t name[NAMELEN], *save;
	union slot *fn, *p;
	struct val *v;
	int t, pt, n = get_name(name, &t), base = B.sp, i;
	struct val tmp;

	fn = var_get(V_FN | t, name, n, 0);
	if (fn == &zero_slot)
		err(E_UNDEFN);
	if (accept('(')) {
		do
			expr();
		while (accept(','));
		expect(')');
	}
	save = B.tp;
	B.tp = B.mem + fn->i;
	for (i = base; accept(i == base ? '(' : ','); i++) {
		if (i >= B.sp)
			err(E_SYNTAX);
		p = var_ref(0, &pt);
		/* converts the argument and swaps it with the parameter */
		B.vs[B.sp++] = B.vs[i];
		assign(&tmp.v, pt);
		tmp.t = pt;
		B.vs[i].v = *p;
		B.vs[i].t = pt;
		*p = tmp.v;
	}
	if (i != B.sp)
		err(E_SYNTAX);
	if (i > base)
		expect(')');
	expect('=');
	expr();
	/* converts the result */
	v = top();
	t = TYPE(t);
	if (t == T_STR) {
		if (TYPE(v->t) != T_STR)
			err(E_TYPE);
	} else if (t == T_INT)
		v->v.i = to_int(v);
	else
		v->v.f = to_num(v);
	if (t != T_STR)
		v->t = t;
	tmp = *v;
	/* restores the parameters */
	B.tp = B.mem + fn->i;
	for (i = base; accept(i == base ? '(' : ','); i++)
		*var_ref(0, &pt) = B.vs[i].v;
	B.tp = save;
	B.sp = base;
	*push(0) = tmp;
}

/* ---- port extensions ---- */

void bas_ext_register(const struct bas_ext *ext, int n)
{
	B.ext = ext;
	B.next = n < 62 - ext_count() ? n : 62 - ext_count();
}

static void ext_call(int func)
{
	int i = *B.tp++ - 0x40, sp = B.sp, paren;

	if (i < 0 || i >= ext_count())
		err(E_SYNTAX);
	paren = func && accept('(');
	ext_at(i)->fn(func);
	if (paren)
		expect(')');
	/* a statement's arguments all taken: one after a missing comma
	 * would else be ignored silently
	 */
	if (!func && !eos(peek()))
		err(E_SYNTAX);
	if (B.sp != sp + func)
		err(E_FUNC);
}

long bas_arg_int(void)
{
	return eval_int();
}

bas_num bas_arg_num(void)
{
	return eval_num();
}

int bas_arg_str(char *buf, int size)
{
	unsigned n;
	uint8_t *p;

	expr();
	p = top_str(&n);
	B.sp--;
	if ((int)n >= size)
		n = size - 1;
	memcpy(buf, p, n);
	buf[n] = 0;
	return n;
}

int bas_arg_str_or_int(char *buf, int size, long *v)
{
	unsigned n;
	uint8_t *p;

	expr();
	if (TYPE(top()->t) != T_STR) {
		*v = pop_int();
		return -1;
	}
	p = top_str(&n);
	B.sp--;
	if ((int)n >= size)
		n = size - 1;
	memcpy(buf, p, n);
	buf[n] = 0;
	return n;
}

int bas_arg_str_utf8(char *buf, int size)
{
#if BAS_CHARSET || BAS_FILE_UTF8
	char u[3];
	unsigned n, i;
	int len = 0, k;
	uint8_t *p;

	expr();
	p = top_str(&n);
	B.sp--;
	for (i = 0; i < n; i++) {
		k = p[i] >= ' ' && p[i] < 0x7f ? (u[0] = p[i], 1) : utf8_out(u, cp_ucs(p[i]));
		if (len + k >= size)
			break;
		memcpy(buf + len, u, k);
		len += k;
	}
	buf[len] = 0;
	return len;
#else
	return bas_arg_str(buf, size);
#endif
}

int bas_arg_next(void)
{
	return accept(',');
}

int bas_arg_word(char *buf, int size)
{
	char kw[16];
	int n = 0, t = peek();

	/* a statement's keyword (CLS in "CLCD CLS"), which cannot start an
	 * expression
	 */
	if (t > T_FIRST && t < T_ELSE && t != T_MIDS) {
		B.tp++;
		kw_copy(t, kw);
		for (; kw[n] && n < size - 1; n++)
			buf[n] = kw[n];
		buf[n] = 0;
		return n;
	}
	if (!is_alpha(t))
		return 0;
	while (is_alnum(*B.tp)) {
		if (n < size - 1)
			buf[n++] = *B.tp;
		B.tp++;
	}
	buf[n] = 0;
	return n;
}

int bas_arg_end(void)
{
	int c = peek();

	return eos(c) || c == ')';
}

void bas_ret_int(long v)
{
	push_int(v);
}

void bas_ret_num(bas_num v)
{
	push_num(v);
}

void bas_ret_str(const char *s, int len)
{
	push_bytes(s, len);
}

void bas_error(int code)
{
	err(code);
}

void bas_print(const char *s, int len)
{
	outs(s, len);
}

#if BAS_CHARSET || BAS_FILE_UTF8
struct span {
	const uint8_t *p, *e;
};

static int span_getc(void *arg)
{
	struct span *s = arg;

	return s->p < s->e ? *s->p++ : -1;
}
#endif

void bas_print_utf8(const char *s, int len)
{
#if BAS_CHARSET || BAS_FILE_UTF8
	struct span sp = { (const uint8_t *)s, (const uint8_t *)s + len };
	int c;

	while ((c = span_getc(&sp)) >= 0)
		outc(c < 0x80 ? c : utf8_in(c, span_getc, &sp));
#else
	outs(s, len);
#endif
}

int bas_break(void)
{
	if (!poll_break())
		return 0;
	do_break();
	return 1;
}

static void func(int f)
{
	struct val *v;
	struct bfile *fp;
	uint8_t *p, *q;
	unsigned n, m, i;
	int32_t a, b;
	num x;
	char buf[40];

	switch (f) {
	case T_EXT:
		ext_call(1);
		return;
	case T_INKEYS:
		/* the trapped keys go to their handlers, not here: only what
		 * was collected and sorted is read, a key typed meanwhile
		 * waiting for the next time
		 */
		if (B.ev_keys && B.running) {
			if (B.tty && ka_fill())
				key_break(3);
			ev_keys();
			a = B.ka_len ? con_key(0) : BAS_TIMEOUT;
		} else
			a = con_key(0);
		key_break(a);
		n = 0;
		if (a >= K_GLYPH)
			a &= 0xff;
		else if (a >= K_UP) {
			buf[n++] = 0;
			a = "HPMKGORS;<=>?@ABCD"[a - K_UP];
		}
		if (a >= 0)
			buf[n++] = a;
		push_bytes(buf, n);
		return;
	case T_TIMER:
		push_num((num)port_ms() / 1000);
		return;
	case T_CSRLIN:
		push_int(B.cy + 1);
		return;
	case T_ERR:
		push_int(B.err);
		return;
	case T_ERL:
		push_int(B.erl);
		return;
	}
	if (f == T_RND && peek() != '(') {
		B.last_rnd = (num)(rnd_next() >> 8) / 16777216;
		push_num(B.last_rnd);
		return;
	}
	expect('(');
	expr();
	if (f < T_LEN && f != T_MIDS) {
		v = top();
		if (f >= T_CHRS && f != T_STRS) {
			/* string functions of an integer */
			a = pop_int();
			if (f == T_CHRS) {
				if (a < 0 || a > 255)
					err(E_FUNC);
				buf[0] = a;
				n = 1;
			} else if (f == T_SPACES) {
				if (a < 0 || a > 255)
					err(E_FUNC);
				memset(push_str(a), ' ', a);
				goto close;
			} else
				n = fmt_uint(buf, a, f == T_HEXS ? 16 : 8);
			push_bytes(buf, n);
			goto close;
		}
		x = to_num(v);
		switch (f) {
		case T_ABS:
			if (v->t == T_INT) {
				if (v->v.i < 0)
					v->v.i = -v->v.i;
				goto close;
			}
			x = x < 0 ? -x : x;
			break;
		case T_INTF:
			if (v->t == T_INT)
				goto close;
			x = m_floor(x);
			break;
		case T_FIX:
			if (v->t == T_INT)
				goto close;
			x = x < 0 ? -m_floor(-x) : m_floor(x);
			break;
		case T_SGN:
			v->t = T_INT;
			v->v.i = x > 0 ? 1 : x < 0 ? -1 : 0;
			goto close;
		case T_SQR:
			if (x < 0)
				err(E_FUNC);
			x = m_sqrt(x);
			break;
		case T_SIN:
			x = m_sin(x);
			break;
		case T_COS:
			x = m_sin(x + PI / 2);
			break;
		case T_TAN:
			x = chk(m_sin(x) / m_sin(x + PI / 2));
			break;
		case T_ATN:
			x = m_atn(x);
			break;
		case T_EXP:
			x = chk(m_exp(x));
			break;
		case T_LOG:
			if (x <= 0)
				err(E_FUNC);
			x = m_log(x);
			break;
		case T_RND:
			if (x < 0)
				B.seed = (uint32_t)(x * -16777216) | 1;
			if (x)
				B.last_rnd = (num)(rnd_next() >> 8) / 16777216;
			x = B.last_rnd;
			break;
		case T_CINT:
			v->v.i = to_int(v);
			v->t = T_INT;
			goto close;
		case T_FRE:
			if (TYPE(v->t) == T_STR)
				gc();
			x = (num)mem_free();
			break;
		case T_POS:
			x = B.cx + 1;
			break;
#if BAS_PEEKPOKE
		case T_PEEK:
			a = port_peek((unsigned long)to_int(v));
			if (a < 0)
				err(E_FUNC);
			x = a;
			break;
#endif
		case T_EOF:
		case T_LOF:
			x = file_func(f, to_int(v));
			break;
		case T_STRS:
			B.sp--;
			push_fmt_num(v, 1);
			goto close;
		}
		/* CSNG, CDBL */
		v->t = T_SNG;
		v->v.f = x;
		goto close;
	}
	switch (f) {
	case T_LEN:
		top_str(&n);
		B.sp--;
		push_int(n);
		break;
	case T_ASC:
		p = top_str(&n);
		if (!n)
			err(E_FUNC);
		B.sp--;
		push_int(*p);
		break;
	case T_VAL:
		p = top_str(&n);
		n = n < 39 ? n : 39;
		memcpy(buf, p, n);
		buf[n] = 0;
		B.sp--;
		p = (uint8_t *)buf;
		while (*p == ' ')
			p++;
		a = *p == '-';
		if (*p == '-' || *p == '+')
			p++;
		v = push(T_INT);
		if (!parse_num((const uint8_t **)&p, v))
			v->v.i = 0;
		if (a) {
			if (v->t == T_INT)
				v->v.i = -v->v.i;
			else
				v->v.f = -v->v.f;
		}
		break;
	case T_LEFTS:
	case T_RIGHTS:
	case T_MIDS:
		top_str(&n);
		expect(',');
		a = eval_range(f == T_MIDS, 255);
		b = 255;
		if (f == T_MIDS && accept(','))
			b = eval_range(0, 255);
		if (f == T_LEFTS)
			b = a, a = 0;
		else if (f == T_RIGHTS)
			b = a, a = n > (unsigned)a ? n - a : 0;
		else
			a--;
		if ((unsigned)a > n)
			a = n;
		if ((unsigned)b > n - a)
			b = n - a;
		p = push_str(b);
		memcpy(p, B.mem + B.vs[B.sp - 2].v.s.off + a, b);
		B.vs[B.sp - 2] = B.vs[B.sp - 1];
		B.sp--;
		break;
	case T_INSTR:
		/* INSTR([start,] s1, s2) */
		a = 1;
		if (TYPE(top()->t) != T_STR) {
			a = pop_int();
			if (a < 1 || a > 255)
				err(E_FUNC);
			expect(',');
			expr();
		}
		expect(',');
		expr();
		q = top_str(&m);
		B.sp--;
		p = top_str(&n);
		B.sp--;
		for (i = a - 1, b = 0; !b && i + m <= n; i++)
			if (!memcmp(p + i, q, m))
				b = i + 1;
		push_int(b);
		break;
	case T_STRINGS:
		/* STRING$(n, code | string) */
		a = pop_int();
		if (a < 0 || a > 255)
			err(E_FUNC);
		expect(',');
		expr();
		if (TYPE(top()->t) == T_STR) {
			p = top_str(&n);
			if (!n)
				err(E_FUNC);
			b = *p;
			B.sp--;
		} else
			b = pop_int();
		memset(push_str(a), b, a);
		break;
#if BAS_GRAPHICS
	case T_POINT:
		/* POINT(x, y): color of the pixel, -1 outside */
		a = pop_int();
		expect(',');
		b = eval_int();
		if (!B.fb)
			err(E_FUNC);
		push_int(gfx_get(a, b));
		break;
#endif
	case T_INPUTS:
		/* INPUT$(n [, [#]f]) */
		a = pop_int();
		if (a < 0 || a > 255)
			err(E_FUNC);
		fp = NULL;
		if (accept(',')) {
			accept('#');
			fp = file_get(eval_int(), 'I');
		}
		p = push_str(a);
		for (i = 0; i < (unsigned)a; i++) {
			if (fp) {
				b = file_getc(fp);
				if (b < 0)
					err(E_PASTEND);
				p[i] = b;
				continue;
			}
			b = wait_key();
			if (b < 0)
				err(E_PASTEND);
			p[i] = b;
		}
		break;
	default:
		err(E_SYNTAX);
	}
close:
	expect(')');
}

/* ---- expressions ---- */

enum { P_IMP = 1, P_EQV, P_XOR, P_OR, P_AND, P_NOT, P_REL, P_ADD, P_MOD, P_IDIV, P_MUL, P_NEG, P_POW };

static void primary(void)
{
	struct val *v;
	union slot *s;
	uint8_t *p;
	int c = peek(), t;

	if (c == '(') {
		B.tp++;
		expr();
		expect(')');
	} else if (c == '"') {
		p = ++B.tp;
		while (*B.tp && *B.tp != '"')
			B.tp++;
		v = push(T_STR);
		v->v.s.off = p - B.mem;
		v->v.s.len = B.tp - p;
		if (*B.tp)
			B.tp++;
	} else if (is_digit(c) || c == '.' || c == '&') {
		if (!parse_num((const uint8_t **)&B.tp, push(0)))
			err(E_SYNTAX);
	} else if (is_alpha(c)) {
		s = var_ref(0, &t);
		v = push(t == T_STR ? t | TF_REF : t);
		v->v = *s;
	} else if (c == T_FN) {
		B.tp++;
		call_fn();
	} else if (c >= T_INKEYS || c == T_MIDS) {
		B.tp++;
		func(c);
	} else
		err(E_SYNTAX);
}

static int str_cmp(void)
{
	unsigned la, lb;
	uint8_t *b = top_str(&lb), *a;
	int r;

	B.sp--;
	a = top_str(&la);
	r = memcmp(a, b, la < lb ? la : lb);
	return r ? r : (int)la - (int)lb;
}

static void binary(int op, int rel)
{
	struct val *b = top(), *a = b - 1;
	unsigned la, lb;
	uint8_t *p;
	int32_t x, y, r;
	num f, g;

	if (rel) {
		if (TYPE(a->t) == T_STR || TYPE(b->t) == T_STR) {
			r = str_cmp();
			a = top();
		} else {
			f = to_num(a);
			g = to_num(b);
			if (a->t == T_INT && b->t == T_INT)
				r = (a->v.i > b->v.i) - (a->v.i < b->v.i);
			else
				r = (f > g) - (f < g);
			B.sp--;
		}
		a->t = T_INT;
		a->v.i = (rel & (r < 0 ? 1 : r ? 4 : 2)) ? -1 : 0;
		return;
	}
	if (op == '+' && TYPE(a->t) == T_STR) {
		top_str(&lb);
		B.sp--;
		top_str(&la);
		B.sp++;
		p = str_alloc(la + lb);
		memcpy(p, B.mem + a->v.s.off, la);
		memcpy(p + la, B.mem + b->v.s.off, lb);
		a->t = T_STR;
		a->v.s.off = p - B.mem;
		a->v.s.len = la + lb;
		B.sp--;
		return;
	}
	if (op >= T_NOT || op == '\\') {
		/* integer operators */
		x = to_int(a);
		y = to_int(b);
		switch (op) {
		case T_AND: r = x & y; break;
		case T_OR:  r = x | y; break;
		case T_XOR: r = x ^ y; break;
		case T_EQV: r = ~(x ^ y); break;
		case T_IMP: r = ~x | y; break;
		default:
			if (!y)
				err(E_DIV0);
			if (y == -1)
				y = 1, x = -x;
			r = op == '\\' ? x / y : x % y;
		}
		a->t = T_INT;
		a->v.i = r;
		B.sp--;
		return;
	}
	if (a->t == T_INT && b->t == T_INT && op != '/' && op != '^') {
		x = a->v.i;
		y = b->v.i;
		if (!(op == '+' ? __builtin_add_overflow(x, y, &r) :
		      op == '-' ? __builtin_sub_overflow(x, y, &r) :
		      __builtin_mul_overflow(x, y, &r))) {
			a->v.i = r;
			B.sp--;
			return;
		}
	}
	f = to_num(a);
	g = to_num(b);
	switch (op) {
	case '+': f += g; break;
	case '-': f -= g; break;
	case '*': f *= g; break;
	case '/':
		if (g == 0)
			err(E_DIV0);
		f /= g;
		break;
	default: f = m_pow(f, g);
	}
	a->t = T_SNG;
	a->v.f = chk(f);
	B.sp--;
}

static void expr_prec(int min)
{
	struct val *v;
	int c, op, pr, rel;

	if (++B.depth > BAS_DEPTH)
		err(E_COMPLEX);
	c = peek();
	if (c == T_NOT) {
		B.tp++;
		expr_prec(P_REL);
		push_int(~pop_int());
	} else if (c == '-' || c == '+') {
		B.tp++;
		expr_prec(P_POW);
		v = top();
		to_num(v);
		if (c == '-') {
			if (v->t == T_INT && v->v.i != INT32_MIN)
				v->v.i = -v->v.i;
			else {
				v->v.f = -to_num(v);
				v->t = T_SNG;
			}
		}
	} else
		primary();
	for (;;) {
		c = peek();
		rel = 0;
		switch (c) {
		case '^': pr = P_POW; break;
		case '*': case '/': pr = P_MUL; break;
		case '\\': pr = P_IDIV; break;
		case T_MOD: pr = P_MOD; break;
		case '+': case '-': pr = P_ADD; break;
		case '<': rel = 1; pr = P_REL; break;
		case '=': rel = 2; pr = P_REL; break;
		case '>': rel = 4; pr = P_REL; break;
		case T_AND: pr = P_AND; break;
		case T_OR: pr = P_OR; break;
		case T_XOR: pr = P_XOR; break;
		case T_EQV: pr = P_EQV; break;
		case T_IMP: pr = P_IMP; break;
		default: goto out;
		}
		if (pr < min)
			break;
		op = c;
		B.tp++;
		if (rel) {
			/* <= >= <> >< =< => */
			c = peek();
			if ((c == '<' || c == '=' || c == '>') && (c == '<' ? 1 : c == '=' ? 2 : 4) != rel) {
				rel |= c == '<' ? 1 : c == '=' ? 2 : 4;
				B.tp++;
			}
		}
		expr_prec(pr + 1);
		binary(op, rel);
	}
out:
	B.depth--;
}

static void expr(void)
{
	expr_prec(P_IMP);
}

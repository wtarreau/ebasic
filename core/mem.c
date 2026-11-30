/* SPDX-License-Identifier: MIT */
/*
 * ebasic - the arena: program lines, variables, arrays and strings.
 *
 * Program lines are records [len][line lo][line hi][tokens...][0], ended by
 * a zero length. Variables and arrays are entries [type][name length]
 * [entry size (16 bits)][name, padded][data], simple variables first, then
 * arrays, so that creating a simple variable only moves the arrays.
 * Simple variables are only created by assignments (reading an unknown one
 * gives 0 or ""), so pointers to them stay valid while an expression is
 * evaluated. Strings grow down from the top and are compacted when the
 * free space is exhausted, as in the old Microsoft interpreters.
 */

#define ENT_SIZE(p) (*(uint16_t *)((p) + 2))
#define ENT_DATA(p) ((p) + ALIGN(4 + (p)[1]))

static const union slot zero_slot;

static void clear_vars(void)
{
	B.arrs = B.arr_end = ALIGN(B.prog_end);
	B.str_bot = B.str_top;
	B.sp = B.csp = 0;
	B.data_line = B.mem;
	B.data_tp = NULL;
	B.onerr = B.in_err = 0;
	B.cont_line = NULL;
	memset(B.deftype, T_SNG, sizeof(B.deftype));
	ev_reset();
}

static unsigned mem_free(void)
{
	return B.str_bot - B.arr_end;
}

static void need(unsigned n)
{
	if (n > mem_free())
		err(E_MEM);
}

/* ---- program lines ---- */

/* first line >= n, or the end of the program */
static uint8_t *find_line(unsigned n)
{
	uint8_t *p = B.mem;

	while (*p && rd16(p + 1) < n)
		p += *p;
	return p;
}

/* line n which must exist, searched from the current line when possible */
static uint8_t *goto_line(unsigned n)
{
	uint8_t *p = B.mem;

	if (B.line >= B.mem && B.line < B.mem + B.prog_end && *B.line && rd16(B.line + 1) <= n)
		p = B.line;
	while (*p && rd16(p + 1) < n)
		p += *p;
	if (!*p || rd16(p + 1) != n)
		err(E_LINE);
	return p;
}

/* replaces, inserts or deletes (len 0) line n. Clears the variables. */
static void store_line(unsigned n, const uint8_t *txt, int len)
{
	uint8_t *p = find_line(n), *end = B.mem + B.prog_end;
	int rl = len + 4, del;

	if (*p && rd16(p + 1) == n) {
		del = *p;
		memmove(p, p + del, end - p - del);
		B.prog_end -= del;
		end -= del;
	} else if (!len)
		err(E_LINE);
	B.cont_line = NULL;
	if (len) {
		if (rl > 255)
			err(E_LBUF);
		if (B.prog_end + rl + AL > B.str_top) {
			clear_vars();
			err(E_MEM);
		}
		memmove(p + rl, p, end - p);
		p[0] = rl;
		p[1] = n;
		p[2] = n >> 8;
		memcpy(p + 3, txt, len);
		p[3 + len] = 0;
		B.prog_end += rl;
	}
	clear_vars();
}

static void prog_new(void)
{
	B.mem[0] = 0;
	B.prog_end = 1;
	clear_vars();
}

/* ---- variables ---- */

static uint8_t *ent_find(int t, const uint8_t *name, int nlen, unsigned from, unsigned to)
{
	uint8_t *p = B.mem + from, *e = B.mem + to;

	for (; p < e; p += ENT_SIZE(p))
		if (p[0] == t && p[1] == nlen && !memcmp(p + 4, name, nlen))
			return p;
	return NULL;
}

/* inserts an entry of <size> bytes at offset <at>, moving what follows */
static uint8_t *ent_new(unsigned at, unsigned size, int t, const uint8_t *name, int nlen)
{
	uint8_t *p = B.mem + at;

	need(size);
	memmove(p + size, p, B.arr_end - at);
	memset(p, 0, size);
	p[0] = t;
	p[1] = nlen;
	ENT_SIZE(p) = size;
	memcpy(p + 4, name, nlen);
	B.arr_end += size;
	return p;
}

/* simple variable or FN, created if <create> */
static union slot *var_get(int t, const uint8_t *name, int nlen, int create)
{
	uint8_t *p = ent_find(t, name, nlen, ALIGN(B.prog_end), B.arrs);

	if (!p) {
		if (!create)
			return (union slot *)&zero_slot;
		p = ent_new(B.arrs, ALIGN(4 + nlen) + AL, t, name, nlen);
		B.arrs += ENT_SIZE(p);
	}
	return (union slot *)ENT_DATA(p);
}

/* array data: [ndim (16 bits)][dims (16 bits each)], padded, elements */
static uint8_t *arr_new(int t, const uint8_t *name, int nlen, int nd, const int32_t *dim)
{
	uint32_t n = 1, sz;
	uint16_t *d;
	int i;

	for (i = 0; i < nd; i++) {
		if (dim[i] < 0)
			err(E_FUNC);
		n *= dim[i] + 1;
		if (n > 65535)
			err(E_MEM);
	}
	sz = ALIGN(4 + nlen) + ALIGN(2 + 2 * nd) + n * AL;
	if (sz > 65535)
		err(E_MEM);
	d = (uint16_t *)ent_new(B.arr_end, sz, t, name, nlen);
	d = (uint16_t *)ENT_DATA((uint8_t *)d);
	*d = nd;
	for (i = 0; i < nd; i++)
		d[i + 1] = dim[i] + 1;
	return (uint8_t *)d;
}

/* ---- strings ---- */

static unsigned gc_lim, gc_max, gc_len, gc_new;

static void v_find(struct sdesc *d)
{
	if (d->len && d->off >= B.str_bot && d->off < gc_lim && d->off >= gc_max) {
		gc_max = d->off;
		gc_len = d->len;
	}
}

static void v_move(struct sdesc *d)
{
	if (d->len && d->off == gc_max)
		d->off = gc_new;
}

/* calls f() for every string descriptor: variables, arrays, value stack */
static void walk(void (*f)(struct sdesc *))
{
	uint8_t *p = B.mem + ALIGN(B.prog_end), *e = B.mem + B.arr_end;
	union slot *s, *se;
	int i;

	for (; p < e; p += ENT_SIZE(p)) {
		if (p[0] != T_STR)
			continue;
		s = (union slot *)ENT_DATA(p);
		se = s + 1;
		if (p >= B.mem + B.arrs) {
			s = (union slot *)((uint8_t *)s + ALIGN(2 + 2 * *(uint16_t *)s));
			se = (union slot *)(p + ENT_SIZE(p));
		}
		for (; s < se; s++)
			f(&s->s);
	}
	for (i = 0; i < B.sp; i++)
		if (TYPE(B.vs[i].t) == T_STR)
			f(&B.vs[i].v.s);
}

/* Compaction: repeatedly moves the highest string not yet moved to the
 * top. Quadratic but tiny. Strings are never shared between variables,
 * except with the exact same offset and length, which v_move() handles.
 */
static void gc(void)
{
	gc_lim = gc_new = B.str_top;
	for (;;) {
		gc_max = 0;
		walk(v_find);
		if (!gc_max)
			break;
		gc_new -= gc_len;
		memmove(B.mem + gc_new, B.mem + gc_max, gc_len);
		walk(v_move);
		gc_lim = gc_max;
	}
	B.str_bot = gc_new;
}

/* Allocates n bytes of string space. May move every string. */
static uint8_t *str_alloc(unsigned n)
{
	if (n > 255)
		err(E_STRLEN);
	if (n > mem_free()) {
		gc();
		if (n > mem_free())
			err(E_STRSP);
	}
	B.str_bot -= n;
	return B.mem + B.str_bot;
}

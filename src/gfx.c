/* SPDX-License-Identifier: MIT */
/*
 * ebasic - graphics (BAS_GRAPHICS): PSET, PRESET, LINE, CIRCLE, PAINT,
 * DRAW, PALETTE, SCREEN and POINT, drawing in a framebuffer given by the
 * port with bas_gfx(), of BAS_GFX_BPP bits per pixel (4: 16 colors, two
 * pixels per byte, the left one in the high nibble; 8: 256 colors). The
 * area changed since the last time is passed to port_gfx_flush() when
 * the console output is flushed, so that a display is updated at the
 * same moments as the text.
 */
#if BAS_GRAPHICS

#define GFX_COLORS (1 << BAS_GFX_BPP)

/* 0-15: the CGA colors, then (256 colors) the 64 colors of 4 levels of
 * red, green and blue, the others black
 */
static void gfx_palette_reset(void)
{
	static const uint8_t cga[16] = {
		0x00, 0x02, 0x08, 0x0a, 0x20, 0x22, 0x24, 0x2a,
		0x15, 0x17, 0x1d, 0x1f, 0x35, 0x37, 0x3d, 0x3f,
	};
	int i, c;

	memset(B.pal, 0, sizeof(B.pal));
	for (i = 0; i < GFX_COLORS && i < 80; i++) {
		/* 6 bits rrggbb, 2 bits per component, scaled to 8 bits */
		c = i < 16 ? cga[i] : i - 16;
		B.pal[i] = (uint32_t)(c >> 4) * 0x550000 + (uint32_t)(c >> 2 & 3) * 0x5500 + (c & 3) * 0x55;
	}
}

/* Called before drawing. The text waiting in the output buffer is sent
 * first: on a console drawn on the same screen (an LCD), it would else be
 * drawn after, over the graphics, e.g. a CLS erasing what follows it.
 */
static void gfx_need(void)
{
	if (!B.fb)
		err(E_FUNC);
	if (B.olen)
		con_flush();
}

static void gfx_pset(int x, int y, int c)
{
	unsigned i;

	if ((unsigned)x >= B.gw || (unsigned)y >= B.gh)
		return;
	i = (unsigned)y * B.gw + x;
#if BAS_GFX_BPP == 4
	B.fb[i >> 1] = i & 1 ? (B.fb[i >> 1] & 0xf0) | c : (B.fb[i >> 1] & 0x0f) | c << 4;
#else
	B.fb[i] = c;
#endif
	i = y >> B.bsh;
	if (x < B.dx0[i])
		B.dx0[i] = x;
	if (x > B.dx1[i])
		B.dx1[i] = x;
	if (y < B.dy0[i])
		B.dy0[i] = y;
	if (y > B.dy1[i])
		B.dy1[i] = y;
}

static void gfx_clean(void)
{
	int i;

	for (i = 0; i < GFX_BANDS; i++) {
		B.dx0[i] = B.dy0[i] = 0xffff;
		B.dx1[i] = B.dy1[i] = 0;
	}
}

/* color of a pixel, -1 outside */
static int gfx_get(int x, int y)
{
	unsigned i;

	if ((unsigned)x >= B.gw || (unsigned)y >= B.gh)
		return -1;
	i = (unsigned)y * B.gw + x;
#if BAS_GFX_BPP == 4
	return i & 1 ? B.fb[i >> 1] & 15 : B.fb[i >> 1] >> 4;
#else
	return B.fb[i];
#endif
}

/* passes the changed area to the port */
/* Sends the changed bands, those next to each other together when this
 * does not send many more unchanged pixels (each transfer has a cost).
 */
static void gfx_flush(void)
{
	long a, b, u;
	int i, x0 = 0, y0 = 0, x1 = -1, y1 = 0;

	for (i = 0; i <= GFX_BANDS; i++) {
		if (i < GFX_BANDS && B.dx0[i] > B.dx1[i])
			continue;
		if (x1 >= 0 && i < GFX_BANDS && B.dy0[i] <= y1 + (1 << B.bsh)) {
			a = (long)(x1 - x0 + 1) * (y1 - y0 + 1);
			b = (long)(B.dx1[i] - B.dx0[i] + 1) * (B.dy1[i] - B.dy0[i] + 1);
			u = (long)((x1 > B.dx1[i] ? x1 : B.dx1[i]) - (x0 < B.dx0[i] ? x0 : B.dx0[i]) + 1) *
			    (B.dy1[i] - y0 + 1);
			if (u <= a + b + 2048) {
				x0 = x0 < B.dx0[i] ? x0 : B.dx0[i];
				x1 = x1 > B.dx1[i] ? x1 : B.dx1[i];
				y1 = B.dy1[i];
				continue;
			}
		}
		if (x1 >= 0)
			port_gfx_flush(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
		x1 = -1;
		if (i < GFX_BANDS) {
			x0 = B.dx0[i];
			x1 = B.dx1[i];
			y0 = B.dy0[i];
			y1 = B.dy1[i];
		}
	}
	gfx_clean();
}

static void gfx_box(int x0, int y0, int x1, int y1, int c)
{
	int x;

	if (x0 > x1)
		x = x0, x0 = x1, x1 = x;
	if (y0 > y1)
		x = y0, y0 = y1, y1 = x;
	/* clipped first, for huge boxes */
	if (x0 < 0)
		x0 = 0;
	if (y0 < 0)
		y0 = 0;
	if (x1 >= B.gw)
		x1 = B.gw - 1;
	if (y1 >= B.gh)
		y1 = B.gh - 1;
	for (; y0 <= y1; y0++)
		for (x = x0; x <= x1; x++)
			gfx_pset(x, y0, c);
}

static void gfx_cls(void)
{
	if (B.fb)
		gfx_box(0, 0, B.gw - 1, B.gh - 1, B.gbg);
}

/* Bresenham */
static void gfx_line(int x0, int y0, int x1, int y1, int c)
{
	int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
	int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
	int e = dx + dy, e2;

	for (;;) {
		gfx_pset(x0, y0, c);
		if (x0 == x1 && y0 == y1)
			break;
		e2 = 2 * e;
		if (e2 >= dy)
			e += dy, x0 += sx;
		if (e2 <= dx)
			e += dx, y0 += sy;
	}
}

static int gfx_color(void)
{
	return eval_range(0, GFX_COLORS - 1);
}

/* [STEP] (x, y), relative to the last point with STEP */
static void gfx_coord(int *x, int *y)
{
	int step = accept(T_STEP);

	expect('(');
	*x = eval_range(-32768, 32767);
	expect(',');
	*y = eval_range(-32768, 32767);
	expect(')');
	if (step)
		*x += B.lx, *y += B.ly;
}

/* an optional argument after a ',': not given if followed by ',' or the
 * end of the statement
 */
static int gfx_arg(void)
{
	return accept(',') && peek() != ',' && !eos(peek());
}

static int iround(num x)
{
	return (int)m_floor(x + (num)0.5);
}

/* Scanline flood fill from (x, y) of the pixels which are neither of the
 * border color nor already of color c. The stack of seeds (pairs of
 * int16) lives in the free memory between the arrays and the strings.
 */
static void gfx_paint(int x, int y, int c, int bd)
{
	int16_t *base = (int16_t *)(B.mem + ((B.arr_end + 1) & ~1)), *sp = base;
	int16_t *lim = (int16_t *)(B.mem + B.str_bot) - 2;
	int xl, xr, ny, in, p;

#define INSIDE(x, y) ((p = gfx_get(x, y)) >= 0 && p != bd && p != c)
	if (!INSIDE(x, y))
		return;
	*sp++ = x, *sp++ = y;
	while (sp > base) {
		y = *--sp, x = *--sp;
		if (!INSIDE(x, y))
			continue;
		for (xl = x; INSIDE(xl - 1, y); xl--)
			;
		for (xr = x; INSIDE(xr + 1, y); xr++)
			;
		for (x = xl; x <= xr; x++)
			gfx_pset(x, y, c);
		for (ny = y - 1; ny <= y + 1; ny += 2) {
			for (in = 0, x = xl; x <= xr; x++) {
				if (!INSIDE(x, ny))
					in = 0;
				else if (!in) {
					if (sp >= lim)
						err(E_MEM);
					*sp++ = x, *sp++ = ny;
					in = 1;
				}
			}
		}
	}
#undef INSIDE
}

/* CIRCLE [STEP](x,y), r [, [c] [, [start] [, [end] [, aspect]]]]: drawn
 * as segments of about 2 pixels; negative angles draw a radius too
 */
static void st_circle(void)
{
	int x, y, c = B.gfg, px = 0, py = 0, nx, ny, n, i, rad0 = 0, rad1 = 0;
	num r, a0 = 0, a1 = 2 * PI, asp = 1, rx, ry, t;

	gfx_coord(&x, &y);
	expect(',');
	r = eval_num();
	if (gfx_arg())
		c = gfx_color();
	if (gfx_arg()) {
		a0 = eval_num();
		rad0 = a0 < 0;
	}
	if (gfx_arg()) {
		a1 = eval_num();
		rad1 = a1 < 0;
	}
	if (gfx_arg())
		asp = eval_num();
	gfx_need();
	if (a0 < 0)
		a0 = -a0;
	if (a1 < 0)
		a1 = -a1;
	if (a0 > 2 * PI + (num).001 || a1 > 2 * PI + (num).001 || r < 0)
		err(E_FUNC);
	if (a1 <= a0)
		a1 += 2 * PI;
	rx = ry = r;
	if (asp < 1)
		ry = r * asp;
	else
		rx = r / asp;
	n = (int)((rx + ry) * (a1 - a0) / 4) + 4;
	for (i = 0; i <= n; i++) {
		t = a0 + (a1 - a0) * i / n;
		nx = x + iround(rx * m_sin(t + PI / 2));
		ny = y - iround(ry * m_sin(t));
		if (i)
			gfx_line(px, py, nx, ny, c);
		else if (rad0)
			gfx_line(x, y, nx, ny, c);
		px = nx, py = ny;
	}
	if (rad1)
		gfx_line(x, y, px, py, c);
	B.lx = x, B.ly = y;
}

/* LINE [[STEP](x1,y1)]-[STEP](x2,y2) [, [c] [, B[F]]] */
static void st_gline(void)
{
	int x0 = B.lx, y0 = B.ly, x1, y1, c = B.gfg, box = 0;

	if (peek() == '(' || peek() == T_STEP)
		gfx_coord(&x0, &y0);
	/* a STEP of the second point is relative to the first one */
	B.lx = x0, B.ly = y0;
	expect('-');
	gfx_coord(&x1, &y1);
	if (gfx_arg())
		c = gfx_color();
	if (accept(',')) {
		expect('B');
		box = 1 + accept('F');
	}
	gfx_need();
	if (box == 2)
		gfx_box(x0, y0, x1, y1, c);
	else if (box) {
		gfx_line(x0, y0, x1, y0, c);
		gfx_line(x1, y0, x1, y1, c);
		gfx_line(x1, y1, x0, y1, c);
		gfx_line(x0, y1, x0, y0, c);
	} else
		gfx_line(x0, y0, x1, y1, c);
	B.lx = x1, B.ly = y1;
}

/* PAINT [STEP](x,y) [, [c] [, border]] */
static void st_paint(void)
{
	int x, y, c = B.gfg, bd;

	gfx_coord(&x, &y);
	if (gfx_arg())
		c = gfx_color();
	bd = c;
	if (gfx_arg())
		bd = gfx_color();
	gfx_need();
	gfx_paint(x, y, c, bd);
	B.lx = x, B.ly = y;
}

/* a number in a DRAW string, 1 if absent */
static int draw_num(const char **pp, int def)
{
	const char *p = *pp;
	int n = 0, neg = 0;

	while (*p == ' ')
		p++;
	if (*p == '-' || *p == '+')
		neg = *p++ == '-';
	if (!is_digit(*p))
		return def;
	while (is_digit(*p))
		n = n * 10 + *p++ - '0';
	*pp = p;
	return neg ? -n : n;
}

/* DRAW "commands": U D L R E F G H [n] move by n (default 1) in the 8
 * directions, M x,y to a point (relative with a sign), prefixes B (move
 * without drawing) and N (come back after), C n color, S n scale (in
 * quarters of pixels, default 4), A n rotation by n * 90 degrees, TA n
 * rotation by n degrees, P c,b paint
 */
static void st_draw(void)
{
	static const int8_t dirs[] = { 0, -1, 0, 1, -1, 0, 1, 0, 1, -1, 1, 1, -1, 1, -1, -1 };
	char buf[256], *q;
	const char *p;
	unsigned n;
	int c = B.gfg, sc = 4, ang = 0, nomove, nodraw, k, d, x, y, rel;
	num dx, dy, ca, sa;

	expr();
	p = (const char *)top_str(&n);
	memcpy(buf, p, n);
	buf[n] = 0;
	B.sp--;
	gfx_need();
	for (p = buf; *p; ) {
		nomove = nodraw = 0;
		for (;;) {
			while (*p == ' ' || *p == ';')
				p++;
			k = *p & ~32;
			if (k == 'B')
				nodraw = 1;
			else if (k == 'N')
				nomove = 1;
			else
				break;
			p++;
		}
		if (!*p)
			break;
		p++;
		q = strchr("UDLREFGH", k);
		if (q && k) {
			d = draw_num(&p, 1);
			dx = (num)dirs[(q - "UDLREFGH") * 2] * d * sc / 4;
			dy = (num)dirs[(q - "UDLREFGH") * 2 + 1] * d * sc / 4;
			goto move;
		}
		switch (k) {
		case 'M':
			while (*p == ' ')
				p++;
			rel = *p == '+' || *p == '-';
			x = draw_num(&p, 0);
			while (*p == ' ')
				p++;
			if (*p++ != ',')
				err(E_FUNC);
			y = draw_num(&p, 0);
			if (rel) {
				dx = (num)x * sc / 4;
				dy = (num)y * sc / 4;
				goto move;
			}
			x -= B.lx;
			y -= B.ly;
			goto line;
		case 'C':
			c = draw_num(&p, 0);
			if (c < 0 || c >= GFX_COLORS)
				err(E_FUNC);
			continue;
		case 'S':
			sc = draw_num(&p, 4);
			if (sc < 1 || sc > 255)
				err(E_FUNC);
			continue;
		case 'A':
			ang = draw_num(&p, 0) * 90;
			continue;
		case 'T':
			if ((*p++ & ~32) != 'A')
				err(E_FUNC);
			ang = draw_num(&p, 0);
			continue;
		case 'P':
			x = draw_num(&p, -1);
			if (*p++ != ',')
				err(E_FUNC);
			y = draw_num(&p, -1);
			if (x < 0 || x >= GFX_COLORS || y < 0 || y >= GFX_COLORS)
				err(E_FUNC);
			gfx_paint(B.lx, B.ly, x, y);
			continue;
		default:
			err(E_FUNC);
		}
	move:
		/* rotated counterclockwise as seen on the screen */
		ca = m_sin(ang * PI / 180 + PI / 2);
		sa = m_sin(ang * PI / 180);
		x = iround(dx * ca + dy * sa);
		y = iround(dy * ca - dx * sa);
	line:
		if (!nodraw)
			gfx_line(B.lx, B.ly, B.lx + x, B.ly + y, c);
		if (!nomove)
			B.lx += x, B.ly += y;
	}
}

/* PALETTE alone restores the default colors, PALETTE n, &HRRGGBB */
static void st_palette(void)
{
	int n;

	if (eos(peek())) {
		gfx_palette_reset();
	} else {
		n = gfx_color();
		expect(',');
		B.pal[n] = eval_range(0, 0xffffff);
	}
	/* the whole screen shows new colors */
	if (B.fb) {
		gfx_pset(0, 0, gfx_get(0, 0));
		gfx_pset(B.gw - 1, B.gh - 1, gfx_get(B.gw - 1, B.gh - 1));
	}
}

static void st_graphics(int c)
{
	int x, y;

	switch (c) {
	case T_PSET:
	case T_PRESET:
		gfx_coord(&x, &y);
		c = c == T_PSET ? B.gfg : B.gbg;
		if (gfx_arg())
			c = gfx_color();
		gfx_need();
		gfx_pset(x, y, c);
		B.lx = x, B.ly = y;
		break;
	case T_LINE:
		st_gline();
		break;
	case T_CIRCLE:
		st_circle();
		break;
	case T_PAINT:
		st_paint();
		break;
	case T_DRAW:
		st_draw();
		break;
	case T_PALETTE:
		st_palette();
		break;
	case T_SCREEN:
		/* one mode: the arguments are ignored, the screen cleared */
		while (!eos(peek())) {
			if (!accept(','))
				expr(), B.sp--;
		}
		con_cls();
		break;
	}
}

/* ---- port interface ---- */

int bas_gfx(void *fb, int w, int h)
{
	if (fb && (w < 1 || h < 1 || w > 32767 || h > 32767))
		return -1;
	B.fb = fb;
	B.gw = fb ? w : 0;
	B.gh = fb ? h : 0;
	B.lx = w / 2;
	B.ly = h / 2;
	for (B.bsh = 0; (B.gh - 1) >> B.bsh >= GFX_BANDS; B.bsh++)
		;
	gfx_clean();
	gfx_cls();
	return 0;
}

const uint32_t *bas_gfx_palette(void)
{
	return B.pal;
}

int bas_gfx_get(int x, int y)
{
	return gfx_get(x, y);
}

#endif

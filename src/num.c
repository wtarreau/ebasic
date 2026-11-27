/* SPDX-License-Identifier: MIT */
/*
 * ebasic - numbers: parsing, formatting and math functions. Everything is
 * done with plain arithmetic so that neither printf nor the libm are
 * needed. Series are summed until the terms stop changing the sum, which
 * adapts them to single or double precision.
 */

#define PI  ((num)3.14159265358979323846)
#define LN2 ((num)0.69314718055994530942)
/* ln(2) and pi/2 in two parts: k * HI is exact for the k we use */
#if BAS_DOUBLE
#define LN2_HI  6.93147180369123816490e-01
#define LN2_LO  1.90821492927058770002e-10
#define PIO2_HI 1.57079632673412561417e+00
#define PIO2_LO 6.07710050650619224932e-11
#else
#define LN2_HI  0.693145751953125f
#define LN2_LO  1.428606765330187e-06f
#define PIO2_HI 1.5703125f
#define PIO2_LO 4.8382679489661923e-04f
#endif

static int is_bad(num x)
{
	/* NaN or infinity */
	return x != x || x - x != 0;
}

static num chk(num x)
{
	if (is_bad(x))
		err(E_OV);
	return x;
}

/* 10^e, by squaring */
static num pow10i(int e)
{
	num r = 1, b = 10;

	while (e) {
		if (e & 1)
			r *= b;
		b *= b;
		e >>= 1;
	}
	return r;
}

/* floor(log10(x)) for x > 0 */
static int ilog10(num x)
{
	int e = 0;

	if (x >= 1)
		while (x >= pow10i(e + 1))
			e++;
	else
		while (x < 1 / pow10i(-e))
			e--;
	return e;
}

static num scale10(num x, int e)
{
	/* in two steps for denormals */
	if (e < -30 || e > 30)
		x = scale10(x, e / 2), e -= e / 2;
	return e < 0 ? x / pow10i(-e) : x * pow10i(e);
}

/* Parses an unsigned number: digits[.digits][E|D[+-]digits][!#%] or &H/&O.
 * Integers without '.', exponent nor '!'/'#' which fit become T_INT.
 * Returns 0 if there is no number at *pp.
 */
static int parse_num(const uint8_t **pp, struct val *v)
{
	const uint8_t *p = *pp, *q;
	mant_t m = 0;
	int e = 0, ex = 0, nd = 0, flt = 0, neg = 0, b = 8, c;

	if (*p == '&') {
		if ((*++p | 32) == 'h')
			b = 16, p++;
		else if ((*p | 32) == 'o')
			p++;
		for (;; p++) {
			c = *p | 32;
			c = is_digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99;
			if (c >= b)
				break;
			m = m * b + c;
		}
		v->t = T_INT;
		v->v.i = (int32_t)m;
		goto done;
	}
	for (;; p++) {
		c = *p;
		if (is_digit(c)) {
			nd++;
			if (m < ((mant_t)-1 - 9) / 10) {
				m = m * 10 + c - '0';
				e -= flt;
			} else if (!flt)
				e++;
		} else if (c == '.' && !flt)
			flt = 1;
		else
			break;
	}
	if (!nd && !flt)
		return 0;
	c = *p | 32;
	if (c == 'e' || c == 'd') {
		q = p + 1;
		if (*q == '-' || *q == '+')
			neg = *q++ == '-';
		if (is_digit(*q)) {
			for (; is_digit(*q); q++)
				if (ex < 1000)
					ex = ex * 10 + *q - '0';
			e += neg ? -ex : ex;
			flt = 1;
			p = q;
		}
	}
	if (*p == '!' || *p == '#')
		flt = 1, p++;
	else if (*p == '%')
		p++;
	if (!flt && !e && m <= 0x7fffffff) {
		v->t = T_INT;
		v->v.i = (int32_t)m;
	} else {
		v->t = T_SNG;
		v->v.f = chk(scale10((num)m, e));
	}
done:
	*pp = p;
	return 1;
}

/* Error of the product p = a * b, so that a * b = p + error exactly
 * (Dekker). Contracting it into fused multiply-adds would break it.
 */
#if BAS_DOUBLE
#define SPLIT 134217729.0
#define KMAX  22            /* highest exact power of 10 */
#else
#define SPLIT 4097.0f
#define KMAX  10
#endif
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("fp-contract=off")))
#endif
static num prod_err(num a, num b, num p)
{
#ifdef __clang__
#pragma clang fp contract(off)
#endif
	num c, ah, al, bh, bl;

	c = SPLIT * a;
	ah = c - (c - a);
	al = a - ah;
	c = SPLIT * b;
	bh = c - (c - b);
	bl = b - bh;
	return ((ah * bh - p) + ah * bl + al * bh) + al * bl;
}

/* GW-BASIC style: "-1.5", ".25", "1E+07", "1.234568E-05". Returns length */
static int fmt_num(char *buf, num x)
{
	char d[NDIG + 1], *p = buf;
	mant_t m, lim = 1, q;
	int e, k, nd, i;
	num y, f;

	if (x < 0) {
		*p++ = '-';
		x = -x;
	}
	if (x == 0) {
		*p++ = '0';
		return p - buf;
	}
	for (i = 0; i < NDIG; i++)
		lim *= 10;
	/* m = x * 10^k rounded, with NDIG digits */
	e = ilog10(x);
	k = NDIG - 1 - e;
	if (k >= 0) {
		if (k > KMAX) {
			x = scale10(x, k - KMAX);
			k = KMAX;
		}
		f = pow10i(k);
		y = x * f;
		f = prod_err(x, f, y);
		m = (mant_t)y;
		m += y - m - (num)0.5 >= -f;
	} else if (x < (num)((mant_t)-1 / 2)) {
		/* integral: integer division */
		for (q = 1; k++; q *= 10)
			;
		m = ((mant_t)x + q / 2) / q;
	} else
		m = (mant_t)(scale10(x, k) + (num)0.5);
	if (m >= lim) {
		m = (m + 5) / 10;
		e++;
	}
	for (nd = NDIG; nd--; m /= 10)
		d[nd] = '0' + m % 10;
	for (nd = NDIG; d[nd - 1] == '0'; nd--)
		;
	if (e >= -2 && e < NDIG) {
		/* fixed notation */
		if (e < 0) {
			*p++ = '.';
			for (i = -1; i > e; i--)
				*p++ = '0';
		}
		for (i = 0; i < nd || i <= e; i++) {
			if (i == e + 1 && e >= 0)
				*p++ = '.';
			*p++ = i < nd ? d[i] : '0';
		}
		return p - buf;
	}
	*p++ = d[0];
	if (nd > 1) {
		*p++ = '.';
		for (i = 1; i < nd; i++)
			*p++ = d[i];
	}
	*p++ = EXPCH;
	*p++ = e < 0 ? '-' : '+';
	if (e < 0)
		e = -e;
	if (e >= 100)
		*p++ = '0' + e / 100;
	*p++ = '0' + e / 10 % 10;
	*p++ = '0' + e % 10;
	return p - buf;
}

/* unsigned conversion in base 8/10/16, returns length */
static int fmt_uint(char *buf, uint32_t v, unsigned b)
{
	char t[12];
	int n = 0, i;

	do {
		t[n++] = "0123456789ABCDEF"[v % b];
		v /= b;
	} while (v);
	for (i = 0; i < n; i++)
		buf[i] = t[n - 1 - i];
	return n;
}

static int fmt_int(char *buf, int32_t v)
{
	if (v < 0) {
		*buf = '-';
		return 1 + fmt_uint(buf + 1, -(uint32_t)v, 10);
	}
	return fmt_uint(buf, v, 10);
}

static num m_floor(num x)
{
	num t;

	if (x >= MANT_MAX || x <= -(num)MANT_MAX)
		return x;  /* already integral */
	t = (num)(smant_t)x;
	return t > x ? t - 1 : t;
}

#if BAS_LIBM
#include <math.h>
#if BAS_DOUBLE
#define m_sqrt sqrt
#define m_exp  exp
#define m_log  log
#define m_sin  sin
#define m_atn  atan
#else
#define m_sqrt sqrtf
#define m_exp  expf
#define m_log  logf
#define m_sin  sinf
#define m_atn  atanf
#endif
#else

static num m_sqrt(num x)
{
	num r = 1, s = 1;
	int i;

	if (x == 0)
		return 0;
	/* x = y * s^2 with y in [0.25, 4) */
	while (x >= 4)
		x /= 4, s *= 2;
	while (x < (num)0.25)
		x *= 4, s /= 2;
	for (i = 0; i < 6; i++)
		r = (r + x / r) / 2;
	return r * s;
}

/* Taylor series: terms t, t*f/n, t*f/n/(n+1) ... (step 1) or t,
 * t*f/(n*(n+1)), t*f/(n*(n+1))*f/((n+2)*(n+3)) ... (step 2)
 */
static num series(num t, num f, int n, int step)
{
	num s = 0;

	while (s + t != s) {
		s += t;
		t *= f / (step == 2 ? n * (n + 1) : n);
		n += step;
	}
	return s;
}

static num m_exp(num x)
{
	num r;
	int k = 0;

	if (x > 88 * (1 + 7 * BAS_DOUBLE))
		err(E_OV);
	if (x < -88 * (1 + 7 * BAS_DOUBLE))
		return 0;
	/* exp(x) = exp(r) * 2^k with |r| <= ln(2)/2 */
	k = (int)m_floor(x / LN2 + (num)0.5);
	r = series(1, x - k * LN2_HI - k * LN2_LO, 1, 1);
	for (; k > 0; k--)
		r *= 2;
	for (; k < 0; k++)
		r /= 2;
	return r;
}

static num m_log(num x)
{
	num s;
	int k = 0;

	/* x = y * 2^k with y in [0.7, 1.4) */
	while (x >= (num)1.4)
		x /= 2, k++;
	while (x < (num)0.7)
		x *= 2, k--;
	/* log(y) = 2 * (s + s^3/3 + s^5/5 ...) with s = (y-1)/(y+1) */
	s = (x - 1) / (x + 1);
	x = s * s;
	{
		num t = s, sum = 0;
		int n = 1;

		while (sum + t / n != sum) {
			sum += t / n;
			t *= x;
			n += 2;
		}
		s = sum;
	}
	return k * LN2_HI + (2 * s + k * LN2_LO);
}

/* sin(x) for any x */
static num m_sin(num x)
{
	int q;

	/* x = r + q * pi/2, |r| <= pi/4 */
	num k = m_floor(x / (PI / 2) + (num)0.5);

	x = x - k * PIO2_HI - k * PIO2_LO;
	q = (int)(k - 4 * m_floor(k / 4));
	if (q & 1)
		x = series(1, -x * x, 1, 2);      /* cos(r) */
	else
		x = series(x, -x * x, 2, 2);      /* sin(r) */
	return q & 2 ? -x : x;
}

static num m_atn(num x)
{
	num r = 0, t, f;
	int n = 1, inv = 0, h = 1;

	if (x < 0)
		return -m_atn(-x);
	if (x > 1)
		x = 1 / x, inv = 1;
	/* atn(x) = 2 * atn(x / (1 + sqrt(1 + x^2))) */
	for (; x > (num)0.2; h *= 2)
		x = x / (1 + m_sqrt(1 + x * x));
	f = -x * x;
	for (t = x; r + t / n != r; t *= f, n += 2)
		r += t / n;
	r *= h;
	return inv ? PI / 2 - r : r;
}
#endif

/* x^y = x^n * exp(f * log(x)) with n = floor(y), f = y - n in [0, 1) */
static num m_pow(num x, num y)
{
	num r = 1, f = m_floor(y);
	int32_t n;

	if (f > 1023 || f < -1024) {
		if (x <= 0)
			err(E_FUNC);
		return chk(m_exp(y * m_log(x)));
	}
	n = (int32_t)f;
	f = y - f;
	if (f != 0) {
		if (x <= 0) {
			if (x == 0 && y > 0)
				return 0;
			err(E_FUNC);
		}
		r = f == (num)0.5 ? m_sqrt(x) : m_exp(f * m_log(x));
	}
	if (n < 0) {
		if (x == 0)
			err(E_DIV0);
		x = 1 / x;
		n = -n;
	}
	for (; n; n >>= 1, x *= x)
		if (n & 1)
			r *= x;
	return chk(r);
}

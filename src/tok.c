/* SPDX-License-Identifier: MIT */
/*
 * ebasic - keywords: crunching typed lines into tokens, and listing them.
 *
 * Keywords become one byte (0x80 + index). They are only recognized at the
 * start of a word and when not followed by a letter or '$' (except FN), so
 * that TOTAL or NAME$ are valid variable names. Numbers, names and spaces
 * are kept as typed (names in upper case). Strings, REM, ' comments and
 * DATA are copied verbatim.
 */

#define X(id, s) s
static const char kwtab[] = KEYWORDS(X);
#undef X

static int kw_end(int c)
{
	return (c >= 'a' && c <= 'z') || c == '$';
}

/* name followed by a letter or '$' (unless it ends with '$') does not match */
static int name_end(const char *name, int n, const char *s)
{
	int c = s[n];

	return name[n - 1] == '$' || (!is_alpha(c & ~32) && c != '$');
}

/* returns the token for the keyword at s (upper case) and its length;
 * extensions are returned as T_EXT + (index << 8)
 */
static int kw_match(const char *s, int *len)
{
	const char *k = kwtab;
	int t = T_FIRST + 1, i, c;

	for (; *k; t++) {
		for (i = 0;; i++) {
			c = k[i];
			if ((c & ~32) != (s[i] & ~32) || (c == '$' && s[i] != '$'))
				break;
			if (kw_end(c)) {
				if (t == T_FN || name_end(k, i + 1, s)) {
					*len = i + 1;
					return t;
				}
				break;
			}
		}
		while (!kw_end(*k++))
			;
	}
	for (t = 0; t < ext_count(); t++) {
		k = ext_at(t)->name;
		for (i = 0; k[i] && k[i] == (s[i] & (is_alpha(s[i] & ~32) ? ~32 : ~0)); i++)
			;
		if (!k[i] && name_end(k, i, s)) {
			*len = i;
			return T_EXT + (t << 8);
		}
	}
	return 0;
}

static const char *kw_name(int t, int *len)
{
	const char *k = kwtab;
	int n;

	for (; t > T_FIRST + 1; t--)
		while (!kw_end(*k++))
			;
	for (n = 1; !kw_end(k[n - 1]); n++)
		;
	*len = n;
	return k;
}

/* upper case name of token t into buf */
static char *kw_copy(int t, char *buf)
{
	int len, i;
	const char *k = kw_name(t, &len);

	for (i = 0; i < len; i++)
		buf[i] = k[i] & ~(k[i] >= 'a' ? 32 : 0);
	buf[len] = 0;
	return buf;
}

/* crunches s into B.cbuf, returns the length */
static int crunch(const char *s)
{
	uint8_t *o = B.cbuf;
	int c, len, t, data = 0;

	while ((c = (uint8_t)*s)) {
		if (c == '"') {
			do
				*o++ = *s++;
			while (*s && *s != '"');
			if (*s)
				*o++ = *s++;
			continue;
		}
		if (data) {
			data = c != ':';
			*o++ = *s++;
			continue;
		}
		if (c == '\'')
			goto raw;
		if (c >= 'a' && c <= 'z')
			c -= 32;
		if (is_alpha(c)) {
			t = kw_match(s, &len);
			if (t >= T_EXT) {
				*o++ = T_EXT;
				*o++ = 0x40 + (t >> 8);
				s += len;
				continue;
			}
			if (t) {
				*o++ = t;
				s += len;
				if (t == T_REM)
					goto raw;
				data = t == T_DATA;
				continue;
			}
			while (is_alnum(c) || c == '.') {
				*o++ = c;
				c = *++s;
				if (c >= 'a' && c <= 'z')
					c -= 32;
			}
			continue;
		}
		if (is_digit(c) || c == '.') {
			/* keep the exponent "E" from being taken for a keyword */
			while (is_digit(c) || c == '.') {
				*o++ = c;
				c = *++s;
			}
			if ((c | 32) == 'e' || (c | 32) == 'd') {
				t = s[1] == '-' || s[1] == '+';
				if (is_digit(s[1 + t])) {
					*o++ = c & ~32;
					s++;
					if (t)
						*o++ = *s++;
					while (is_digit(*s))
						*o++ = *s++;
				}
			}
			continue;
		}
		if (c == '&') {
			/* &H1F, &O17 */
			do {
				*o++ = c;
				c = *++s;
				if (c >= 'a' && c <= 'z')
					c -= 32;
			} while (is_alnum(c));
			continue;
		}
		if (c == '?')
			c = T_PRINT;
		else if (c < ' ' || c >= 0x7f)
			c = ' ';
		*o++ = c;
		s++;
	}
	return o - B.cbuf;
raw:
	while (*s)
		*o++ = *s++;
	return o - B.cbuf;
}

/* lists one line to the current output channel */
static void list_line(const uint8_t *p)
{
	char buf[8];
	const char *k;
	int c, len, quote = 0, raw = 0;

	outs(buf, fmt_uint(buf, rd16(p + 1), 10));
	outc(' ');
	for (p += 3; (c = *p); p++) {
		if (c == '"')
			quote ^= 1;
		if (quote || raw || c < 0x80) {
			if (raw == T_DATA && c == ':')
				raw = 0;
			if (c == '\'' && !quote)
				raw = 1;
			outc(c);
			continue;
		}
		if (c == T_EXT) {
			out_str(ext_at(*++p - 0x40)->name);
			continue;
		}
		k = kw_name(c, &len);
		while (len--) {
			c = *k++;
			outc(c >= 'a' ? c - 32 : c);
		}
		c = p[0];
		if (c == T_REM || c == T_DATA)
			raw = c;
	}
	out_nl();
}

/* SPDX-License-Identifier: MIT */
/*
 * ebasic - files: LOAD, SAVE, MERGE, FILES, KILL, NAME, and sequential
 * files (OPEN, CLOSE, PRINT #, WRITE #, INPUT #, LINE INPUT #, EOF, LOF).
 * Programs are stored as text, as with GW-BASIC's SAVE "name",A.
 */

static struct bfile *och_file(void)
{
	return B.och < 0 ? &B.tf : &B.files[B.och - 1];
}

static int file_getc(struct bfile *f)
{
	int n;

	if (f->pos == f->len) {
		n = port_fs_read(f->h, f->buf, sizeof(f->buf));
		if (n <= 0)
			return -1;
		f->len = n;
		f->pos = 0;
	}
	return f->buf[f->pos++];
}

static void file_flush(struct bfile *f)
{
	int n = f->len;

	f->len = 0;
#if BAS_NET
	/* the connection of ON HTTPD */
	if (f->mode == 'H') {
		net_httpd_write(f->buf, n);
		return;
	}
#endif
	if (n && port_fs_write(f->h, f->buf, n) != n)
		err(E_DISKFULL);
}

static void file_byte(struct bfile *f, int c)
{
	f->buf[f->len++] = c;
	if (f->len == sizeof(f->buf))
		file_flush(f);
}

static void file_putc(struct bfile *f, int c)
{
	f->col = c == '\n' ? 0 : f->col + 1;
#if BAS_FILE_UTF8
	if (f->utf && ((c < 0x20 && c != '\n' && c != '\t') || c >= 0x7f)) {
		char b[3];
		int i, n = utf8_out(b, cp_ucs(c));

		for (i = 0; i < n; i++)
			file_byte(f, (uint8_t)b[i]);
		return;
	}
#endif
	file_byte(f, c);
}

#if BAS_FILE_UTF8
static int file_getc_v(void *f)
{
	return file_getc(f);
}
#endif

static void file_close(struct bfile *f)
{
	void *h = f->h;

	if (!h)
		return;
	if (f->mode != 'I')
		file_flush(f);
	f->h = NULL;
#if BAS_NET
	if (f->mode == 'H') {
		net_httpd_end();
		return;
	}
#endif
	port_fs_close(h);
}

static void files_close(void)
{
	int i;

	for (i = 0; i < BAS_FILES; i++)
		file_close(&B.files[i]);
}

/* opens <name> into f with mode 'I', 'O' or 'A' */
static void file_open(struct bfile *f, const char *name, int mode)
{
	if (f->h)
		err(E_FOPEN);
	f->h = port_fs_open(name, mode == 'I' ? "r" : mode == 'O' ? "w" : "a");
	if (!f->h)
		err(mode == 'I' ? E_NOFILE : E_FNAME);
	f->mode = mode;
	f->pos = f->len = f->col = f->utf = 0;
}

/* open file #n, of mode 'I' for reading or 'O' for writing, any if 0 */
static struct bfile *file_get(int n, int mode)
{
	struct bfile *f;

	if (n < 1 || n > BAS_FILES || !(f = &B.files[n - 1])->h)
		err(E_FILENUM);
	if (mode && (mode == 'I') != (f->mode == 'I'))
		err(E_FMODE);
	return f;
}

static void file_out(int n)
{
	file_get(n, 'O');
	B.och = n;
}

static num file_func(int fn, int n)
{
	struct bfile *f = file_get(n, 0);
	long sz;

	if (fn == T_EOF) {
		if (f->mode != 'I')
			return 0;
		if (f->pos == f->len) {
			if (file_getc(f) < 0)
				return -1;
			f->pos--;
		}
		return 0;
	}
	if (f->mode == 'H')
		return 0;
	sz = port_fs_size(f->h);
	return sz < 0 ? 0 : sz + (f->mode == 'I' ? 0 : f->len);
}

/* the part of a path after the last '/' or a device name ("SD:") */
static char *base_name(char *s)
{
	char *b = s;

	for (; *s; s++)
		if (*s == '/' || *s == ':')
			b = s + 1;
	return b;
}

/* evaluates a file name into buf (FNAME_MAX bytes), adding ".bas" if
 * <ext> and its last component has no '.'
 */
/* length of the device prefix of s ("SD:"), 0 if none */
static int dev_len(const char *s)
{
	int i;

	for (i = 0; is_alpha(s[i] & ~32); i++)
		;
	return i && s[i] == ':' ? i + 1 : 0;
}

/* the full path of name into out (FNAME_MAX): on the device it names or
 * the current one (in capitals), from the top for "/..." or else from
 * the current directory, with "." and ".." resolved, not above the top.
 * A final '/' stays, as it designates a directory.
 */
static void path_full(const char *name, char *out)
{
	char tmp[2 * FNAME_MAX];
	const char *p, *e;
	int nd = dev_len(name), d, k, n, i;

	/* the device, then the directory unless absolute, then the name */
	if (nd) {
		d = nd;
		memcpy(tmp, name, d);
	} else {
		d = dev_len(B.cwd);
		memcpy(tmp, B.cwd, d);
	}
	k = d;
	if (!nd && *name != '/') {
		n = strlen(B.cwd + d);
		memcpy(tmp + k, B.cwd + d, n);
		k += n;
		tmp[k++] = '/';
	}
	n = strlen(name + nd);
	if (k + n >= (int)sizeof(tmp))
		err(E_FNAME);
	memcpy(tmp + k, name + nd, n + 1);
	for (i = 0; i < d; i++)
		out[i] = tmp[i] >= 'a' && tmp[i] <= 'z' ? tmp[i] - 32 : tmp[i];
	k = d;
	for (p = tmp + d; *p; p = *e ? e + 1 : e) {
		for (e = p; *e && *e != '/'; e++)
			;
		n = e - p;
		if (!n || (n == 1 && *p == '.'))
			continue;
		if (n == 2 && p[0] == '.' && p[1] == '.') {
			if (k == d)
				err(E_FNAME);
			while (k > d && out[k - 1] != '/')
				k--;
			k -= k > d;
			continue;
		}
		if (k + n + 1 > FNAME_MAX - 6)
			err(E_FNAME);
		if (k > d)
			out[k++] = '/';
		memcpy(out + k, p, n);
		k += n;
	}
	n = strlen(name);
	if (n && name[n - 1] == '/' && k > d)
		out[k++] = '/';
	out[k] = 0;
}

/* the current directory, ready for a name to be appended */
static void path_dir(char *buf)
{
	int n = strlen(B.cwd);

	memcpy(buf, B.cwd, n);
	if (n && B.cwd[n - 1] != ':')
		buf[n++] = '/';
	buf[n] = 0;
}

static char *file_name(char *buf, int ext)
{
	char raw[FNAME_MAX];
	unsigned n;
	uint8_t *p;

	expr();
	p = top_str(&n);
	B.sp--;
	if (!n || n > FNAME_MAX - 5 || memchr(p, 0, n))
		err(E_FNAME);
	memcpy(raw, p, n);
	raw[n] = 0;
	path_full(raw, buf);
	n = strlen(buf);
	if (ext && !strchr(base_name(buf), '.'))
		memcpy(buf + n, ".bas", 5);
	return buf;
}

/* reads a line of f into B.lbuf, returns its length or -1 at the end */
static int file_line(struct bfile *f)
{
	int c, n = 0;

	c = file_getc(f);
	if (c < 0)
		return -1;
	for (; c >= 0 && c != '\n'; c = file_getc(f)) {
#if BAS_FILE_UTF8
		if (f->utf && c >= 0x80)
			c = utf8_in(c, file_getc_v, f);
#endif
		if (c != '\r' && n < LINE_MAX)
			B.lbuf[n++] = c;
	}
	B.lbuf[n] = 0;
	return n;
}

/* INPUT #n, vars / LINE INPUT #n, var$ */
static void file_input(int line)
{
	struct bfile *f = file_get(eval_int(), 'I');
	const uint8_t *p;
	union slot *v;
	int t, c, n, q;

	expect(',');
	do {
		v = var_ref(1, &t);
		if (line) {
			if (t != T_STR)
				err(E_TYPE);
			if ((n = file_line(f)) < 0)
				err(E_PASTEND);
			push_bytes(B.lbuf, n);
			assign(v, t);
			return;
		}
		/* fields end with ',' or a new line, outside quotes */
		do
			c = file_getc(f);
		while (c == ' ' || c == '\r' || c == '\n');
		if (c < 0)
			err(E_PASTEND);
		for (n = q = 0; c >= 0 && (q || (c != ',' && c != '\n' && (c != ' ' || t == T_STR))); c = file_getc(f)) {
			q ^= c == '"';
			if (c != '\r' && n < LINE_MAX)
				B.lbuf[n++] = c;
		}
		B.lbuf[n] = 0;
		p = (const uint8_t *)B.lbuf;
		parse_item(&p, t, 0);
		assign(v, t);
	} while (accept(','));
}

/* OPEN "name" FOR INPUT|OUTPUT|APPEND AS [#]n, or OPEN "I|O|A", [#]n, "name" */
static void st_open(void)
{
	char name[FNAME_MAX];
	int mode, n, c;

	file_name(name, 0);
	if (accept(T_FOR)) {
		c = peek();
		mode = c == T_INPUT ? 'I' : c == T_OUTPUT ? 'O' : c == T_APPEND ? 'A' : 0;
		if (!mode)
			err(E_SYNTAX);
		B.tp++;
		expect(T_AS);
		accept('#');
		n = eval_int();
	} else {
		mode = name[0] & ~32;
		if (name[1] || (mode != 'I' && mode != 'O' && mode != 'A'))
			err(E_FMODE);
		expect(',');
		accept('#');
		n = eval_int();
		expect(',');
		file_name(name, 0);
	}
	if (n < 1 || n > BAS_FILES)
		err(E_FILENUM);
	file_open(&B.files[n - 1], name, mode);
}

static void st_close(void)
{
	if (eos(peek()))
		files_close();
	else
		do {
			accept('#');
			file_close(file_get(eval_int(), 0));
		} while (accept(','));
}

/* a program line from a file: CR and empty lines are ignored */
static void load_text_line(const char *s, int n)
{
	if (n > LINE_MAX)
		err(E_LBUF);
	memcpy(B.lbuf, s, n);
	while (n && (B.lbuf[n - 1] == '\r' || B.lbuf[n - 1] == ' '))
		n--;
	B.lbuf[n] = 0;
	if (n)
		do_line(B.lbuf, 0);
}

/* LOAD "name"[,R] (mode 0), RUN "name" (1), MERGE "name" (2) */
static void st_load(int mode)
{
	char name[FNAME_MAX];
	int n, c, utf = 0;

	file_name(name, 1);
	/* ,R runs it, ,U converts it from UTF-8 */
	while (accept(',')) {
		c = peek();
		if (c == 'U' && BAS_FILE_UTF8)
			utf = 1;
		else if (c == 'R' && mode != 2)
			mode = 1;
		else
			err(E_SYNTAX);
		B.tp++;
	}
	file_open(&B.tf, name, 'I');
	B.tf.utf = utf;
	if (mode != 2) {
		files_close();
		prog_new();
	}
	while ((n = file_line(&B.tf)) >= 0)
		load_text_line(B.lbuf, n);
	file_close(&B.tf);
	B.noprompt = 0;
	stop_run();
	if (mode == 1) {
		B.tp = (uint8_t *)"";
		statement(T_RUN);
	}
}

static void st_save(void)
{
	char name[FNAME_MAX];
	uint8_t *p;

	int c, utf = 0;

	file_name(name, 1);
	/* ,A is the text format (the only one), ,U converts it to UTF-8 */
	while (accept(',')) {
		c = peek();
		if (c == 'U' && BAS_FILE_UTF8)
			utf = 1;
		else if (c != 'A')
			err(E_SYNTAX);
		B.tp++;
	}
	file_open(&B.tf, name, 'O');
	B.tf.utf = utf;
	B.och = -1;
	for (p = B.mem; *p; p += *p)
		list_line(p);
	B.och = 0;
	file_close(&B.tf);
}

/* glob with '*' and '?', backtracking on the last '*' only */
static int match(const char *p, const char *s)
{
	const char *bp = NULL, *bs = NULL;

	while (*s) {
		if (*p == '*') {
			bp = ++p;
			bs = s;
		} else if (*p == '?' || *p == *s) {
			p++;
			s++;
		} else if (bp) {
			p = bp;
			s = ++bs;
		} else
			return 0;
	}
	while (*p == '*')
		p++;
	return !*p;
}

/* names in 14-column zones, directories followed by '/' */
static int files_cb(void *pat, const char *name, long size)
{
	int n = strlen(name) + (size < 0);

	if (match(pat, name)) {
		if (B.cx && B.cx + n >= B.cols)
			out_nl();
		out_str(name);
		if (size < 0)
			outc('/');
		do
			outc(' ');
		while (B.cx % 14 && B.cx < B.cols - 1);
	}
	return poll_break();
}

/* FILES ["dir" | "[dir/]pattern"] */
static void st_files(void)
{
	char path[FNAME_MAX], *pat = "*", *b;

	strcpy(path, B.cwd);
	if (!eos(peek())) {
		file_name(path, 0);
		b = base_name(path);
		/* a directory without pattern lists it all */
		if (*b && !strchr(b, '*') && !strchr(b, '?') && port_fs_list(path, files_cb, pat) >= 0)
			goto done;
		if (b > path && b[-1] == ':') {
			/* keep the device name, "SD:*.bas" -> "SD:", "*.bas" */
			memmove(b + 1, b, strlen(b) + 1);
			b++;
		}
		pat = *b ? b : pat;
		if (b > path)
			b[-1] = 0;
		else
			*path = 0;
	}
	if (port_fs_list(path, files_cb, pat) < 0)
		err(E_NOFILE);
done:
	line_start();
}

/* KILL "name", NAME "old" AS "new" */
static void st_kill(int c)
{
	char a[FNAME_MAX], b[FNAME_MAX];
	void *h;

	file_name(a, 0);
	if (c == T_KILL) {
		if (port_fs_remove(a))
			err(E_NOFILE);
		return;
	}
	expect(T_AS);
	file_name(b, 0);
	h = port_fs_open(b, "r");
	if (h) {
		port_fs_close(h);
		err(E_EXISTS);
	}
	if (port_fs_rename(a, b))
		err(E_NOFILE);
}

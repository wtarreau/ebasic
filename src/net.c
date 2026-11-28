/* SPDX-License-Identifier: MIT */
/*
 * ebasic - networking (BAS_NET), over the port's port_tcp_*() functions:
 *
 *   LISTEN port [, password$]   the console goes to the next telnet client
 *   LISTEN, LISTEN OFF          shows the listener, closes it
 *   HTTPRECV url$ [, file$]     GET into a file (default: the URL's name)
 *   HTTPSEND url$, file$        PUT a file
 *   HTTPGET$(url$)              GET, returns the body
 *   HTTPPOST$(url$, data$)      POST a form, returns the body
 *   HTTPPUT url$, data$         PUT a string
 *   HTTPSTS                     status of the last request (200, 404...)
 *   URLENC$(s$), URLDEC$(s$)    %XX encoding for URLs and forms
 *
 * A client is accepted while the console waits for a line in direct mode:
 * the console moves to it (after the password, if any), and comes back
 * when it leaves or types SYSTEM. A port without other console (the Unix
 * port's -l) calls bas_listen() instead, then SYSTEM quits as usual.
 *
 * HTTP is 1.0 with "Connection: close", a Host header and Content-Length
 * for bodies sent; the response's body ends with the connection or after
 * its Content-Length. No HTTPS, no redirections.
 */
#if BAS_NET

static void out_uint(unsigned n);
static int in_prog(void);

static struct {
	struct bas_stream s;       /* the console over the session */
	struct bas_stream *local;  /* the console before it */
	int lsn, h, http;          /* listener, session, request: -1 if none */
	int port, serve, status;   /* serve: bas_listen(); status: HTTPSTS */
	void *f;                   /* file of HTTPRECV/HTTPSEND */
	uint8_t buf[64], pos, len, ts, dead;
	uint8_t last, tsaved;      /* the client typed last; tstate valid */
	uint8_t hbuf[128], hpos, hlen;
	char pw[32];
} N = { .lsn = -1, .h = -1, .http = -1 };

/* the local console's screen during a session, and the session's while
 * the output is elsewhere (in .bss, unlike N)
 */
static union {
	uint8_t b[BAS_CON_STATE];
	long long align;
} net_saved, net_tstate;

/* ---- the telnet session */

/* a byte from the client, telnet commands and the LF or NUL after CR
 * removed; BAS_TIMEOUT, or BAS_EOF once it is gone
 */
static int tel_raw(int ms)
{
	int c, n;

	for (;;) {
		while (N.pos < N.len) {
			c = N.buf[N.pos++];
			switch (N.ts) {
			case 0:
				if (c == 13)
					N.ts = 5;
				if (c != 255)
					return c;
				N.ts = 1;
				break;
			case 1:
				if (c == 255) {
					N.ts = 0;
					return c;
				}
				N.ts = c == 250 ? 3 : c >= 251 ? 2 : 0;
				break;
			case 2:
				N.ts = 0;
				break;
			case 3:
				if (c == 255)
					N.ts = 4;
				break;
			case 4:
				N.ts = c == 240 ? 0 : 3;
				break;
			case 5:
				N.ts = 0;
				if (c != 10 && c != 0)
					N.pos--;
				break;
			}
		}
		if (N.dead)
			return BAS_EOF;
		n = port_tcp_read(N.h, N.buf, sizeof(N.buf), ms);
		if (n == BAS_TIMEOUT)
			return BAS_TIMEOUT;
		if (n <= 0) {
			N.dead = 1;
			return BAS_EOF;
		}
		N.pos = 0;
		N.len = n;
	}
}

/* 255 is doubled, as telnet's IAC. Once the session is over, the stream
 * leads to the local console, for those which kept it (CONSOLE)
 */
static int tel_write(struct bas_stream *s, const void *buf, int len)
{
	const uint8_t *p = buf, *q;
	int n, done = len;

	(void)s;
	if (N.h < 0)
		return N.local->write(N.local, buf, len);
	while (len > 0 && !N.dead) {
		q = memchr(p, 255, len);
		n = q ? (int)(q - p) + 1 : len;
		if (port_tcp_write(N.h, p, n) < 0 || (q && port_tcp_write(N.h, q, 1) < 0))
			N.dead = 1;
		p += n;
		len -= n;
	}
	return N.dead ? -1 : done;
}

static void net_flush_keys(void)
{
	B.ka_len = 0;
	B.pb_len = 0;
	B.fx = NULL;
}

/* the client left: the console comes back (unless it went elsewhere
 * meanwhile, e.g. to the LCD), and in direct mode (or when there is no
 * other console) the prompt
 */
static void net_end(void)
{
	port_tcp_close(N.h);
	N.h = -1;
	N.tsaved = N.last = 0;
	if (B.con == &N.s)
		bas_console_switch(N.local, NULL, net_saved.b);
	net_flush_keys();
	line_start();
	out_str("Session closed\n");
	if (!B.running || N.serve) {
		stop_run();
		LONGJMP(B.jb);
	}
}

/* the client's keys, and those of the local console (terminal, buttons,
 * keyboard), polled every 50 ms: all of them type
 */
static int tel_getch(struct bas_stream *s, int ms)
{
	int c, slice;

	(void)s;
	if (N.h < 0)
		return N.local->getch(N.local, ms);
	for (;;) {
		c = N.local->getch(N.local, 0);
		if (c >= 0) {
			N.last = 0;
			return c;
		}
		slice = ms < 0 || ms > 50 ? 50 : ms;
		c = tel_raw(slice);
		if (c == BAS_EOF) {
			net_end();
			return BAS_TIMEOUT;
		}
		if (c >= 0)
			N.last = 1;
		if (c != BAS_TIMEOUT || (ms >= 0 && (ms -= slice) <= 0))
			return c;
	}
}

/* 0 if the password was given (3 tries, 30 s each) */
static int net_login(void)
{
	char b[sizeof(N.pw)];
	int i, n, c;

	for (i = 0; i < 3; i++) {
		tel_write(NULL, "Password: ", 10);
		for (n = 0;;) {
			c = tel_raw(30000);
			if (c < 0)
				return -1;
			if (c == '\r' || c == '\n')
				break;
			if (n < (int)sizeof(b) - 1)
				b[n++] = c;
		}
		b[n] = 0;
		tel_write(NULL, "\r\n", 2);
		if (!strcmp(b, N.pw))
			return 0;
		port_sleep_ms(1000);
	}
	tel_write(NULL, "Wrong password\r\n", 16);
	return -1;
}

/* a client waiting is taken: the console moves to it, the prompt follows */
static void net_accept(void)
{
	/* IAC WILL ECHO, IAC WILL SUPPRESS-GO-AHEAD: character mode */
	static const uint8_t nego[] = { 255, 251, 1, 255, 251, 3 };
	char peer[48];
	int h;

	h = port_tcp_accept(N.lsn, peer, sizeof(peer));
	if (h < 0)
		return;
	N.h = h;
	N.pos = N.len = N.ts = N.dead = N.tsaved = 0;
	port_tcp_write(h, nego, sizeof(nego));
	if (*N.pw && net_login() < 0) {
		port_tcp_close(h);
		N.h = -1;
		return;
	}
	line_start();
	out_str("Session from ");
	out_str(peer);
	out_nl();
	con_flush();
	memset(&N.s, 0, sizeof(N.s));
	N.s.getch = tel_getch;
	N.s.write = tel_write;
	N.s.flags = BAS_STREAM_TTY | BAS_STREAM_CRLF;
	N.local = B.con;
	bas_console_switch(&N.s, net_saved.b, NULL);
	net_flush_keys();
	out_str("ebasic " BAS_VERSION "\n");
	out_uint(mem_free());
	out_str(" Bytes free\n");
	LONGJMP(B.jb);
}

/* reads the console for stream_getc(): while it waits for a line in
 * direct mode, a client of the listener is accepted (every 100 ms). While
 * a session exists but the output is elsewhere (CONSOLE "LCD"), the
 * client still types, read at least every 20 ms.
 */
static int net_getch(int timeout)
{
	int c, slice;

	while (N.h >= 0 && B.con != &N.s) {
		/* the client's bytes first: those following an ESC came with
		 * it, and must not wait for the local console's timeout
		 */
		c = tel_raw(0);
		if (c == BAS_EOF) {
			net_end();
			continue;
		}
		if (c >= 0) {
			N.last = 1;
			return c;
		}
		slice = timeout < 0 || timeout > 20 ? 20 : timeout;
		c = B.con->getch(B.con, slice);
		if (c != BAS_TIMEOUT) {
			N.last = 0;
			return c;
		}
		if (timeout >= 0 && (timeout -= slice) <= 0)
			return c;
	}
	N.last = 0;
	if (N.lsn < 0 || N.h >= 0 || B.running || timeout >= 0)
		return B.con->getch(B.con, timeout);
	for (;;) {
		net_accept();
		c = B.con->getch(B.con, 100);
		if (c != BAS_TIMEOUT)
			return c;
	}
}

/* bas_console_switch() leaving the session saves its screen, and
 * restores it when coming back
 */
static void net_switch(void **save, const void **restore, struct bas_stream *to)
{
	if (B.con == &N.s && N.h >= 0 && !*save) {
		*save = net_tstate.b;
		N.tsaved = 1;
	}
	if (to == &N.s && !*restore && N.tsaved)
		*restore = net_tstate.b;
}

int bas_console_net(int last)
{
	if (N.h < 0)
		return -1;
	if (last && !N.last)
		return 0;
	if (B.con != &N.s)
		bas_console_switch(&N.s, NULL, NULL);
	return 1;
}

/* SYSTEM in a session started by LISTEN ends it: 1 if so */
static int net_system(void)
{
	if (N.h < 0 || N.serve)
		return 0;
	stop_run();
	net_end();
	return 1;
}

int bas_listen(int port, const char *password)
{
	if (N.lsn >= 0 || port < 1 || port > 65535)
		return -1;
	N.lsn = port_tcp_listen(port);
	if (N.lsn < 0)
		return -1;
	N.port = port;
	N.serve = 1;
	*N.pw = 0;
	if (password)
		strncat(N.pw, password, sizeof(N.pw) - 1);
	return 0;
}

static void x_listen(int func)
{
	char w[4], pw[sizeof(N.pw)];
	long port;

	if (func)
		err(E_SYNTAX);
	if (bas_arg_end()) {
		if (N.lsn < 0) {
			out_str("Not listening\n");
			return;
		}
		out_str("Listening on port ");
		out_uint(N.port);
		out_str(N.h >= 0 ? ", a client is connected\n" : "\n");
		return;
	}
	if (bas_arg_word(w, sizeof(w))) {
		if (strcmp(w, "OFF"))
			err(E_SYNTAX);
		/* without other console, nobody could come back */
		if (N.serve)
			err(E_FUNC);
		if (N.lsn >= 0)
			port_tcp_close(N.lsn);
		N.lsn = -1;
		return;
	}
	port = bas_arg_int();
	if (port < 1 || port > 65535)
		err(E_FUNC);
	if (N.lsn >= 0)
		err(E_INUSE);
	*pw = 0;
	if (bas_arg_next())
		bas_arg_str(pw, sizeof(pw));
	if (!bas_arg_end())
		err(E_SYNTAX);
	N.lsn = port_tcp_listen(port);
	if (N.lsn < 0)
		err(E_NODEV);
	memcpy(N.pw, pw, sizeof(pw));
	N.port = port;
	N.serve = 0;
}

/* ---- HTTP */

/* the request's connection and file, also on errors */
static void http_close(void)
{
	if (N.http >= 0)
		port_tcp_close(N.http);
	N.http = -1;
	if (N.f)
		port_fs_close(N.f);
	N.f = NULL;
}

static void http_fail(int code)
{
	http_close();
	err(code);
}

/* <len> bytes of the response into <buf>, at most 10 s apart; 0 at its
 * end. ^C stops (as "Break"), like a timeout ("Device Timeout").
 */
static int http_read(void *buf, int len)
{
	int n, t;

	if (N.hpos < N.hlen) {
		n = N.hlen - N.hpos;
		if (n > len)
			n = len;
		memcpy(buf, N.hbuf + N.hpos, n);
		N.hpos += n;
		return n;
	}
	for (t = 0;; t += 100) {
		n = port_tcp_read(N.http, buf, len, 100);
		if (n != BAS_TIMEOUT)
			break;
		if (bas_break()) {
			http_close();
			LONGJMP(B.jb);
		}
		if (t >= 10000)
			http_fail(E_DEVTO);
	}
	return n < 0 ? 0 : n;
}

static int http_getc(void)
{
	int n;

	if (N.hpos >= N.hlen) {
		n = http_read(N.hbuf, sizeof(N.hbuf));
		if (n <= 0)
			return -1;
		N.hpos = 0;
		N.hlen = n;
	}
	return N.hbuf[N.hpos++];
}

static void http_write(const void *buf, int len)
{
	if (len > 0 && port_tcp_write(N.http, buf, len) < 0)
		http_fail(E_IO);
}

static int lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* 1 if <s> starts with <pfx> (in lower case), whatever the case */
static int prefix(const char *s, const char *pfx)
{
	while (*pfx && lower(*s) == *pfx)
		s++, pfx++;
	return !*pfx;
}

static char *put_str(char *o, const char *s)
{
	while (*s)
		*o++ = *s++;
	return o;
}

static char *put_dec(char *o, unsigned long v)
{
	char d[12], *p = d + sizeof(d);

	do
		*--p = '0' + v % 10;
	while (v /= 10);
	while (p < d + sizeof(d))
		*o++ = *p++;
	return o;
}

/* connects to the server of "http://host[:port][/path]" and sends the
 * request, with a body of <blen> bytes to follow if blen >= 0
 */
static void http_request(const char *method, const char *url, const char *type, long blen)
{
	char req[400], host[64], *o = req;
	const char *h, *e, *path;
	unsigned n;
	long port = 80;

	/* the file of HTTPSEND is already open */
	if (N.http >= 0)
		port_tcp_close(N.http);
	N.http = -1;
	N.status = 0;
	N.hpos = N.hlen = 0;
	if (!prefix(url, "http://"))
		err(E_FNAME);
	h = url + 7;
	for (e = h; *e && *e != '/' && *e != ':'; e++)
		;
	n = e - h;
	if (!n || n >= sizeof(host))
		err(E_FNAME);
	memcpy(host, h, n);
	host[n] = 0;
	if (*e == ':') {
		for (port = 0, e++; is_digit(*e) && port <= 65535; e++)
			port = port * 10 + *e - '0';
		if (port < 1 || port > 65535)
			err(E_FNAME);
	}
	if (*e && *e != '/')
		err(E_FNAME);
	path = *e ? e : "/";
	if (strlen(path) + strlen(url) + 200 > sizeof(req))
		err(E_FNAME);
	N.http = port_tcp_connect(host, port);
	if (N.http < 0)
		err(E_NODEV);
	o = put_str(o, method);
	*o++ = ' ';
	o = put_str(o, path);
	o = put_str(o, " HTTP/1.0\r\nHost: ");
	/* host[:port] as in the URL */
	memcpy(o, h, e - h);
	o += e - h;
	o = put_str(o, "\r\nUser-Agent: ebasic/" BAS_VERSION "\r\nConnection: close\r\n");
	if (type) {
		o = put_str(o, "Content-Type: ");
		o = put_str(o, type);
		o = put_str(o, "\r\n");
	}
	if (blen >= 0) {
		o = put_str(o, "Content-Length: ");
		o = put_dec(o, blen);
		o = put_str(o, "\r\n");
	}
	o = put_str(o, "\r\n");
	http_write(req, o - req);
}

/* the status line and the headers: returns the Content-Length, or -1.
 * A status other than 2xx is an error: 404 "File not found", 401 and 403
 * "Permission Denied", others "Device I/O Error" (HTTPSTS gives it).
 */
static long http_reply(void)
{
	char line[128];
	const char *p;
	long clen = -1;
	int n, c, first = 1;

	for (;;) {
		for (n = 0;;) {
			c = http_getc();
			if (c < 0)
				http_fail(E_IO);
			if (c == '\n')
				break;
			if (c != '\r' && n < (int)sizeof(line) - 1)
				line[n++] = c;
		}
		line[n] = 0;
		if (first) {
			p = strchr(line, ' ');
			if (!prefix(line, "http/") || !p)
				http_fail(E_IO);
			while (*p == ' ')
				p++;
			for (N.status = 0; is_digit(*p); p++)
				N.status = N.status * 10 + *p - '0';
			first = 0;
			continue;
		}
		if (!n)
			break;
		if (prefix(line, "content-length:")) {
			for (p = line + 15; *p == ' '; p++)
				;
			for (clen = 0; is_digit(*p); p++)
				clen = clen * 10 + *p - '0';
		}
	}
	if (N.status < 200 || N.status > 299)
		http_fail(N.status == 404 ? E_NOFILE : N.status == 401 || N.status == 403 ? E_PERM : E_IO);
	return clen;
}

/* the body into <buf> (at most <size> bytes, "String too long" beyond),
 * returns its length
 */
static int http_body_str(char *buf, int size, long clen)
{
	int n = 0, r;

	for (;;) {
		r = http_read(buf + n, size - n);
		if (r <= 0)
			break;
		n += r;
		if (clen >= 0 && n >= clen)
			break;
		if (n >= size)
			http_fail(E_STRLEN);
	}
	if (clen >= 0 && n < clen)
		http_fail(E_IO);
	http_close();
	return clen >= 0 ? (int)clen : n;
}

/* HTTPGET$(url$), HTTPPOST$(url$, data$): the body of the response */
static void http_str(int post)
{
	char url[256], data[256], body[256];
	int n = 0;
	long clen;

	bas_arg_str(url, sizeof(url));
	if (post) {
		if (!bas_arg_next())
			err(E_SYNTAX);
		n = bas_arg_str(data, sizeof(data));
	}
	http_request(post ? "POST" : "GET", url,
	             post ? "application/x-www-form-urlencoded" : NULL, post ? n : -1);
	if (post)
		http_write(data, n);
	clen = http_reply();
	n = http_body_str(body, sizeof(body) - 1, clen);
	bas_ret_str(body, n);
}

static void x_httpget(int func)
{
	if (!func)
		err(E_SYNTAX);
	http_str(0);
}

static void x_httppost(int func)
{
	if (!func)
		err(E_SYNTAX);
	http_str(1);
}

/* HTTPPUT url$, data$ */
static void x_httpput(int func)
{
	char url[256], data[256];
	int n;

	if (func)
		err(E_SYNTAX);
	bas_arg_str(url, sizeof(url));
	if (!bas_arg_next())
		err(E_SYNTAX);
	n = bas_arg_str(data, sizeof(data));
	/* a typo is told before the transfer, not after */
	if (!bas_arg_end())
		err(E_SYNTAX);
	http_request("PUT", url, "application/octet-stream", n);
	http_write(data, n);
	http_reply();
	http_close();
}

/* transfers go through a buffer after the arrays: 4 kB when the memory
 * allows, written in full to files (whole sectors for FAT on SD cards)
 */
static int xfer_buf(void)
{
	int size = mem_free() >= 4096 + 512 ? 4096 : 1024;

	need(size);
	return size;
}

/* progress of a transfer of <total> bytes (<0 if unknown) in direct
 * mode: 32 dots for the whole (from 64 kB), or one per 32 kB; <n> < 0
 * starts
 */
static unsigned long xfer_t0;

static void xfer_dots(long n, long total)
{
	static long dots;

	if (n < 0) {
		dots = 0;
		xfer_t0 = port_ms();
		return;
	}
	if (in_prog() || (total >= 0 && total < 65536))
		return;
	/* dot k when n reaches k/32 of the total */
	while (total < 0 ? n >= (dots + 1) * 32768 :
	       dots < 32 && n >= (long)((long long)total * (dots + 1) / 32)) {
		outc('.');
		con_flush();
		dots++;
	}
}

/* "n bytes received in s s", after the dots */
static void xfer_done(long n, const char *what)
{
	unsigned long ms = port_ms() - xfer_t0;

	if (in_prog())
		return;
	if (B.cx)
		out_nl();
	out_uint(n);
	out_str(what);
	out_uint((ms + 500) / 1000);
	out_str(" s\n");
}

/* HTTPRECV url$ [, file$ | dir$]: without a name, or with a directory
 * (ending with '/' or ':'), the last part of the URL's path is used
 */
static void x_httprecv(int func)
{
	char url[256], name[FNAME_MAX];
	const char *b, *e;
	uint8_t *buf;
	unsigned nl = 0;
	long clen, n = 0;
	int r, size, len, end;

	if (func)
		err(E_SYNTAX);
	bas_arg_str(url, sizeof(url));
	path_dir(name);
	if (bas_arg_next())
		file_name(name, 0);
	if (!bas_arg_end())
		err(E_SYNTAX);
	nl = strlen(name);
	if (!nl || name[nl - 1] == '/' || name[nl - 1] == ':') {
		e = strchr(url, '?');
		if (!e)
			e = url + strlen(url);
		for (b = e; b > url && b[-1] != '/'; b--)
			;
		if (b <= url + 7 || b == e || nl + (unsigned)(e - b) >= sizeof(name))
			err(E_FNAME);
		memcpy(name + nl, b, e - b);
		name[nl + (e - b)] = 0;
	}
	size = xfer_buf();
	http_close();
	http_request("GET", url, NULL, -1);
	clen = http_reply();
	/* opened only now: an error leaves an existing file alone */
	N.f = port_fs_open(name, "w");
	if (!N.f)
		http_fail(E_FNAME);
	buf = B.mem + B.arr_end;
	xfer_dots(-1, clen);
	for (end = 0; !end;) {
		/* the buffer is filled before being written */
		for (len = 0; len < size && (clen < 0 || n + len < clen); len += r) {
			r = http_read(buf + len, clen >= 0 && clen - n - len < size - len ?
			              (int)(clen - n - len) : size - len);
			if (r <= 0) {
				end = 1;
				break;
			}
		}
		if (len && port_fs_write(N.f, buf, len) != len)
			http_fail(E_DISKFULL);
		n += len;
		xfer_dots(n, clen);
		if (clen >= 0 && n >= clen)
			end = 1;
	}
	http_close();
	if (clen >= 0 && n < clen)
		err(E_IO);
	xfer_done(n, " bytes received in ");
}

/* HTTPSEND url$, file$ */
static void x_httpsend(int func)
{
	char url[256], name[FNAME_MAX];
	uint8_t *buf;
	long size, n = 0;
	int r, bsize;

	if (func)
		err(E_SYNTAX);
	bas_arg_str(url, sizeof(url));
	if (!bas_arg_next())
		err(E_SYNTAX);
	file_name(name, 0);
	if (!bas_arg_end())
		err(E_SYNTAX);
	bsize = xfer_buf();
	http_close();
	N.f = port_fs_open(name, "r");
	if (!N.f)
		err(E_NOFILE);
	size = port_fs_size(N.f);
	if (size < 0)
		http_fail(E_IO);
	buf = B.mem + B.arr_end;
	http_request("PUT", url, "application/octet-stream", size);
	xfer_dots(-1, size);
	while (n < size) {
		r = port_fs_read(N.f, buf, bsize);
		if (r <= 0)
			break;
		http_write(buf, r);
		n += r;
		xfer_dots(n, size);
		if (bas_break()) {
			http_close();
			LONGJMP(B.jb);
		}
	}
	if (n < size)
		http_fail(E_IO);
	http_reply();
	http_close();
	xfer_done(n, " bytes sent in ");
}

static void x_httpsts(int func)
{
	if (!func)
		err(E_SYNTAX);
	bas_ret_int(N.status);
}

/* ---- URL encoding */

static void x_urlenc(int func)
{
	static const char hex[] = "0123456789ABCDEF";
	char s[256], o[256];
	int n, i, k = 0, c;

	if (!func)
		err(E_SYNTAX);
	n = bas_arg_str(s, sizeof(s));
	for (i = 0; i < n; i++) {
		c = (uint8_t)s[i];
		if (is_alnum(c) || (unsigned)(c - 'a') < 26 || c == '-' || c == '_' || c == '.' || c == '~') {
			if (k >= 255)
				err(E_STRLEN);
			o[k++] = c;
			continue;
		}
		if (k >= 253)
			err(E_STRLEN);
		o[k++] = '%';
		o[k++] = hex[c >> 4];
		o[k++] = hex[c & 15];
	}
	bas_ret_str(o, k);
}

static int hexval(int c)
{
	return is_digit(c) ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
}

/* '+' is a space, as in forms */
static void x_urldec(int func)
{
	char s[256];
	int n, i, k = 0;

	if (!func)
		err(E_SYNTAX);
	n = bas_arg_str(s, sizeof(s));
	for (i = 0; i < n; i++) {
		if (s[i] == '%' && i + 2 < n && hexval(s[i + 1]) >= 0 && hexval(s[i + 2]) >= 0) {
			s[k++] = hexval(s[i + 1]) << 4 | hexval(s[i + 2]);
			i += 2;
		} else
			s[k++] = s[i] == '+' ? ' ' : s[i];
	}
	bas_ret_str(s, k);
}

/* ---- JSON */

/* a JSON document read from a string, or from a file ("@name") */
struct js {
	const uint8_t *p, *e;      /* the string, or the file's buffer */
	void *f;
	int la;                    /* the byte looked ahead, -1 at the end */
	uint8_t buf[128];
};

static void js_next(struct js *j)
{
	int n;

	if (j->p == j->e && j->f) {
		n = port_fs_read(j->f, j->buf, sizeof(j->buf));
		j->p = j->buf;
		j->e = j->buf + (n > 0 ? n : 0);
	}
	j->la = j->p < j->e ? *j->p++ : -1;
}

static int js_get(void *arg)
{
	struct js *j = arg;
	int c = j->la;

	js_next(j);
	return c;
}

static void js_ws(struct js *j)
{
	while (j->la == ' ' || j->la == '\t' || j->la == '\r' || j->la == '\n')
		js_next(j);
}

static void js_fail(struct js *j, int e)
{
	if (j->f)
		port_fs_close(j->f);
	j->f = NULL;
	err(e);
}

static void js_put(struct js *j, char *o, int *k, int c)
{
	if (*k >= 255)
		js_fail(j, E_STRLEN);
	o[(*k)++] = c;
}

/* CP437 code of Unicode u, '?' if none */
static int js_char(unsigned u)
{
#if BAS_CHARSET
	int c = cp_find(u);

	return c == 0xff && u != 0xa0 ? '?' : c;
#else
	return u < 0x80 ? (int)u : '?';
#endif
}

/* the string at the look ahead '"', unescaped into o (up to max bytes,
 * the rest is dropped when <j> is not the result), returns its length
 */
static int js_str(struct js *j, char *o, int max)
{
	unsigned u, v;
	int k = 0, c, i;

	js_next(j);
	while ((c = js_get(j)) != '"') {
		if (c < 0)
			js_fail(j, E_FUNC);
		if (c == '\\') {
			c = js_get(j);
			switch (c) {
			case 'b': c = 8; break;
			case 'f': c = 12; break;
			case 'n': c = 10; break;
			case 'r': c = 13; break;
			case 't': c = 9; break;
			case 'u':
				for (u = 0, i = 0; i < 4; i++) {
					v = hexval(js_get(j));
					if (v > 15)
						js_fail(j, E_FUNC);
					u = u << 4 | v;
				}
				/* a surrogate pair is outside of the charset anyway */
				c = js_char(u);
				break;
			}
		}
#if BAS_CHARSET
		else if (c >= 0x80)
			c = utf8_in(c, js_get, j);
#endif
		if (k < max)
			o[k++] = c;
		else if (max == 255)
			js_fail(j, E_STRLEN);
	}
	return k;
}

/* skips the value at the look ahead, copied without blanks into o when
 * not NULL
 */
static void js_skip(struct js *j, char *o, int *k)
{
	int depth = 0, str = 0, c;

	js_ws(j);
	if (j->la == '"' || j->la == '{' || j->la == '[') {
		do {
			c = js_get(j);
			if (c < 0)
				js_fail(j, E_FUNC);
			if (str) {
				if (c == '\\') {
					if (o)
						js_put(j, o, k, c);
					c = js_get(j);
				} else if (c == '"')
					str = 0;
			} else if (c == '"')
				str = 1;
			else if (c == '{' || c == '[')
				depth++;
			else if (c == '}' || c == ']')
				depth--;
			else if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
				continue;
			if (o)
				js_put(j, o, k, c);
		} while (depth || str);
		return;
	}
	/* numbers, true, false, null */
	while (j->la >= 0 && !strchr(",}] \t\r\n", j->la)) {
		if (o)
			js_put(j, o, k, j->la);
		js_next(j);
	}
}

/* JSONDEC$(doc$, path$): the value at path$ ("a.b[2].c") in the JSON
 * text doc$, or in file "name" for doc$ = "@name": a string unescaped,
 * a number, true, false and null as their text, an object or an array
 * as its JSON text, "" if missing.
 */
static void x_jsondec(int func)
{
	char doc[256], path[64], key[FNAME_MAX], o[256];
	const char *q, *e;
	struct js j;
	int n, k = 0, kl;
	long idx;

	if (!func)
		err(E_SYNTAX);
	n = bas_arg_str(doc, sizeof(doc));
	if (!bas_arg_next())
		err(E_SYNTAX);
	bas_arg_str(path, sizeof(path) - 1);
	path[sizeof(path) - 1] = 0;
	j.f = NULL;
	j.p = (const uint8_t *)doc;
	j.e = j.p + n;
	if (n && doc[0] == '@') {
		doc[n] = 0;
		if (n == 1 || n > FNAME_MAX - 5 || memchr(doc, 0, n))
			err(E_FNAME);
		path_full(doc + 1, key);
		j.f = port_fs_open(key, "r");
		if (!j.f)
			err(E_NOFILE);
		j.p = j.e = j.buf;
	}
	js_next(&j);
	for (q = path; *q;) {
		js_ws(&j);
		if (*q == '[') {
			for (idx = 0, e = q + 1; is_digit(*e) && idx < 100000; e++)
				idx = idx * 10 + *e - '0';
			if (e == q + 1 || *e != ']')
				js_fail(&j, E_FUNC);
			q = e + 1;
			if (j.la != '[')
				goto missing;
			js_next(&j);
			for (;; idx--) {
				js_ws(&j);
				if (j.la == ']')
					goto missing;
				if (!idx)
					break;
				js_skip(&j, NULL, NULL);
				js_ws(&j);
				if (j.la != ',')
					goto missing;
				js_next(&j);
			}
		} else {
			if (*q == '.')
				q++;
			for (e = q; *e && *e != '.' && *e != '['; e++)
				;
			if (j.la != '{')
				goto missing;
			js_next(&j);
			for (;;) {
				js_ws(&j);
				if (j.la != '"')
					goto missing;
				kl = js_str(&j, key, sizeof(key));
				js_ws(&j);
				if (j.la != ':')
					js_fail(&j, E_FUNC);
				js_next(&j);
				if (kl == e - q && !memcmp(key, q, kl))
					break;
				js_skip(&j, NULL, NULL);
				js_ws(&j);
				if (j.la != ',')
					goto missing;
				js_next(&j);
			}
			q = e;
		}
	}
	js_ws(&j);
	if (j.la == '"')
		k = js_str(&j, o, 255);
	else if (j.la >= 0)
		js_skip(&j, o, &k);
missing:
	if (j.f)
		port_fs_close(j.f);
	bas_ret_str(o, k);
}

/* JSONENC$(s$): s$ quoted and escaped for JSON, in ASCII */
static void x_jsonenc(int func)
{
	static const char hex[] = "0123456789abcdef";
	char s[256], o[256];
	unsigned u;
	int n, i, k = 0, c;

	if (!func)
		err(E_SYNTAX);
	n = bas_arg_str(s, sizeof(s));
	o[k++] = '"';
	for (i = 0; i < n; i++) {
		c = (uint8_t)s[i];
		if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\') {
			if (k >= 254)
				err(E_STRLEN);
			o[k++] = c;
			continue;
		}
		if (c == '"' || c == '\\' || c == '\n' || c == '\r' || c == '\t') {
			if (k >= 253)
				err(E_STRLEN);
			o[k++] = '\\';
			o[k++] = c == '\n' ? 'n' : c == '\r' ? 'r' : c == '\t' ? 't' : c;
			continue;
		}
#if BAS_CHARSET
		u = cp_ucs(c);
#else
		u = c;
#endif
		if (k >= 249)
			err(E_STRLEN);
		o[k++] = '\\';
		o[k++] = 'u';
		o[k++] = hex[u >> 12];
		o[k++] = hex[(u >> 8) & 15];
		o[k++] = hex[(u >> 4) & 15];
		o[k++] = hex[u & 15];
	}
	o[k++] = '"';
	bas_ret_str(o, k);
}

#define NET_EXT \
	{ "LISTEN", x_listen }, { "HTTPRECV", x_httprecv }, { "HTTPSEND", x_httpsend }, \
	{ "HTTPGET$", x_httpget }, { "HTTPPOST$", x_httppost }, { "HTTPPUT", x_httpput }, \
	{ "HTTPSTS", x_httpsts }, { "URLENC$", x_urlenc }, { "URLDEC$", x_urldec }, \
	{ "JSONDEC$", x_jsondec }, { "JSONENC$", x_jsonenc },

#endif

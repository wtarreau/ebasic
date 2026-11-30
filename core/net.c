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
 *   ON HTTPD(port [, #n]) GOSUB l  serves HTTP requests with a handler
 *   HTTPD ON | OFF | STOP       trapping them enabled, ignored, held
 *   HTTPD status [, type$]      in the handler, before its output
 *   HTTPPATH$, HTTPQUERY$       the request's path (decoded) and query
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

#include "espux_url.h"
#include "espux_json.h"
#include "espux_http.h"

static void out_uint(unsigned n);
static unsigned linenum(void);
static int in_prog(void);

static struct {
	struct bas_stream s;       /* the console over the session */
	struct bas_stream *local;  /* the console before it */
	int lsn, h;                /* listener, session: -1 if none */
	int port, serve, status;   /* serve: bas_listen(); status: HTTPSTS */
	void *f;                   /* file of HTTPRECV/HTTPSEND */
	uint8_t buf[64], pos, len, ts, dead;
	uint8_t last, tsaved;      /* the client typed last; tstate valid */
	char pw[32];
} N = { .lsn = -1, .h = -1 };

/* the HTTP request: espux's client (lib/http.c) */
static struct ux_http H;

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

/* a telnet client accepted if one waits, at the prompt (con_byte()) */
static void net_poll_accept(void)
{
	if (N.lsn >= 0 && N.h < 0 && !B.running)
		net_accept();
}

/* reads the console for stream_getc(): while it waits for a line in
 * direct mode, a client of the listener is accepted (looked for every
 * 10 ms, which a person typing or a browser does not notice). While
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
		c = B.con->getch(B.con, 10);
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

static int hc_connect(void *a, const char *host, int port)
{
	(void)a;
	return port_tcp_connect(host, port);
}

static int hc_recv(void *a, int s, void *buf, int len, int ms)
{
	int n = port_tcp_read(s, buf, len, ms);

	(void)a;
	return n == BAS_TIMEOUT ? UX_ETIMEOUT : n;
}

static int hc_send(void *a, int s, const void *buf, int len)
{
	(void)a;
	return port_tcp_write(s, buf, len);
}

static void hc_close(void *a, int s)
{
	(void)a;
	port_tcp_close(s);
}

static int hc_break(void *a)
{
	(void)a;
	return bas_break();
}

/* the client set up on first use (H starts zeroed) */
static void http_setup(void)
{
	if (H.connect)
		return;
	ux_http_init(&H);
	H.connect = hc_connect;
	H.recv = hc_recv;
	H.send = hc_send;
	H.close = hc_close;
	H.brk = hc_break;
	H.agent = "ebasic/" BAS_VERSION;
}

/* the request's connection and file, also on errors */
static void http_close(void)
{
	http_setup();
	ux_http_close(&H);
	if (N.f)
		port_fs_close(N.f);
	N.f = NULL;
}

static void http_fail(int code) __attribute__((noreturn));

static void http_fail(int code)
{
	http_close();
	err(code);
}

/* the client's error as BASIC's: ^C stops (as "Break"), 10 s without
 * data is "Device Timeout"
 */
static void http_check(int e)
{
	switch (e) {
	case UX_OK:
		return;
	case UX_EINTR:
		http_close();
		LONGJMP(B.jb);
	case UX_ETIMEOUT:
		http_fail(E_DEVTO);
	case UX_ENOENT:
		http_fail(E_NODEV);
	case UX_EINVAL:
	case UX_ENOTSUP:
	case UX_E2BIG:
		http_fail(E_FNAME);
	default:
		http_fail(E_IO);
	}
}

/* <len> bytes of the response's body into <buf>: 0 at its end */
static int http_read(void *buf, int len)
{
	int r = ux_http_read(&H, buf, len);

	if (r < 0)
		http_check(r);
	return r;
}

static void http_write(const void *buf, int len)
{
	if (ux_http_send(&H, buf, len))
		http_fail(E_IO);
}

/* connects to the server of "http://host[:port][/path]" and sends the
 * request, with a body of <blen> bytes to follow if blen >= 0
 */
static void http_request(const char *method, const char *url, const char *type, long blen)
{
	/* the file of HTTPSEND stays open: only the connection is closed */
	http_setup();
	N.status = 0;
	http_check(ux_http_request(&H, method, url, type, blen, NULL, 0));
}

/* the status line and the headers: returns the Content-Length, or -1.
 * A status other than 2xx is an error: 404 "File not found", 401 and 403
 * "Permission Denied", others "Device I/O Error" (HTTPSTS gives it).
 */
static long http_reply(void)
{
	http_check(ux_http_reply(&H));
	N.status = H.status;
	if (N.status < 200 || N.status > 299)
		http_fail(N.status == 404 ? E_NOFILE : N.status == 401 || N.status == 403 ? E_PERM : E_IO);
	return H.clen;
}

/* the body into <buf> (at most <size> bytes, "String too long" beyond),
 * returns its length
 */
static int http_body_str(char *buf, int size)
{
	int n = 0, r;

	while ((r = http_read(buf + n, size - n)) > 0) {
		n += r;
		if (n >= size && H.clen != n)
			http_fail(E_STRLEN);
	}
	http_close();
	return n;
}

/* HTTPGET$(url$), HTTPPOST$(url$, data$): the body of the response */
static void http_str(int post)
{
	char url[256], data[256], body[256];
	int n = 0;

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
	http_reply();
	n = http_body_str(body, sizeof(body) - 1);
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
		for (len = 0; len < size; len += r) {
			r = http_read(buf + len, size - len);
			if (!r) {
				end = 1;
				break;
			}
		}
		if (len && port_fs_write(N.f, buf, len) != len)
			http_fail(E_DISKFULL);
		n += len;
		xfer_dots(n, clen);
	}
	http_close();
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

/* ---- URL encoding and JSON: espux's (lib/url.c, lib/json.c) */

static void x_urlenc(int func)
{
	char s[256], o[255];
	int n;

	if (!func)
		err(E_SYNTAX);
	n = bas_arg_str(s, sizeof(s));
	n = ux_url_enc(o, sizeof(o), s, n);
	if (n < 0)
		err(E_STRLEN);
	bas_ret_str(o, n);
}

/* '+' is a space, as in forms */
static void x_urldec(int func)
{
	char s[256];
	int n;

	if (!func)
		err(E_SYNTAX);
	n = bas_arg_str(s, sizeof(s));
	bas_ret_str(s, ux_url_dec(s, s, n));
}

#if BAS_CHARSET
#define JS_CS UX_CS_CP437
#else
#define JS_CS UX_CS_UTF8
#endif

/* the rest of a JSON file */
static int js_read(void *f, void *buf, int len)
{
	return port_fs_read(f, buf, len);
}

/* JSONDEC$(doc$, path$): the value at path$ ("a.b[2].c") in the JSON
 * text doc$, or in file "name" for doc$ = "@name": a string unescaped,
 * a number, true, false and null as their text, an object or an array
 * as its JSON text, "" if missing.
 */
static void x_jsondec(int func)
{
	char doc[256], path[64], name[FNAME_MAX], o[255];
	struct ux_json j;
	int n;

	if (!func)
		err(E_SYNTAX);
	n = bas_arg_str(doc, sizeof(doc));
	if (!bas_arg_next())
		err(E_SYNTAX);
	bas_arg_str(path, sizeof(path) - 1);
	path[sizeof(path) - 1] = 0;
	memset(&j, 0, sizeof(j));
	j.cs = JS_CS;
	j.s = doc;
	j.n = n;
	if (n && doc[0] == '@') {
		doc[n] = 0;
		if (n == 1 || n > FNAME_MAX - 5 || memchr(doc, 0, n))
			err(E_FNAME);
		path_full(doc + 1, name);
		j.arg = port_fs_open(name, "r");
		if (!j.arg)
			err(E_NOFILE);
		j.s = NULL;
		j.read = js_read;
	}
	n = ux_json_get(&j, path, o, sizeof(o));
	if (j.arg)
		port_fs_close(j.arg);
	if (n == UX_E2BIG)
		err(E_STRLEN);
	if (n == UX_EINVAL)
		err(E_FUNC);
	bas_ret_str(o, n < 0 ? 0 : n);
}

/* JSONENC$(s$): s$ quoted and escaped for JSON, in ASCII */
static void x_jsonenc(int func)
{
	char s[256], o[255];
	int n;

	if (!func)
		err(E_SYNTAX);
	n = bas_arg_str(s, sizeof(s));
	n = ux_json_enc(o, sizeof(o), s, n, JS_CS);
	if (n < 0)
		err(E_STRLEN);
	bas_ret_str(o, n);
}

/* ---- ON HTTPD(port [, #n]) GOSUB line ----
 *
 * The handler gets each request (GET or HEAD; espux answers the others
 * and the bad ones) with the connection open as file #n, or the first
 * free one: PRINT #n writes the page, the headers going before its first
 * bytes (HTTPD status, type$ may change them until then), with no
 * Content-Length, the page ending with the connection (HTTP/1.0), which
 * RETURN closes. Text is sent in UTF-8 when the build converts files.
 * One request at a time: the others wait for RETURN in the listener's
 * backlog.
 */
static struct {
	int lsn, port, ch;                /* listener, its port, #n (0: free) */
	int h, fn, status, head, sent;    /* connection, its #, HEAD, headers */
	char type[64];
	char path[160], query[256];
} HD = { .lsn = -1, .h = -1 };

static int hd_recv(void *a, int s, void *buf, int len, int ms)
{
	int r = port_tcp_read(s, buf, len, ms);

	(void)a;
	return r == BAS_TIMEOUT ? -1 : r;
}

static int hd_send(void *a, int s, const void *buf, int len)
{
	(void)a;
	return port_tcp_write(s, buf, len);
}

static const struct ux_httpd hd_ops = { hd_recv, hd_send, NULL, NULL, NULL, NULL, "", NULL };

static void net_httpd_reset(void)
{
	net_httpd_end();
	if (HD.lsn >= 0)
		port_tcp_close(HD.lsn);
	HD.lsn = -1;
}

/* the next request read, its connection on a file: 1, or 0 if none */
static int net_httpd_poll(void)
{
	char peer[48];
	struct bfile *f = NULL;
	int h, i, hd;

	if (HD.lsn < 0 || HD.h >= 0 || (h = port_tcp_accept(HD.lsn, peer, sizeof(peer))) < 0)
		return 0;
	if (ux_httpd_request(&hd_ops, h, HD.path, sizeof(HD.path), HD.query, sizeof(HD.query), &hd)) {
		/* answered by espux (bad request...), or gone */
		port_tcp_close(h);
		return 0;
	}
	for (i = HD.ch ? HD.ch : 1; i <= (HD.ch ? HD.ch : BAS_FILES); i++)
		if (!B.files[i - 1].h) {
			f = &B.files[i - 1];
			break;
		}
	if (!f) {
		ux_httpd_head(&hd_ops, h, 503, "text/plain; charset=utf-8", -1);
		port_tcp_close(h);
		return 0;
	}
	f->h = &HD;
	f->mode = 'H';
	f->pos = f->len = f->col = 0;
	f->utf = BAS_FILE_UTF8;
	HD.h = h;
	HD.fn = i;
	HD.status = 200;
	HD.head = hd;
	HD.sent = 0;
	strcpy(HD.type, BAS_FILE_UTF8 ? "text/plain; charset=utf-8" : "text/plain");
	return 1;
}

static void net_httpd_head(void)
{
	if (HD.sent)
		return;
	HD.sent = 1;
	if (ux_httpd_head(&hd_ops, HD.h, HD.status, HD.type, -1) < 0)
		HD.head = 1;     /* gone: the rest is dropped */
}

/* file_flush() of the connection's file */
static void net_httpd_write(const uint8_t *buf, int n)
{
	net_httpd_head();
	if (n && !HD.head && port_tcp_write(HD.h, buf, n) != n)
		HD.head = 1;
}

/* RETURN from the handler, CLOSE #n, END...: the answer complete */
static void net_httpd_end(void)
{
	struct bfile *f;

	if (HD.h < 0)
		return;
	f = &B.files[HD.fn - 1];
	if (f->h == &HD) {
		/* still open: its last bytes */
		file_flush(f);
		f->h = NULL;
	}
	net_httpd_head();
	port_tcp_close(HD.h);
	HD.h = -1;
}

/* after ON HTTPD: (port [, #n]) GOSUB line, 0 to stop */
static void net_on_httpd(void)
{
	unsigned line;
	int port, ch = 0;

	expect('(');
	port = eval_range(1, 65535);
	if (accept(',')) {
		accept('#');
		ch = eval_range(1, BAS_FILES);
	}
	expect(')');
	expect(T_GOSUB);
	line = linenum();
	if (!line || port != HD.port) {
		net_httpd_reset();
		HD.port = 0;
	}
	if (line && HD.lsn < 0) {
		HD.lsn = port_tcp_listen(port);
		if (HD.lsn < 0)
			err(E_NODEV);
		HD.port = port;
	}
	HD.ch = ch;
	B.ev[EV_HTTPD].line = line;
	B.ev[EV_HTTPD].pending = 0;
}

/* HTTPD ON | OFF | STOP, or HTTPD status [, type$] in the handler */
static void x_httpd(int func)
{
	char t[sizeof(HD.type)];
	long st;

	if (func)
		err(E_SYNTAX);
	if (ev_ctl(EV_HTTPD))
		return;
	st = bas_arg_int();
	if (st < 100 || st > 599)
		err(E_FUNC);
	if (bas_arg_next())
		bas_arg_str(t, sizeof(t));
	else
		t[0] = 0;
	if (HD.h < 0 || HD.sent)
		err(E_FUNC);
	HD.status = st;
	if (*t)
		strcpy(HD.type, t);
}

static void x_httppath(int func)
{
	if (!func)
		err(E_SYNTAX);
	bas_ret_str(HD.path, strlen(HD.path) > 255 ? 255 : strlen(HD.path));
}

static void x_httpquery(int func)
{
	if (!func)
		err(E_SYNTAX);
	bas_ret_str(HD.query, strlen(HD.query) > 255 ? 255 : strlen(HD.query));
}

#define NET_EXT \
	{ "LISTEN", x_listen, BAS_STMT }, { "HTTPRECV", x_httprecv, BAS_STMT }, \
	{ "HTTPSEND", x_httpsend, BAS_STMT }, { "HTTPPUT", x_httpput, BAS_STMT }, \
	{ "HTTPGET$", x_httpget, BAS_FUNC }, { "HTTPPOST$", x_httppost, BAS_FUNC }, \
	{ "HTTPSTS", x_httpsts, BAS_FUNC }, \
	{ "URLENC$", x_urlenc, BAS_FUNC }, { "URLDEC$", x_urldec, BAS_FUNC }, \
	{ "JSONDEC$", x_jsondec, BAS_FUNC }, { "JSONENC$", x_jsonenc, BAS_FUNC }, \
	{ "HTTPD", x_httpd, BAS_STMT }, { "HTTPPATH$", x_httppath, BAS_FUNC }, \
	{ "HTTPQUERY$", x_httpquery, BAS_FUNC },

#endif

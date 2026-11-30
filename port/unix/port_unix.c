/* SPDX-License-Identifier: MIT */
/*
 * ebasic - Unix port: time, flat file system in the current directory,
 * PEEK/POKE on a simulated 64 kB memory, the console stream for stdio,
 * and TCP for LISTEN and HTTP. It builds with a regular libc or with
 * nolibc (see compat.h).
 */
#include "compat.h"
#include "basic.h"
#include "port_unix.h"

/* ---- time ---- */

/* Starts at the time of day (UTC) and never wraps, so that TIMER gives
 * seconds since midnight as in GW-BASIC (and different random seeds for
 * RANDOMIZE TIMER) while staying precise in single precision.
 */
unsigned long port_ms(void)
{
	static unsigned long start;
	struct timespec ts;
	unsigned long now;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	now = ts.tv_sec * 1000UL + ts.tv_nsec / 1000000;
	if (!start) {
		clock_gettime(CLOCK_REALTIME, &ts);
		start = now - (ts.tv_sec % 86400) * 1000UL - ts.tv_nsec / 1000000 - 1;
	}
	return now - start;
}

/* DATE$ and TIME$ set the clock of ebasic only: an offset to the
 * system's
 */
static long long time_adj;

static long long sys_time(void)
{
	struct timespec ts;
	long long t;

	clock_gettime(CLOCK_REALTIME, &ts);
	t = ts.tv_sec;
#ifndef NOLIBC
	{
		/* the local zone of TZ; nolibc has none: UTC */
		time_t tt = ts.tv_sec;
		struct tm tm;

		if (localtime_r(&tt, &tm))
			t += tm.tm_gmtoff;
	}
#endif
	return t;
}

long long port_time(void)
{
	return sys_time() + time_adj;
}

int port_set_time(long long t)
{
	time_adj = t - sys_time();
	return 0;
}

/* nolibc can read the environment, not change it */
int port_setenv(const char *name, const char *val)
{
#ifdef NOLIBC
	(void)name, (void)val;
	return -1;
#else
	int r = val && *val ? setenv(name, val, 1) : unsetenv(name);

	if (!strcmp(name, "TZ"))
		tzset();
	return r ? -1 : 0;
#endif
}

const char *port_getenv(const char *name)
{
	return getenv(name);
}

void port_sleep_ms(unsigned long ms)
{
	struct timespec ts;

	ts.tv_sec = ms / 1000;
	ts.tv_nsec = (ms % 1000) * 1000000;
	while (nanosleep(&ts, &ts) && errno == EINTR)
		;
}

void port_yield(void)
{
}

/* ---- PEEK/POKE: there is nothing useful to poke on Unix, so a 64 kB
 * memory is simulated, which is enough to run programs using it as a
 * byte array.
 */
#if BAS_PEEKPOKE
static unsigned char sim_mem[65536];

int port_peek(unsigned long addr)
{
	return addr < sizeof(sim_mem) ? sim_mem[addr] : -1;
}

int port_poke(unsigned long addr, int val)
{
	if (addr >= sizeof(sim_mem))
		return -1;
	sim_mem[addr] = val;
	return 0;
}
#endif

/* ---- file system: files and subdirectories of the current directory ---- */

/* files are file descriptors stored as fd+1 so that 0 is never valid */
#define FD2H(fd) ((void *)(intptr_t)((fd) + 1))
#define H2FD(h)  ((int)(intptr_t)(h) - 1)

/* Paths stay below the current directory (the -d one): no absolute path
 * nor ".." component, so that telnet clients cannot go elsewhere.
 */
static int bad_name(const char *n)
{
	const char *p;

	if (!*n || *n == '/')
		return 1;
	for (p = n; *p; p++)
		if ((p == n || p[-1] == '/') && p[0] == '.' && p[1] == '.' && (!p[2] || p[2] == '/'))
			return 1;
	return 0;
}

void *port_fs_open(const char *name, const char *mode)
{
	struct stat st;
	int flags, fd;

	if (bad_name(name))
		return NULL;
	switch (mode[0]) {
	case 'r': flags = O_RDONLY; break;
	case 'w': flags = O_WRONLY | O_CREAT | O_TRUNC; break;
	case 'a': flags = O_WRONLY | O_CREAT | O_APPEND; break;
	default: return NULL;
	}
	fd = open(name, flags, 0666);
	if (fd < 0)
		return NULL;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode)) {
		close(fd);
		return NULL;
	}
	return FD2H(fd);
}

int port_fs_read(void *f, void *buf, int len)
{
	int n;

	do
		n = read(H2FD(f), buf, len);
	while (n < 0 && errno == EINTR);
	return n;
}

int port_fs_write(void *f, const void *buf, int len)
{
	const char *p = buf;
	int done = 0, n;

	while (done < len) {
		n = write(H2FD(f), p + done, len - done);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			return done ? done : -1;
		done += n;
	}
	return done;
}

long port_fs_size(void *f)
{
	struct stat st;

	return fstat(H2FD(f), &st) ? -1 : (long)st.st_size;
}

void port_fs_close(void *f)
{
	close(H2FD(f));
}

int port_fs_remove(const char *name)
{
	return bad_name(name) ? -1 : unlink(name);
}

int port_fs_rename(const char *from, const char *to)
{
	return (bad_name(from) || bad_name(to)) ? -1 : rename(from, to);
}

int port_fs_mkdir(const char *name)
{
	return bad_name(name) ? -1 : mkdir(name, 0777);
}

int port_fs_rmdir(const char *name)
{
	return bad_name(name) ? -1 : rmdir(name);
}

/* stat() of dir/name */
static int dir_stat(const char *dir, const char *name, struct stat *st)
{
	char path[1024];

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	return stat(path, st);
}

int port_fs_list(const char *dir, int (*cb)(void *arg, const char *name, long size), void *arg)
{
	struct dir_it *d;
	struct stat st;
	const char *name;
	char **names = NULL, **nn, *t;
	int n = 0, i, j;

	if (!*dir)
		dir = ".";
	else if (bad_name(dir))
		return -1;
	d = dir_open(dir);
	if (!d)
		return -1;
	while ((name = dir_next(d))) {
		if (name[0] == '.' || dir_stat(dir, name, &st) || !(S_ISREG(st.st_mode) || S_ISDIR(st.st_mode)))
			continue;
		nn = realloc(names, (n + 1) * sizeof(*names));
		if (!nn)
			break;
		names = nn;
		names[n] = malloc(strlen(name) + 1);
		if (!names[n])
			break;
		strcpy(names[n++], name);
	}
	dir_close(d);
	/* insertion sort: directories are small */
	for (i = 1; i < n; i++) {
		t = names[i];
		for (j = i; j > 0 && strcmp(names[j - 1], t) > 0; j--)
			names[j] = names[j - 1];
		names[j] = t;
	}
	for (i = 0; i < n; i++) {
		if (!dir_stat(dir, names[i], &st) && cb(arg, names[i], S_ISDIR(st.st_mode) ? -1 : (long)st.st_size))
			break;
	}
	for (i = 0; i < n; i++)
		free(names[i]);
	free(names);
	return 0;
}

/* ---- TCP, for LISTEN and HTTP ---- */

static int wait_fd(int fd, int timeout_ms)
{
	struct pollfd p;
	int r;

	p.fd = fd;
	p.events = POLLIN;
	p.revents = 0;
	do
		r = poll(&p, 1, timeout_ms);
	while (r < 0 && errno == EINTR);
	return r;
}

int port_tcp_listen(int port)
{
	struct sockaddr_in sa;
	int one = 1, s = socket(AF_INET, SOCK_STREAM, 0);

	if (s < 0)
		return -1;
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_port = htons(port);
	if (bind(s, (void *)&sa, sizeof(sa)) || listen(s, 4)) {
		close(s);
		return -1;
	}
	return s;
}

int port_tcp_accept(int lsn, char *peer, int peerlen)
{
	struct sockaddr_in sa;
	socklen_t sl = sizeof(sa);
	uint32_t a;
	int s;

	if (wait_fd(lsn, 0) <= 0)
		return -1;
	s = accept(lsn, (void *)&sa, &sl);
	if (s >= 0 && peer) {
		a = ntohl(sa.sin_addr.s_addr);
		snprintf(peer, peerlen, "%u.%u.%u.%u:%u", (unsigned)(a >> 24), (unsigned)(a >> 16) & 255,
		         (unsigned)(a >> 8) & 255, (unsigned)a & 255, (unsigned)ntohs(sa.sin_port));
	}
	return s;
}

#ifdef NOLIBC
/* without a resolver: numeric addresses and "localhost" */
static int ipv4(const char *s, uint32_t *a)
{
	unsigned v, i;

	if (!strcmp(s, "localhost"))
		s = "127.0.0.1";
	for (*a = 0, i = 0; i < 4; i++) {
		if (*s < '0' || *s > '9')
			return -1;
		for (v = 0; *s >= '0' && *s <= '9' && v < 256; s++)
			v = v * 10 + *s - '0';
		if (v > 255 || *s != (i < 3 ? '.' : 0))
			return -1;
		*a = *a << 8 | v;
		s++;
	}
	return 0;
}

int port_tcp_connect(const char *host, int port)
{
	struct sockaddr_in sa;
	uint32_t a;
	int s;

	if (ipv4(host, &a))
		return -1;
	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_port = htons(port);
	sa.sin_addr.s_addr = htonl(a);
	s = socket(AF_INET, SOCK_STREAM, 0);
	if (s >= 0 && connect(s, (void *)&sa, sizeof(sa))) {
		close(s);
		s = -1;
	}
	return s;
}
#else
int port_tcp_connect(const char *host, int port)
{
	struct addrinfo hints, *ai, *a;
	char ps[8];
	int s = -1;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	snprintf(ps, sizeof(ps), "%d", port);
	if (getaddrinfo(host, ps, &hints, &ai))
		return -1;
	for (a = ai; a; a = a->ai_next) {
		s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
		if (s < 0)
			continue;
		if (!connect(s, a->ai_addr, a->ai_addrlen))
			break;
		close(s);
		s = -1;
	}
	freeaddrinfo(ai);
	return s;
}
#endif

int port_tcp_read(int h, void *buf, int len, int ms)
{
	int n = wait_fd(h, ms);

	if (n == 0)
		return BAS_TIMEOUT;
	if (n < 0)
		return -1;
	do
		n = read(h, buf, len);
	while (n < 0 && errno == EINTR);
	return n;
}

int port_tcp_write(int h, const void *buf, int len)
{
	const char *p = buf;
	int done = 0, n;

	while (done < len) {
		n = send(h, p + done, len - done, MSG_NOSIGNAL);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			return -1;
		done += n;
	}
	return done;
}

void port_tcp_close(int h)
{
	close(h);
}

/* ---- console streams ---- */

static int us_getc(struct bas_stream *s, int timeout_ms)
{
	struct ustream *u = s->priv;
	int n;

	for (;;) {
		if (u->pos < u->len)
			return u->buf[u->pos++];
		n = wait_fd(u->in, timeout_ms);
		if (n == 0)
			return BAS_TIMEOUT;
		if (n < 0)
			return BAS_EOF;
		n = read(u->in, u->buf, sizeof(u->buf));
		if (n <= 0)
			return BAS_EOF;
		u->len = n;
		u->pos = 0;
	}
}

static int us_write(struct bas_stream *s, const void *buf, int len)
{
	struct ustream *u = s->priv;
	const char *p = buf;
	int done = 0, n;

	while (done < len) {
		n = write(u->out, p + done, len - done);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			return -1;
		done += n;
	}
	return done;
}

void ustream_mode(struct ustream *u, int raw)
{
	struct termios t;

	if (!u->tty)
		return;
	u->raw = raw;
	if (!raw) {
		tcsetattr(u->in, TCSAFLUSH, &u->saved);
		return;
	}
	t = u->saved;
	/* keep OPOST so that "\n" is output as "\r\n" */
	t.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
	t.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
	t.c_cflag |= CS8;
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
	tcsetattr(u->in, TCSAFLUSH, &t);
}

static const struct { long baud; speed_t code; } speeds[] = {
	{ 50, B50 }, { 75, B75 }, { 110, B110 }, { 134, B134 }, { 150, B150 },
	{ 200, B200 }, { 300, B300 }, { 600, B600 }, { 1200, B1200 },
	{ 1800, B1800 }, { 2400, B2400 }, { 4800, B4800 }, { 9600, B9600 },
	{ 19200, B19200 }, { 38400, B38400 }, { 57600, B57600 },
	{ 115200, B115200 }, { 230400, B230400 },
#ifdef B460800
	{ 460800, B460800 }, { 500000, B500000 }, { 576000, B576000 },
	{ 921600, B921600 }, { 1000000, B1000000 }, { 1152000, B1152000 },
	{ 1500000, B1500000 }, { 2000000, B2000000 },
#endif
};
#define NSPEEDS (sizeof(speeds) / sizeof(speeds[0]))

/* BAUDRATE on a terminal: gets or sets the line speed */
static int us_ctl(struct bas_stream *s, int op, long *val)
{
	struct ustream *u = s->priv;
	struct termios t;
	unsigned int i;

	if (!u->tty || tcgetattr(u->in, &t))
		return -1;
	if (op == BAS_CTL_BINARY) {
		if (*val)
			t.c_oflag &= ~OPOST;
		else
			t.c_oflag |= OPOST;
		return tcsetattr(u->in, TCSADRAIN, &t) ? -1 : 0;
	}
	for (i = 0; i < NSPEEDS; i++)
		if (op == BAS_CTL_GET_SPEED ? speeds[i].code == cfgetospeed(&t) : speeds[i].baud == *val)
			break;
	if (i == NSPEEDS)
		return -1;
	if (op == BAS_CTL_GET_SPEED) {
		*val = speeds[i].baud;
		return 0;
	}
	cfsetispeed(&t, speeds[i].code);
	cfsetospeed(&t, speeds[i].code);
	if (tcsetattr(u->in, TCSADRAIN, &t))
		return -1;
	/* keep it when the terminal settings are restored */
	cfsetispeed(&u->saved, speeds[i].code);
	cfsetospeed(&u->saved, speeds[i].code);
	return 0;
}

void ustream_init_stdio(struct ustream *u, struct bas_stream *s)
{
	memset(u, 0, sizeof(*u));
	memset(s, 0, sizeof(*s));
	u->in = 0;
	u->out = 1;
	u->tty = isatty(0) && isatty(1) && !tcgetattr(0, &u->saved);
	s->getch = us_getc;
	s->write = us_write;
	s->flags = u->tty ? BAS_STREAM_TTY : 0;
	s->priv = u;
	s->ctl = u->tty ? us_ctl : NULL;
}

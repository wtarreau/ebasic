/* SPDX-License-Identifier: MIT */
/*
 * ebasic - Unix entry point.
 *
 *   ebasic [-d dir] [-m size] [-g WxH [-o file.png]] [-L] [program.bas]
 *   ebasic [-d dir] [-m size] -l port     serve the console to telnet clients
 */
#include "compat.h"
#include "basic.h"
#include "port_unix.h"
#if BAS_GRAPHICS
#include "lcdcon.h"
static struct lcdcon lcd;
#endif

static struct ustream con_u;
static struct bas_stream con_s;
struct ustream *unix_console = &con_u;
struct bas_stream *unix_console_s = &con_s;

static void usage(void)
{
	fprintf(stderr,
		"usage: ebasic [-d dir] [-m size] [-l port] [program]\n"
		"  -d dir   directory holding the flat file system (default: current)\n"
		"  -m size  memory for program, variables and strings (default: 32767)\n"
		"  -l port  serve the console to telnet clients on this TCP port\n"
#if BAS_GRAPHICS
		"  -g WxH   graphics screen of W x H pixels (default 320x240)\n"
		"  -o file  writes the graphics screen to this PNG file on exit\n"
		"  -L       text drawn on the graphics screen, as on an LCD (tests)\n"
#endif
		"A program given on the command line is loaded and run.\n");
	exit(2);
}

static char *load_file(const char *name, int *len)
{
	char *buf = NULL, *nb;
	int fd = open(name, O_RDONLY), n = 0, cap = 0, r;

	if (fd < 0)
		return NULL;
	do {
		if (n + 4096 > cap) {
			nb = realloc(buf, cap = (cap ? cap * 2 : 8192));
			if (!nb) {
				free(buf);
				close(fd);
				return NULL;
			}
			buf = nb;
		}
		r = read(fd, buf + n, cap - n);
		if (r > 0)
			n += r;
	} while (r > 0 || (r < 0 && errno == EINTR));
	close(fd);
	*len = n;
	return buf;
}

/* with -l, the local console is only a log on stderr, nothing is typed
 * on it: the console is that of the telnet clients, one at a time (the
 * program and variables survive reconnections)
 */
static int log_getch(struct bas_stream *s, int timeout_ms)
{
	(void)s;
	poll(NULL, 0, timeout_ms < 0 ? 1000 : timeout_ms);
	return BAS_TIMEOUT;
}

static int log_write(struct bas_stream *s, const void *buf, int len)
{
	(void)s;
	return write(2, buf, len);
}

static struct bas_stream log_s = { log_getch, log_write, BAS_STREAM_CRLF, NULL, NULL };

int main(int argc, char **argv)
{
	const char *dir = NULL, *png = NULL;
	char *text = NULL, *arena, *fb = NULL;
	int opt, port = -1, size = 32767, len, gw = 320, gh = 240, pfd = -1, ret;
	struct bas_stream *con = &con_s;
	int lcd_mode = 0;

	while ((opt = getopt(argc, argv, "d:g:l:m:o:Lh")) != -1) {
		switch (opt) {
		case 'd': dir = optarg; break;
		case 'l': port = atoi(optarg); break;
		case 'm': size = atoi(optarg); break;
#if BAS_GRAPHICS
		case 'g':
			gw = atoi(optarg);
			gh = strchr(optarg, 'x') ? atoi(strchr(optarg, 'x') + 1) : 0;
			if (gw < 1 || gh < 1 || gw > 32767 || gh > 32767)
				usage();
			break;
		case 'o': png = optarg; break;
		case 'L': lcd_mode = 1; break;
#endif
		default: usage();
		}
	}
	if (optind < argc - 1)
		usage();
	sig_set(SIGPIPE, SIG_IGN);
	/* load the program before changing directory */
	if (optind < argc) {
		text = load_file(argv[optind], &len);
		if (!text) {
			perror(argv[optind]);
			return 1;
		}
	}
	/* the image is named relative to the directory we were started in */
	if (png) {
		pfd = open(png, O_WRONLY | O_CREAT | O_TRUNC, 0666);
		if (pfd < 0) {
			perror(png);
			return 1;
		}
	}
	if (dir && chdir(dir)) {
		perror(dir);
		return 1;
	}
	ustream_init_stdio(&con_u, &con_s);
	if (port >= 0)
		con = &log_s;
#if BAS_GRAPHICS
	fb = malloc(BAS_GFX_BPP == 4 ? ((size_t)gw * gh + 1) / 2 : (size_t)gw * gh);
	if (fb && lcd_mode && port < 0)
		con = lcdcon_init(&lcd, fb, gw, gh, &con_s, NULL);
#endif
	arena = malloc(size > 0 ? size : 1);
	unix_console_s = con;
	if (!arena || bas_init(arena, size, con) < 0) {
		fprintf(stderr, "ebasic: bad memory size %d\n", size);
		return 1;
	}
	unix_ext_register();
#if BAS_GRAPHICS
	if (!fb || bas_gfx(fb, gw, gh) < 0) {
		fprintf(stderr, "ebasic: no memory for a %dx%d screen\n", gw, gh);
		return 1;
	}
#endif
	if (port >= 0) {
		if (bas_listen(port, NULL) < 0) {
			fprintf(stderr, "ebasic: cannot listen on port %d\n", port);
			return 1;
		}
		fprintf(stderr, "ebasic: listening on port %d\n", port);
		bas_repl();
		ret = 0;
	} else {
		ustream_mode(&con_u, 1);
		if (text) {
			if (bas_load(text, len) == 0)
				bas_run();
			free(text);
		}
		bas_repl();
		ustream_mode(&con_u, 0);
		ret = 0;
	}
#if BAS_GRAPHICS
	if (pfd >= 0 && unix_png_write(pfd, fb, gw, gh) < 0) {
		perror(png);
		ret = 1;
	}
#endif
	(void)fb, (void)pfd, (void)png, (void)gw, (void)gh, (void)lcd_mode;
	return ret;
}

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

/* one client at a time; the program and variables survive reconnections */
static int serve(int port)
{
	struct ustream u;
	struct bas_stream s;
	char peer[64];
	int l = unix_tcp_listen(port), sock;

	if (l < 0) {
		perror("listen");
		return 1;
	}
	fprintf(stderr, "ebasic: listening on port %d\n", port);
	for (;;) {
		sock = unix_tcp_accept(l, peer, sizeof(peer));
		if (sock < 0)
			continue;
		fprintf(stderr, "ebasic: session from %s\n", peer);
		ustream_init_telnet(&u, &s, sock);
		bas_console(&s);
		if (bas_repl())
			break;
		close(sock);
		fprintf(stderr, "ebasic: session from %s closed\n", peer);
	}
	return 0;
}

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
#if BAS_GRAPHICS
	fb = malloc(BAS_GFX_BPP == 4 ? ((size_t)gw * gh + 1) / 2 : (size_t)gw * gh);
	if (fb && lcd_mode)
		con = lcdcon_init(&lcd, fb, gw, gh, &con_s, NULL);
#endif
	arena = malloc(size > 0 ? size : 1);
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
		ret = serve(port);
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
	if (pfd >= 0 && unix_png_write(pfd, gw, gh) < 0) {
		perror(png);
		ret = 1;
	}
#endif
	(void)fb, (void)pfd, (void)png, (void)gw, (void)gh, (void)lcd_mode;
	return ret;
}

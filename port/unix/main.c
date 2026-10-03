/*
 * ebasic - Unix entry point.
 *
 *   ebasic [-d dir] [-m size] [program.bas]
 *   ebasic [-d dir] [-m size] -l port     serve the console to telnet clients
 */
#include "compat.h"
#include "basic.h"
#include "port_unix.h"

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
	const char *dir = NULL;
	char *text = NULL, *arena;
	int opt, port = -1, size = 32767, len;

	while ((opt = getopt(argc, argv, "d:l:m:h")) != -1) {
		switch (opt) {
		case 'd': dir = optarg; break;
		case 'l': port = atoi(optarg); break;
		case 'm': size = atoi(optarg); break;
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
	if (dir && chdir(dir)) {
		perror(dir);
		return 1;
	}
	ustream_init_stdio(&con_u, &con_s);
	arena = malloc(size > 0 ? size : 1);
	if (!arena || bas_init(arena, size, &con_s) < 0) {
		fprintf(stderr, "ebasic: bad memory size %d\n", size);
		return 1;
	}
	unix_ext_register();
	if (port >= 0)
		return serve(port);

	ustream_mode(&con_u, 1);
	if (text) {
		if (bas_load(text, len) == 0)
			bas_run();
		free(text);
	}
	bas_repl();
	ustream_mode(&con_u, 0);
	return 0;
}

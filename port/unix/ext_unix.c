/* SPDX-License-Identifier: MIT */
/*
 * ebasic - example of port extensions for the Unix port:
 *
 *   PIN n, v       sets simulated GPIO n (0-31) to v
 *   PIN(n)         reads it back
 *   MILLIS         milliseconds since start
 *   SHELL "cmd"    runs a shell command, printing its output
 *   SHELL          interactive shell on the local terminal
 *
 * A port for a board would offer its own GPIO, ADC, Wi-Fi... commands the
 * same way.
 */
#include "compat.h"
#include "basic.h"
#if BAS_GRAPHICS
#include "lcdcon.h"
#endif
#include "port_unix.h"

static unsigned char pins[32];
static unsigned char watched[32], edged[32];  /* ON PIN: edge + 1, latched */
static unsigned long start;

/* ON PIN on the simulated pins: PIN n, v makes the edges */
int port_pin_watch(int pin, int edge)
{
	if (pin < 0 || pin > 31)
		return -1;
	watched[pin] = edge + 1;
	edged[pin] = 0;
	return 0;
}

int port_pin_edge(int pin)
{
	int e = pin >= 0 && pin <= 31 && edged[pin];

	if (e)
		edged[pin] = 0;
	return e;
}

void port_pin_unwatch(int pin)
{
	if (pin >= 0 && pin <= 31)
		watched[pin] = edged[pin] = 0;
}

static void x_pin(int func)
{
	long n = bas_arg_int();
	int v;

	if (n < 0 || n > 31)
		bas_error(5);
	if (func) {
		bas_ret_int(pins[n]);
		return;
	}
	if (!bas_arg_next())
		bas_error(2);
	v = bas_arg_int() != 0;
	if (watched[n] && v != pins[n] && (watched[n] == 3 || (watched[n] == 2) == v))
		edged[n] = 1;
	pins[n] = v;
}

static void x_millis(int func)
{
	if (!func)
		bas_error(2);
	bas_ret_num((bas_num)(port_ms() - start));
}

/* SHELL "cmd": the output of the command (stdout and stderr) is printed
 * through the interpreter, so that it goes to the screen editor, telnet
 * clients or files; ^C kills it. SHELL alone starts an interactive shell
 * on the local terminal, only when it is the console.
 */
static char cap[256];         /* SHELL$'s output */
static int cap_len;

/* to: 0 prints the output, 1 keeps it in cap; the exit status */
static int shell_run(int to)
{
	char cmd[256], buf[256], *argv[] = { "sh", "-c", cmd, NULL };
	int st = 0, n, i, j, p[2], raw = unix_console->raw, inter;
	struct pollfd pfd;
	pid_t pid;

	cap_len = 0;
	inter = !to && bas_arg_end();
	if (inter) {
		/* not for a telnet client of LISTEN: the shell would be local */
		if (!raw || bas_console_cur() != unix_console_s)
			bas_error(5);
		argv[1] = NULL;
		ustream_mode(unix_console, 0);
	} else {
		bas_arg_str_utf8(cmd, sizeof(cmd));
		if (pipe(p))
			bas_error(5);
	}
	pid = fork();
	if (pid == 0) {
		if (!inter) {
			n = open("/dev/null", O_RDONLY);
			dup2(n, 0);
			dup2(p[1], 1);
			dup2(p[1], 2);
		}
		execve("/bin/sh", argv, environ);
		_exit(127);
	}
	if (!inter) {
		close(p[1]);
		pfd.fd = p[0];
		pfd.events = POLLIN;
		while (pid > 0) {
			if (bas_break()) {
				kill(pid, SIGTERM);
				break;
			}
			if (poll(&pfd, 1, 50) <= 0)
				continue;
			n = read(p[0], buf, sizeof(buf));
			if (n <= 0)
				break;
			/* CR would be taken for a new line */
			for (i = j = 0; i < n; i++)
				if (buf[i] != '\r')
					buf[j++] = buf[i];
			if (to) {
				n = j < (int)sizeof(cap) - cap_len ? j : (int)sizeof(cap) - cap_len;
				memcpy(cap + cap_len, buf, n);
				cap_len += n;
			} else
				bas_print_utf8(buf, j);
		}
		close(p[0]);
	}
	while (pid > 0 && waitpid(pid, &st, 0) < 0 && errno == EINTR)
		;
	if (inter) {
		ustream_mode(unix_console, 1);
		/* the screen is unknown now: clears it */
		bas_print("\f", 1);
	}
	if (pid < 0)
		bas_error(5);
	return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}

/* SHELL [cmd$]; SHELL(cmd$): the same, returning the exit status */
static void x_shell(int func)
{
	int st;

	if (func && bas_arg_end())
		bas_error(2);
	st = shell_run(0);
	if (func)
		bas_ret_int(st);
}

/* SHELL$(cmd$): the output (255 bytes at most), without the final
 * newlines
 */
static void x_shell_str(int func)
{
	if (!func)
		bas_error(2);
	shell_run(1);
	while (cap_len && cap[cap_len - 1] == '\n')
		cap_len--;
	bas_ret_str(cap, cap_len);
}

static const struct bas_ext unix_ext[] = {
	{ "PIN", x_pin, BAS_BOTH },
	{ "MILLIS", x_millis, BAS_FUNC },
	{ "SHELL", x_shell, BAS_BOTH },
	{ "SHELL$", x_shell_str, BAS_FUNC },
#if BAS_GRAPHICS
	{ "CONSOLE", lcdcon_x_console, BAS_BOTH },   /* with -L */
#endif
};

void unix_ext_register(void)
{
	start = port_ms();
	bas_ext_register(unix_ext, sizeof(unix_ext) / sizeof(unix_ext[0]));
}

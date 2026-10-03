/*
 * ebasic - example of port extensions for the Unix port:
 *
 *   PIN n, v       sets simulated GPIO n (0-31) to v
 *   PIN(n)         reads it back
 *   MILLIS         milliseconds since start
 *   SHELL "cmd"    runs a shell command on the local terminal
 *
 * A port for a board would offer its own GPIO, ADC, Wi-Fi... commands the
 * same way.
 */
#include "compat.h"
#include "basic.h"
#include "port_unix.h"

static unsigned char pins[32];
static unsigned long start;

static void x_pin(int func)
{
	long n = bas_arg_int();

	if (n < 0 || n > 31)
		bas_error(5);
	if (func) {
		bas_ret_int(pins[n]);
		return;
	}
	if (!bas_arg_next())
		bas_error(2);
	pins[n] = bas_arg_int() != 0;
}

static void x_millis(int func)
{
	if (!func)
		bas_error(2);
	bas_ret_num((bas_num)(port_ms() - start));
}

/* the command's output is not seen by the screen editor: ^L shows the
 * screen as the interpreter knows it
 */
static void x_shell(int func)
{
	char cmd[256], *argv[] = { "sh", "-c", cmd, NULL };
	int st, raw = unix_console->raw;
	pid_t pid;

	if (func)
		bas_error(2);
	bas_arg_str(cmd, sizeof(cmd));
	/* the local terminal is only raw when it is the console, not when
	 * serving telnet clients: restore what it was
	 */
	if (raw)
		ustream_mode(unix_console, 0);
	pid = fork();
	if (pid == 0) {
		execve("/bin/sh", argv, environ);
		_exit(127);
	}
	while (pid > 0 && waitpid(pid, &st, 0) < 0 && errno == EINTR)
		;
	if (raw)
		ustream_mode(unix_console, 1);
	if (pid < 0)
		bas_error(5);
}

static const struct bas_ext unix_ext[] = {
	{ "PIN", x_pin },
	{ "MILLIS", x_millis },
	{ "SHELL", x_shell },
};

void unix_ext_register(void)
{
	start = port_ms();
	bas_ext_register(unix_ext, sizeof(unix_ext) / sizeof(unix_ext[0]));
}

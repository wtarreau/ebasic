/* SPDX-License-Identifier: MIT */
/*
 * ebasic - SHELL with esp32shell built in (CONFIG_EBASIC_ESH), as
 * COMMAND.COM was under DOS:
 *
 *   SHELL              a shell on BASIC's console until "exit"
 *   SHELL cmd$         runs one command line, its output printed
 *   SHELL(cmd$)        the same, returning its exit status
 *   SHELL$(cmd$)       its output as a string (255 characters at most,
 *                      without the final newlines)
 *
 * esp32shell is linked as a library: esh_init() alone, so it starts and
 * takes nothing (no task, UART, telnet port, Bluetooth, pin); ebasic
 * registers the command groups it wants and shows it its file systems.
 * The shell runs on whatever BASIC's console is (the UART, the display,
 * the telnet client of LISTEN), through a stream forwarding to it, in a
 * task of its own with esh's stack while the interpreter waits. One shell
 * is kept, so its variables and directory stay from one SHELL to the
 * next. Its commands drive the same espux as BASIC: a "wifi connect" or
 * "i2c pins" there is what BASIC then has.
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esh.h"
#include "espux_ramfs.h"
#include "basic.h"
#include "port_esp32.h"

/* where the shell's output goes */
enum { TO_CONSOLE, TO_BASIC, TO_STRING };

static struct esh_ctx *sh;
static int sh_to;
static char cap[256];
static int cap_len;

/* ---- the stream: BASIC's current console ---- */

static int s_getch(struct esh_stream *s, int to)
{
	struct bas_stream *b = bas_console_cur();
	int c = b->getch(b, to);

	return c == BAS_EOF ? ESH_EOF : c == BAS_TIMEOUT ? ESH_TIMEOUT : c;
}

static int s_write(struct esh_stream *s, const void *buf, int len)
{
	struct bas_stream *b = bas_console_cur();
	int n;

	switch (sh_to) {
	case TO_BASIC:
		/* through the interpreter, which follows where the text is */
		bas_print(buf, len);
		return len;
	case TO_STRING:
		n = len < (int)sizeof(cap) - 1 - cap_len ? len : (int)sizeof(cap) - 1 - cap_len;
		memcpy(cap + cap_len, buf, n);
		cap_len += n;
		return len;
	}
	return b->write(b, buf, len);
}

static int s_ctl(struct esh_stream *s, int op, long *val)
{
	struct bas_stream *b = bas_console_cur();

	switch (op) {
	case ESH_CTL_GET_COLS:
		/* the display: its 40 columns, for the line editor */
		if (!(b->flags & BAS_STREAM_CP437))
			return -1;
		*val = 40;
		return 0;
	case ESH_CTL_GET_SPEED:
		return b->ctl ? b->ctl(b, BAS_CTL_GET_SPEED, val) : -1;
	case ESH_CTL_SET_SPEED:
		return b->ctl ? b->ctl(b, BAS_CTL_SET_SPEED, val) : -1;
	case ESH_CTL_BINARY:
		return b->ctl ? b->ctl(b, BAS_CTL_BINARY, val) : 0;
	}
	return -1;
}

static struct esh_stream stream = { s_getch, s_write, NULL, ESH_STREAM_TTY, NULL, s_ctl, NULL };

/* ---- what the shell sees ---- */

static int flash_info(const char *path, long *total, long *used)
{
	return ux_flash_info("storage", total, used) == UX_OK ? 0 : -1;
}

#if HAVE_SD
static int sd_info(const char *path, long *total, long *used)
{
	return ux_sd_df(total, used) == UX_OK ? 0 : -1;
}

static int sd_check(void)
{
	return ux_sd_check() == UX_OK ? 0 : -1;
}
#endif

static int ram_info(const char *path, long *total, long *used)
{
	long bytes, avail;
	int files;

	ux_ramfs_usage(&files, &bytes, &avail);
	*used = bytes >> 10;
	*total = (bytes + avail) >> 10;
	return 0;
}

/* at the first SHELL: esp32shell set up, with the file systems as
 * FLASH: (the root), SD: ("sd") and RAM: ("ram"), and the command groups
 * which do not fight BASIC for its console, buttons and keyboard
 */
static void sh_setup(void)
{
	static int done;

	if (done)
		return;
	done = 1;
	esh_init(NULL);
	esh_mount("", FLASH_DIR, ux_flash_flat() ? ESH_FLAT : 0, flash_info, NULL);
#if HAVE_SD
	esh_mount("sd", SD_DIR, 0, sd_info, sd_check);
#endif
	esh_mount("ram", RAM_DIR, ESH_FLAT, ram_info, NULL);
	esh_register(&esh_esp_cmds);
	esh_register(&esh_fs_cmds);
	esh_register(&esh_hw_cmds);
	esh_register(&esh_job_cmds);
}

/* ---- running it ---- */

struct sh_job {
	const char *cmd;        /* NULL: interactive */
	int status;             /* <0: no memory for the shell */
	TaskHandle_t waiter;
};

static void sh_task(void *arg)
{
	struct sh_job *j = arg;
	const char *tz = port_getenv("TZ");

	if (!sh)
		sh = esh_new_shell(&stream);
	if (!sh)
		j->status = -1;
	else {
		/* the zone of BASIC's DATE$ and TIME$ for "date" */
		if (tz && *tz)
			esh_setvar(sh, "TZ", tz);
		if (j->cmd) {
			esh_run(sh, j->cmd, strlen(j->cmd));
		} else {
			esh_puts(sh, "esp32shell: \"exit\" comes back to BASIC\n");
			esh_repl(sh);
		}
		j->status = esh_status(sh);
	}
	xTaskNotifyGive(j->waiter);
	vTaskDelete(NULL);
}

/* runs cmd (NULL: the shell until "exit") with its output going to "to";
 * returns its exit status
 */
static int sh_go(const char *cmd, int to)
{
	struct bas_stream *b = bas_console_cur();
	struct sh_job j = { cmd, 0, xTaskGetCurrentTaskHandle() };
	BaseType_t r;

	sh_setup();
	sh_to = to;
	cap_len = 0;
	/* "\n" made "\r\n" by esh when BASIC's console wants it written so */
	stream.flags = ESH_STREAM_TTY;
	if (to == TO_CONSOLE && (b->flags & BAS_STREAM_CRLF))
		stream.flags |= ESH_STREAM_CRLF;
#if !CONFIG_FREERTOS_UNICORE
	r = xTaskCreatePinnedToCore(sh_task, "shell", esh_stack(), &j, 1, NULL, xPortGetCoreID());
#else
	r = xTaskCreate(sh_task, "shell", esh_stack(), &j, 1, NULL);
#endif
	if (r != pdPASS)
		bas_error(7);
	ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
	if (j.status < 0)
		bas_error(7);
	return j.status;
}

/* SHELL [cmd$], SHELL(cmd$) */
void esp_shell_x(int func)
{
	char cmd[256];
	int st;

	if (!func && bas_arg_end()) {
		sh_go(NULL, TO_CONSOLE);
		/* the screen was written behind the editor's back: it goes on
		 * from the last row
		 */
		bas_console_switch(bas_console_cur(), NULL, NULL);
		return;
	}
	bas_arg_str(cmd, sizeof(cmd));
	st = sh_go(cmd, TO_BASIC);
	if (func)
		bas_ret_int(st);
}

/* SHELL$(cmd$): the output, without the final newlines */
void esp_shell_str_x(int func)
{
	char cmd[256];

	if (!func)
		bas_error(2);
	bas_arg_str(cmd, sizeof(cmd));
	sh_go(cmd, TO_STRING);
	while (cap_len && (cap[cap_len - 1] == '\n' || cap[cap_len - 1] == '\r'))
		cap_len--;
	bas_ret_str(cap, cap_len);
}

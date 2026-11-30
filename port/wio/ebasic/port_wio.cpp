// SPDX-License-Identifier: MIT
/*
 * ebasic - Wio Terminal port (ATSAMD51, Seeed's Arduino core), over
 * espux's drivers for the board (platform/wio: LCD, buttons, files,
 * hardware, console) like the ESP ports.
 *
 * The screen is the 320x240 LCD, drawn by the LCD console of port/lcd;
 * the keys come from the USB serial port and from the buttons. Plain file
 * names are on the 4 MB QSPI flash, names starting with "SD:" on the
 * microSD card, both FAT. The card is mounted on first use, and again
 * after an error, so that it may be changed between commands. A program
 * named "autorun" in the flash is run at startup.
 */
#include <Arduino.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/time.h>
#include <time.h>

extern "C" {
#include "basic.h"
#include "lcdcon.h"
#include "lcdkeys.h"
#include "espux_console.h"
#include "espux_lcd.h"
#include "espux_buttons.h"
#include "espux_storage.h"
#include "espux_fs.h"
#include "espux_sys.h"
#include "hw_ux.h"
#if BAS_NET
#include "net_lwip.h"
#endif
}

#ifndef WIO_MEMORY
#define WIO_MEMORY 32767
#endif

#define LCD_W 320
#define LCD_H 240

#define FLASH_DIR "/flash"
#define SD_DIR    "/sd"

/* ---- time ---- */

/* DATE$, TIME$: the clock set by SNTP, RTC or DATE$ / TIME$, in the
 * zone of TZ if something set it (UTC otherwise); from 1970-01-01 at
 * boot until then
 */
static long local_off(time_t t)
{
	struct tm l, g;
	long d;

	/* newlib's tm has no tm_gmtoff: the difference of both */
	localtime_r(&t, &l);
	gmtime_r(&t, &g);
	d = l.tm_year != g.tm_year ? (l.tm_year > g.tm_year ? 1 : -1) : l.tm_yday - g.tm_yday;
	return d * 86400L + (l.tm_hour - g.tm_hour) * 3600L + (l.tm_min - g.tm_min) * 60L;
}

long long port_time(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return (long long)tv.tv_sec + local_off(tv.tv_sec);
}

int port_set_time(long long t)
{
	struct timeval tv = { 0 };

	tv.tv_sec = t - local_off(t);
	return settimeofday(&tv, NULL) ? -1 : 0;
}

int port_setenv(const char *name, const char *val)
{
	int r = val && *val ? setenv(name, val, 1) : unsetenv(name);

	if (!strcmp(name, "TZ"))
		tzset();
	return r ? -1 : 0;
}

const char *port_getenv(const char *name)
{
	return getenv(name);
}

unsigned long port_ms(void)
{
	return ux_ms();
}

void port_sleep_ms(unsigned long ms)
{
	ux_sleep_ms(ms);
}

void port_yield(void)
{
	yield();
}

/* ---- USB serial: the keys typed on a terminal ---- */

static int usb_getch(struct bas_stream *s, int to)
{
	int c = ux_console_getc(to);

	(void)s;
	return c < 0 ? BAS_TIMEOUT : c;
}

/* nothing is shown there, but without a host the output is dropped */
static int usb_write(struct bas_stream *s, const void *buf, int len)
{
	(void)s;
	return ux_console_write(buf, len);
}

static struct bas_stream usb = {
	usb_getch, usb_write, BAS_STREAM_TTY | BAS_STREAM_CRLF, NULL, NULL
};

/* ---- display ---- */

static uint8_t *fbuf;

void port_gfx_flush(int x, int y, int w, int h)
{
	if (fbuf)
		ux_lcd_draw_indexed(x, y, w, h, fbuf, LCD_W, BAS_GFX_BPP, bas_gfx_palette());
}

/* ---- buttons ---- */

/* what each button types: the 5-way switch gives the arrows and Enter;
 * the top buttons, from the right: A a space, B Esc, C Ctrl-C (break)
 */
static const char *keys_map[UX_BTN_NUM];

static struct lcdkeys keys = LCDKEYS_INIT(keys_map, UX_BTN_NUM, 0xf, ux_buttons_read);

static void keys_init(void)
{
	keys_map[UX_BTN_UP] = "\x1b[A";
	keys_map[UX_BTN_DOWN] = "\x1b[B";
	keys_map[UX_BTN_LEFT] = "\x1b[D";
	keys_map[UX_BTN_RIGHT] = "\x1b[C";
	keys_map[UX_BTN_PRESS] = "\r";
	keys_map[UX_BTN_A] = " ";
	keys_map[UX_BTN_B] = "\x1b";
	keys_map[UX_BTN_C] = "\x03";
	ux_buttons_open();
}

static int buttons_key(void)
{
	return lcdkeys_next(&keys);
}

/* ---- files: espux's, on the flash and the card ---- */

/* no absolute path nor ".." component */
static int bad_name(const char *n)
{
	const char *p;

	if (*n == '/')
		return 1;
	for (p = n; *p; p++)
		if ((p == n || p[-1] == '/') && p[0] == '.' && p[1] == '.' && (!p[2] || p[2] == '/'))
			return 1;
	return 0;
}

/* a BASIC name as a path into buf ("/flash/name", "/sd/name"); an empty
 * name is the top directory. -1 if invalid; "Device unavailable" without
 * card.
 */
static int map_name(const char *name, char *buf, int size, int dir)
{
	const char *top = FLASH_DIR;

	if (!strncasecmp(name, "FLASH:", 6))
		name += 6;
	else if (!strncasecmp(name, "SD:", 3)) {
		if (ux_sd_check() != UX_OK)
			bas_error(68);
		name += 3;
		top = SD_DIR;
	}
	if (bad_name(name) || (!*name && !dir))
		return -1;
	if (snprintf(buf, size, "%s%s%s", top, *name ? "/" : "", name) >= size)
		return -1;
	return 0;
}

/* handles are the descriptor + 1 */
#define FD2H(fd) ((void *)(intptr_t)((fd) + 1))
#define H2FD(h)  ((int)(intptr_t)(h) - 1)

void *port_fs_open(const char *name, const char *mode)
{
	char path[300];
	int fl, fd;

	if (map_name(name, path, sizeof(path), 0) < 0)
		return NULL;
	switch (mode[0]) {
	case 'r': fl = O_RDONLY; break;
	case 'w': fl = O_WRONLY | O_CREAT | O_TRUNC; break;
	case 'a': fl = O_WRONLY | O_CREAT | O_APPEND; break;
	default: return NULL;
	}
	fd = ux_open(path, fl, 0666);
	return fd < 0 ? NULL : FD2H(fd);
}

int port_fs_read(void *h, void *buf, int len)
{
	return ux_read(H2FD(h), buf, len);
}

int port_fs_write(void *h, const void *buf, int len)
{
	return ux_write(H2FD(h), buf, len) == len ? len : -1;
}

long port_fs_size(void *h)
{
	long pos = ux_lseek(H2FD(h), 0, SEEK_CUR), size;

	if (pos < 0)
		return -1;
	size = ux_lseek(H2FD(h), 0, SEEK_END);
	ux_lseek(H2FD(h), pos, SEEK_SET);
	return size;
}

void port_fs_close(void *h)
{
	ux_close(H2FD(h));
}

int port_fs_remove(const char *name)
{
	char path[300];

	/* KILL removes files, not directories */
	if (map_name(name, path, sizeof(path), 0) < 0)
		return -1;
	return ux_unlink(path);
}

int port_fs_mkdir(const char *name)
{
	char path[300];

	if (map_name(name, path, sizeof(path), 0) < 0)
		return -1;
	return ux_mkdir(path, 0777);
}

/* a directory which is not empty is refused */
int port_fs_rmdir(const char *name)
{
	char path[300];

	if (map_name(name, path, sizeof(path), 0) < 0)
		return -1;
	return ux_rmdir(path);
}

int port_fs_rename(const char *from, const char *to)
{
	char a[300], b[300];

	if (map_name(from, a, sizeof(a), 0) < 0 || map_name(to, b, sizeof(b), 0) < 0)
		return -1;
	return ux_rename(a, b);
}

struct entry {
	long size;
	char name[];
};

static int entry_cmp(const void *a, const void *b)
{
	return strcmp((*(struct entry * const *)a)->name, (*(struct entry * const *)b)->name);
}

int port_fs_list(const char *dir, int (*cb)(void *arg, const char *name, long size), void *arg)
{
	struct entry **list = NULL, **nl, *e;
	char path[300], full[300];
	const char *name;
	struct stat st;
	ux_dir_t *d;
	int n = 0, i;

	if (map_name(dir, path, sizeof(path), 1) < 0)
		return -1;
	d = ux_opendir(path);
	if (!d)
		return -1;
	while ((name = ux_readdir(d))) {
		snprintf(full, sizeof(full), "%s/%s", path, name);
		if (ux_stat(full, &st))
			continue;
		nl = (struct entry **)realloc(list, (n + 1) * sizeof(*list));
		if (!nl)
			break;
		list = nl;
		e = (struct entry *)malloc(sizeof(*e) + strlen(name) + 1);
		if (!e)
			break;
		strcpy(e->name, name);
		e->size = S_ISDIR(st.st_mode) ? -1 : (long)st.st_size;
		list[n++] = e;
	}
	ux_closedir(d);
	qsort(list, n, sizeof(*list), entry_cmp);
	for (i = 0; i < n; i++)
		if (cb(arg, list[i]->name, list[i]->size))
			break;
	for (i = 0; i < n; i++)
		free(list[i]);
	free(list);
	return 0;
}

/* ---- PEEK, POKE: the RAM; PEEK also reads the internal flash ---- */

int port_peek(unsigned long addr)
{
	return ux_mem_ok(addr, 1, 1, 0) ? *(volatile uint8_t *)addr : -1;
}

int port_poke(unsigned long addr, int val)
{
	if (!ux_mem_ok(addr, 1, 1, 1) || addr < HSRAM_ADDR)
		return -1;
	*(volatile uint8_t *)addr = val;
	return 0;
}

/* ---- extensions ---- */

/* BRIGHTNESS n: the backlight pin has no PWM, so 0 turns it off and
 * any other level on; BRIGHTNESS returns the level set
 */
static int brightness = 100;

static void x_brightness(int func)
{
	long v;

	if (func) {
		bas_ret_int(brightness);
		return;
	}
	v = bas_arg_int();
	if (v < 0 || v > 100)
		bas_error(5);
	ux_lcd_backlight(v);
	brightness = v;
}

static void x_reset(int func)
{
	if (func)
		bas_error(2);
	ux_restart();
}

#if BAS_NET
/* Wi-Fi's memory is taken at startup (rpcWiFi's FreeRTOS heap): what
 * is left in each pool, when the RTL8720DN asks for more
 */
void net_nomem(void)
{
	struct ux_heap h[2];
	char l[64];
	int n = ux_heap_info(h, 2), i;

	for (i = 0; i < n; i++) {
		snprintf(l, sizeof(l), "%s: %lu bytes free\n", h[i].name, h[i].free);
		bas_print(l, strlen(l));
	}
}
#endif

static const struct bas_ext wio_ext[] = {
	HW_EXT
	{ "RESET", x_reset, BAS_STMT },
	{ "CONSOLE", lcdcon_x_console, BAS_BOTH },
	{ "BRIGHTNESS", x_brightness, BAS_BOTH },
#if BAS_NET
	{ "WIFI", net_wifi_x, BAS_STMT },
	{ "WIFI$", net_wifi_ip_x, BAS_FUNC },
	{ "NTP", net_ntp_x, BAS_STMT },
#endif
};

/* ---- startup ---- */

static struct lcdcon lcd;

void setup(void)
{
	struct bas_stream *con = &usb;
	struct stat st;
	void *arena;

	ux_console_open(UX_CON_USB, 115200, 0);
	ux_hw_init();
	keys_init();

	/* the framebuffer first, while the heap is not fragmented */
	fbuf = (uint8_t *)malloc(BAS_GFX_BPP == 4 ? LCD_W * LCD_H / 2 : LCD_W * LCD_H);
	ux_lcd_open(NULL);
	ux_lcd_backlight(100);
	if (fbuf) {
		lcdcon_init(&lcd, fbuf, LCD_W, LCD_H, &usb, buttons_key);
		/* on the USB terminal if one is open, else on the LCD */
		con = lcdcon_auto(&lcd, 500);
	}

	arena = malloc(WIO_MEMORY);
	if (ux_flash_mount(FLASH_DIR, NULL, 0) != UX_OK)
		con->write(con, "No file system\r\n", 16);
	ux_sd_init(SD_DIR, 0, NULL);
	if (!arena || bas_init(arena, WIO_MEMORY, con) < 0) {
		con->write(con, "Not enough memory\r\n", 19);
		for (;;)
			delay(1000);
	}
	if (fbuf)
		bas_gfx(fbuf, LCD_W, LCD_H);
	/* XRECV/XSEND on the USB line, not the console mixing the buttons */
	bas_serial(&usb);
	bas_ext_register(wio_ext, sizeof(wio_ext) / sizeof(wio_ext[0]));
	if (!ux_stat(FLASH_DIR "/autorun.bas", &st))
		bas_exec("RUN \"autorun\"");
}

void loop(void)
{
	bas_repl();	/* SYSTEM restarts the interpreter */
}

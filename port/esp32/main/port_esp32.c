/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF and ESP8266_RTOS_SDK port: time, file systems and
 * PEEK/POKE.
 *
 * Plain names and those starting with "FLASH:" (the core adds it, the
 * first current directory) are files of the internal flash (LittleFS on
 * ESP32, SPIFFS on ESP8266, flat names as on the diskettes of the time),
 * names starting with "SD:" are on the SD card (FAT, with directories),
 * those starting with "RAM:" on the RAM disk of ESP32 (flat, lost at
 * restart). All three are espux's (espux_storage.h, espux_ramfs.h): the
 * card is mounted on first use, and again after an I/O error or when its
 * first sector changed (removed, swapped), so that it may be changed
 * between commands.
 */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#if !CONFIG_IDF_TARGET_ESP8266
#include "espux_ramfs.h"
#endif
#include "espux_sys.h"
#include "espux_storage.h"
#include "basic.h"
#include "port_esp32.h"

#if UX_HAVE_SD && (CONFIG_UX_SD_SPI || CONFIG_UX_SD_SDMMC)
#define HAVE_SD 1
#else
#define HAVE_SD 0
#endif

#define FLASH_DIR "/f"
#define SD_DIR    "/sd"
#define RAM_DIR   "/ram"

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

/* lets the idle task run now and then for the task watchdog */
void port_yield(void)
{
	static unsigned long last;
	unsigned long now = port_ms();

	if (now - last >= 500) {
		last = now;
		ux_sleep_ms(0);
	}
}

/* ---- PEEK/POKE: the RAM, PEEK also the mapped flash ---- */

#if BAS_PEEKPOKE
int port_peek(unsigned long addr)
{
	return ux_mem_ok(addr, 1, 1, 0) ? *(volatile unsigned char *)addr : -1;
}

int port_poke(unsigned long addr, int val)
{
	if (!ux_mem_ok(addr, 1, 1, 1))
		return -1;
	*(volatile unsigned char *)addr = val;
	return 0;
}
#endif

/* ---- file systems ---- */

/* the flash's file system, the RAM disk and the SD card, mounted when
 * first used (espux_storage.h)
 */
int esp_fs_init(void)
{
#if HAVE_SD
	ux_sd_init(SD_DIR, BAS_FILES + 1, NULL);
#endif
#if !CONFIG_IDF_TARGET_ESP8266
	ux_ramfs_mount(RAM_DIR);
#endif
	return ux_flash_mount(FLASH_DIR, "storage", BAS_FILES + 1) == UX_OK ? 0 : -1;
}

/* after an I/O error the card was probably removed: remount next time */
static void sd_check(void)
{
#if HAVE_SD
	ux_sd_error(errno);
#endif
}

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

/* maps a BASIC name to a VFS path into buf; an empty name is the top
 * directory. "Device unavailable" without card.
 */
static char *map_name(const char *name, char *buf, int size, int dir)
{
	const char *top = FLASH_DIR;

	if (!strncasecmp(name, "FLASH:", 6))
		name += 6;
	else if (!strncasecmp(name, "SD:", 3)) {
#if HAVE_SD
		if (ux_sd_check() != UX_OK)
			bas_error(68);
		name += 3;
		top = SD_DIR;
#else
		bas_error(68);
#endif
	} else if (!strncasecmp(name, "RAM:", 4)) {
#if CONFIG_IDF_TARGET_ESP8266
		bas_error(68);
#else
		name += 4;
		top = RAM_DIR;
#endif
	}
	if (bad_name(name) || (!*name && !dir))
		return NULL;
	snprintf(buf, size, *name ? "%s/%s" : "%s", top, name);
	return buf;
}

#define FD2H(fd) ((void *)(intptr_t)((fd) + 1))
#define H2FD(h)  ((int)(intptr_t)(h) - 1)

void *port_fs_open(const char *name, const char *mode)
{
	char path[300];
	struct stat st;
	int flags, fd;

	if (!map_name(name, path, sizeof(path), 0))
		return NULL;
	switch (mode[0]) {
	case 'r': flags = O_RDONLY; break;
	case 'w': flags = O_WRONLY | O_CREAT | O_TRUNC; break;
	case 'a': flags = O_WRONLY | O_CREAT | O_APPEND; break;
	default: return NULL;
	}
	fd = open(path, flags, 0666);
	if (fd < 0) {
		sd_check();
		return NULL;
	}
	if (fstat(fd, &st) == 0 && S_ISDIR(st.st_mode)) {
		close(fd);
		return NULL;
	}
	return FD2H(fd);
}

int port_fs_read(void *f, void *buf, int len)
{
	int n = read(H2FD(f), buf, len);

	if (n < 0)
		sd_check();
	return n;
}

int port_fs_write(void *f, const void *buf, int len)
{
	int n = write(H2FD(f), buf, len);

	if (n < 0)
		sd_check();
	return n;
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
	char path[300];

	return map_name(name, path, sizeof(path), 0) ? unlink(path) : -1;
}

int port_fs_rename(const char *from, const char *to)
{
	char a[300], b[300];

	/* map both first: the card is mounted by the first one */
	if (!map_name(from, a, sizeof(a), 0) || !map_name(to, b, sizeof(b), 0))
		return -1;
	if (strncmp(a, b, 3))
		return -1;	/* across devices */
	return rename(a, b);
}

/* not on SPIFFS (ESP8266) nor on the RAM disk, which have none */
int port_fs_mkdir(const char *name)
{
	char path[300];

	return map_name(name, path, sizeof(path), 0) ? mkdir(path, 0777) : -1;
}

int port_fs_rmdir(const char *name)
{
	char path[300];

	return map_name(name, path, sizeof(path), 0) ? rmdir(path) : -1;
}

static int name_cmp(const void *a, const void *b)
{
	return strcmp(*(char * const *)a, *(char * const *)b);
}

int port_fs_list(const char *dir, int (*cb)(void *arg, const char *name, long size), void *arg)
{
	char path[300], file[300 + 258], **names = NULL, **nn;
	struct dirent *de;
	struct stat st;
	int n = 0, i;
	DIR *d;

	if (!map_name(dir, path, sizeof(path), 1))
		return -1;
	d = opendir(path);
	if (!d) {
		sd_check();
		return -1;
	}
	while ((de = readdir(d))) {
		if (de->d_name[0] == '.')
			continue;
		nn = realloc(names, (n + 1) * sizeof(*names));
		if (!nn)
			break;
		names = nn;
		names[n] = strdup(de->d_name);
		if (!names[n])
			break;
		n++;
	}
	closedir(d);
	qsort(names, n, sizeof(*names), name_cmp);
	for (i = 0; i < n; i++) {
		snprintf(file, sizeof(file), "%s/%s", path, names[i]);
		if (!stat(file, &st) && cb(arg, names[i], S_ISDIR(st.st_mode) ? -1 : (long)st.st_size))
			break;
	}
	for (i = 0; i < n; i++)
		free(names[i]);
	free(names);
	return 0;
}

/* 1 if the file exists, for the "autorun" program */
int esp_fs_exists(const char *name)
{
	char path[300];
	struct stat st;

	return map_name(name, path, sizeof(path), 0) && !stat(path, &st);
}

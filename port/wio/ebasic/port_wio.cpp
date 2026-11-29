// SPDX-License-Identifier: MIT
/*
 * ebasic - Wio Terminal port (ATSAMD51, Seeed's Arduino core).
 *
 * The screen is the 320x240 LCD, drawn by the LCD console of port/lcd;
 * the keys come from the USB serial port and from the buttons. Plain file
 * names are on the 4 MB QSPI flash, names starting with "SD:" on the
 * microSD card, both FAT. The card is mounted on first use, and again
 * after an error, so that it may be changed between commands. A program
 * named "autorun" in the flash is run at startup.
 */
#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <Seeed_FS.h>
#include "SD/Seeed_SD.h"
#include <Seeed_SFUD.h>

extern "C" {
#include "basic.h"
#include "lcdcon.h"
#include "lcdkeys.h"
#if BAS_NET
#include "net_lwip.h"
#endif
}

#ifndef WIO_MEMORY
#define WIO_MEMORY 32767
#endif

#define LCD_W 320
#define LCD_H 240

/* ---- time ---- */

unsigned long port_ms(void)
{
	return millis();
}

void port_sleep_ms(unsigned long ms)
{
	delay(ms ? ms : 1);
}

void port_yield(void)
{
	yield();
}

/* ---- USB serial: the keys typed on a terminal ---- */

static int usb_getch(struct bas_stream *s, int to)
{
	unsigned long t0 = millis();

	(void)s;
	for (;;) {
		if (Serial.available() > 0)
			return Serial.read();
		if (to >= 0 && (long)(millis() - t0) >= to)
			return BAS_TIMEOUT;
		yield();
	}
}

/* nothing is shown there, but without a host the output is dropped */
static int usb_write(struct bas_stream *s, const void *buf, int len)
{
	(void)s;
	if (Serial)
		Serial.write((const uint8_t *)buf, len);
	return len;
}

static struct bas_stream usb = {
	usb_getch, usb_write, BAS_STREAM_TTY | BAS_STREAM_CRLF, NULL, NULL
};

/* ---- display ---- */

static TFT_eSPI tft;
static uint8_t *fbuf;

static uint16_t rgb565(uint32_t c)
{
	return (c >> 8 & 0xf800) | (c >> 5 & 0x07e0) | (c >> 3 & 0x001f);
}

void port_gfx_flush(int x, int y, int w, int h)
{
	static uint16_t line[LCD_W];
	const uint32_t *pal = bas_gfx_palette();
	int i, j, px;

	if (!fbuf || w <= 0 || h <= 0)
		return;
	tft.startWrite();
	tft.setAddrWindow(x, y, w, h);
	for (j = y; j < y + h; j++) {
		for (i = x; i < x + w; i++) {
#if BAS_GFX_BPP == 4
			px = fbuf[(j * LCD_W + i) >> 1];
			px = i & 1 ? px & 15 : px >> 4;
#else
			px = fbuf[j * LCD_W + i];
#endif
			line[i - x] = rgb565(pal[px]);
		}
		tft.pushColors(line, w, true);
	}
	tft.endWrite();
}

/* ---- buttons ---- */

enum { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_PRESS, B_A, B_B, B_C, B_NUM };

/* what each button types: the 5-way switch gives the arrows and Enter;
 * the top buttons, from the right: A a space, B Esc, C Ctrl-C (break)
 */
static const char *const keys_map[B_NUM] = {
	"\x1b[A", "\x1b[B", "\x1b[D", "\x1b[C", "\r",
	" ", "\x1b", "\x03",
};

static const uint8_t keys_pin[B_NUM] = {
	WIO_5S_UP, WIO_5S_DOWN, WIO_5S_LEFT, WIO_5S_RIGHT, WIO_5S_PRESS,
	WIO_KEY_A, WIO_KEY_B, WIO_KEY_C,
};

static unsigned read_buttons(void)
{
	unsigned b = 0;
	int i;

	for (i = 0; i < B_NUM; i++)
		if (digitalRead(keys_pin[i]) == LOW)
			b |= 1u << i;
	return b;
}

static struct lcdkeys keys = LCDKEYS_INIT(keys_map, B_NUM, 0xf, read_buttons);

static int buttons_key(void)
{
	return lcdkeys_next(&keys);
}

/* ---- file systems: FatFs on the QSPI flash and on the card ---- */

static int flash_drv = -1, sd_drv = -1;

static void flash_mount(void)
{
	BYTE d;

	/* it takes the first free FatFs drive, formatted if needed */
	if (ff_diskio_get_drive(&d) == 0 && SFUD.begin(104000000UL))
		flash_drv = d;
}

static int sd_mount(void)
{
	BYTE d;

	if (sd_drv >= 0)
		return 0;
	if (ff_diskio_get_drive(&d) != 0 || !SD.begin(SDCARD_SS_PIN, SDCARD_SPI, 4000000UL))
		return -1;
	sd_drv = d;
	return 0;
}

/* after an error the card was probably removed: remount next time */
static void sd_check(int drv)
{
	if (drv == sd_drv && drv >= 0) {
		SD.end();
		sd_drv = -1;
	}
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

/* maps a BASIC name to a FatFs path ("0:/name") in buf, returns the drive
 * or <0; an empty name is the top directory. "Device unavailable" without
 * card. Called before any object needing a destructor is built, since
 * bas_error() does not return.
 */
static int map_name(const char *name, char *buf, int size, int dir)
{
	int drv = flash_drv;

	if (!strncasecmp(name, "FLASH:", 6))
		name += 6;
	else if (!strncasecmp(name, "SD:", 3)) {
		if (sd_mount())
			bas_error(68);
		name += 3;
		drv = sd_drv;
	}
	if (drv < 0 || bad_name(name) || (!*name && !dir))
		return -1;
	snprintf(buf, size, "%d:/%s", drv, name);
	return drv;
}

struct wfile {
	FIL fil;
	int drv;
};

void *port_fs_open(const char *name, const char *mode)
{
	char path[300];
	struct wfile *f;
	BYTE m;
	int drv;

	drv = map_name(name, path, sizeof(path), 0);
	if (drv < 0)
		return NULL;
	switch (mode[0]) {
	case 'r': m = FA_READ; break;
	case 'w': m = FA_WRITE | FA_CREATE_ALWAYS; break;
	case 'a': m = FA_WRITE | FA_OPEN_APPEND; break;
	default: return NULL;
	}
	f = (struct wfile *)malloc(sizeof(*f));
	if (!f)
		return NULL;
	if (f_open(&f->fil, path, m) != FR_OK) {
		free(f);
		sd_check(drv);
		return NULL;
	}
	f->drv = drv;
	return f;
}

int port_fs_read(void *h, void *buf, int len)
{
	struct wfile *f = (struct wfile *)h;
	UINT n;

	if (f_read(&f->fil, buf, len, &n) != FR_OK) {
		sd_check(f->drv);
		return -1;
	}
	return n;
}

int port_fs_write(void *h, const void *buf, int len)
{
	struct wfile *f = (struct wfile *)h;
	UINT n;

	if (f_write(&f->fil, buf, len, &n) != FR_OK || (int)n != len) {
		sd_check(f->drv);
		return -1;
	}
	return n;
}

long port_fs_size(void *h)
{
	return f_size(&((struct wfile *)h)->fil);
}

void port_fs_close(void *h)
{
	struct wfile *f = (struct wfile *)h;

	f_close(&f->fil);
	free(f);
}

int port_fs_remove(const char *name)
{
	char path[300];
	FILINFO fi;

	if (map_name(name, path, sizeof(path), 0) < 0)
		return -1;
	/* KILL removes files, not directories */
	if (f_stat(path, &fi) != FR_OK || (fi.fattrib & AM_DIR))
		return -1;
	return f_unlink(path) == FR_OK ? 0 : -1;
}

int port_fs_mkdir(const char *name)
{
	char path[300];

	if (map_name(name, path, sizeof(path), 0) < 0)
		return -1;
	return f_mkdir(path) == FR_OK ? 0 : -1;
}

/* FatFs refuses to remove a directory which is not empty */
int port_fs_rmdir(const char *name)
{
	char path[300];
	FILINFO fi;

	if (map_name(name, path, sizeof(path), 0) < 0)
		return -1;
	if (f_stat(path, &fi) != FR_OK || !(fi.fattrib & AM_DIR))
		return -1;
	return f_unlink(path) == FR_OK ? 0 : -1;
}

int port_fs_rename(const char *from, const char *to)
{
	char a[300], b[300];
	int da, db;

	/* map both first: the card is mounted by the first one */
	da = map_name(from, a, sizeof(a), 0);
	db = map_name(to, b, sizeof(b), 0);
	if (da < 0 || db < 0 || da != db)
		return -1;	/* across devices */
	/* FatFs takes the new name without its drive */
	return f_rename(a, strchr(b, ':') + 1) == FR_OK ? 0 : -1;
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
	char path[300];
	FILINFO fi;
	int n = 0, i, drv;
	DIR d;

	drv = map_name(dir, path, sizeof(path), 1);
	if (drv < 0)
		return -1;
	if (f_opendir(&d, path) != FR_OK) {
		sd_check(drv);
		return -1;
	}
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if (fi.fname[0] == '.' || (fi.fattrib & (AM_HID | AM_SYS)))
			continue;
		nl = (struct entry **)realloc(list, (n + 1) * sizeof(*list));
		if (!nl)
			break;
		list = nl;
		e = (struct entry *)malloc(sizeof(*e) + strlen(fi.fname) + 1);
		if (!e)
			break;
		strcpy(e->name, fi.fname);
		e->size = fi.fattrib & AM_DIR ? -1 : (long)fi.fsize;
		list[n++] = e;
	}
	f_closedir(&d);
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
	if (addr < FLASH_SIZE || (addr >= HSRAM_ADDR && addr < HSRAM_ADDR + HSRAM_SIZE))
		return *(volatile uint8_t *)addr;
	return -1;
}

int port_poke(unsigned long addr, int val)
{
	if (addr < HSRAM_ADDR || addr >= HSRAM_ADDR + HSRAM_SIZE)
		return -1;
	*(volatile uint8_t *)addr = val;
	return 0;
}

/* ---- extensions ---- */

/* the GPIO, ADC, PWM, I2C... statements, in hw_wio.cpp */
void wio_pin_x(int func);
void wio_pinmode_x(int func);
void wio_pulse_x(int func);
void wio_count_x(int func);
void wio_dht_x(int func);
void wio_adc_x(int func);
void wio_pwm_x(int func);
void wio_i2c_x(int func);
void wio_i2cscan_x(int func);
void wio_i2cwrite_x(int func);
void wio_i2cread_x(int func);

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
	digitalWrite(LCD_BACKLIGHT, v ? HIGH : LOW);
	brightness = v;
}

static void x_reset(int func)
{
	if (func)
		bas_error(2);
	NVIC_SystemReset();
}

#if BAS_NET
extern "C" char *sbrk(int incr);

/* Wi-Fi's memory is taken at startup (rpcWiFi's FreeRTOS heap): what
 * is left for the program, when the RTL8720DN asks for more
 */
void net_nomem(void)
{
	char l[64];
	char top;

	snprintf(l, sizeof(l), "%u bytes free\n", (unsigned)(&top - sbrk(0)));
	bas_print(l, strlen(l));
}
#endif

static const struct bas_ext wio_ext[] = {
	{ "PIN", wio_pin_x },
	{ "PINMODE", wio_pinmode_x },
	{ "PULSE", wio_pulse_x },
	{ "COUNT", wio_count_x },
	{ "DHT", wio_dht_x },
	{ "ADC", wio_adc_x },
	{ "PWM", wio_pwm_x },
	{ "I2C", wio_i2c_x },
	{ "I2CSCAN", wio_i2cscan_x },
	{ "I2CWRITE", wio_i2cwrite_x },
	{ "I2CREAD$", wio_i2cread_x },
	{ "RESET", x_reset },
	{ "CONSOLE", lcdcon_x_console },
	{ "BRIGHTNESS", x_brightness },
#if BAS_NET
	{ "WIFI", net_wifi_x },
	{ "WIFI$", net_wifi_ip_x },
#endif
};

/* ---- startup ---- */

static struct lcdcon lcd;

void setup(void)
{
	struct bas_stream *con = &usb;
	void *arena;
	FILINFO fi;
	char path[16];
	int i;

	Serial.begin(115200);
	for (i = 0; i < B_NUM; i++)
		pinMode(keys_pin[i], INPUT_PULLUP);

	/* the framebuffer first, while the heap is not fragmented */
	fbuf = (uint8_t *)malloc(BAS_GFX_BPP == 4 ? LCD_W * LCD_H / 2 : LCD_W * LCD_H);
	tft.begin();
	tft.setRotation(3);
	tft.fillScreen(TFT_BLACK);
	if (fbuf) {
		lcdcon_init(&lcd, fbuf, LCD_W, LCD_H, &usb, buttons_key);
		/* on the USB terminal if one is open, else on the LCD */
		con = lcdcon_auto(&lcd, 500);
	}

	arena = malloc(WIO_MEMORY);
	flash_mount();
	if (flash_drv < 0)
		con->write(con, "No file system\r\n", 16);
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
	snprintf(path, sizeof(path), "%d:/autorun.bas", flash_drv);
	if (flash_drv >= 0 && f_stat(path, &fi) == FR_OK)
		bas_exec("RUN \"autorun\"");
}

void loop(void)
{
	bas_repl();	/* SYSTEM restarts the interpreter */
}

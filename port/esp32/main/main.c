/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF and ESP8266_RTOS_SDK entry point: the console on UART0
 * or on the USB Serial/JTAG port, or on a display with the keys from
 * there and from the buttons, and the interpreter task. A program named
 * "autorun" in the internal flash is run at startup.
 */
#include <stdint.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "basic.h"
#include "port_esp32.h"
#include "espux_console.h"
#if CONFIG_UX_LCD_ILI9341
#include "esp_heap_caps.h"
#include "espux_lcd.h"
#include "espux_buttons.h"
#include "lcdcon.h"
#endif
#if CONFIG_EBASIC_BT_KEYBOARD
#include "espux_btkb.h"
#endif

/* the console, UART0 or the USB Serial/JTAG port (espux) */
static int con_getch(struct bas_stream *s, int to)
{
	int c = ux_console_getc(to);

	return c < 0 ? BAS_TIMEOUT : c;
}

static int con_write(struct bas_stream *s, const void *buf, int len)
{
	return ux_console_write(buf, len);
}

/* BAUDRATE; the console adds no CR: BAS_CTL_BINARY has nothing to do */
static int con_ctl(struct bas_stream *s, int op, long *val)
{
	long v;

	switch (op) {
	case BAS_CTL_GET_SPEED:
		v = ux_console_speed();
		if (v < 0)
			return -1;
		*val = v;
		return 0;
	case BAS_CTL_SET_SPEED:
		return ux_console_set_speed(*val) == UX_OK ? 0 : -1;
	case BAS_CTL_BINARY:
		return 0;
	}
	return -1;
}

static void con_init(void)
{
	/* a large input buffer for pasted programs */
#if CONFIG_EBASIC_CONSOLE_USB
	ux_console_open(UX_CON_USB, 0, 4096);
#else
	ux_console_open(UX_CON_UART, CONFIG_EBASIC_UART_BAUD, 4096);
#endif
}

static struct bas_stream con = {
	con_getch, con_write, BAS_STREAM_TTY | BAS_STREAM_CRLF, NULL, con_ctl
};

#if CONFIG_UX_LCD_ILI9341
static struct lcdcon lcd;

static int buttons;   /* the board has buttons, set up */

/* the keys typed with the buttons and on a Bluetooth keyboard */
static int keys_next(void)
{
	int c = buttons ? esp_buttons_key() : -1;

#if CONFIG_EBASIC_BT_KEYBOARD
	if (c < 0)
		c = ux_btkb_key();
#endif
	return c;
}

/* the graphics statements and the LCD console draw in the framebuffer,
 * sent from there to the display
 */
static const uint8_t *fbuf;

void port_gfx_flush(int x, int y, int w, int h)
{
	ux_lcd_draw_indexed(x, y, w, h, fbuf, 320, BAS_GFX_BPP, bas_gfx_palette());
}

/* the display or the UART terminal becomes the console, the keys come
 * from both
 */
static struct bas_stream *lcd_console(void **fb)
{
	size_t size = BAS_GFX_BPP == 4 ? 320 * 240 / 2 : 320 * 240;

	*fb = NULL;
#if CONFIG_EBASIC_LCD_FB_PSRAM
	*fb = heap_caps_malloc(size, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#endif
	if (!*fb)
		*fb = heap_caps_malloc(size, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
	/* before the SD card on the same bus, which it would disturb */
	if (!*fb || ux_lcd_open(NULL) != UX_OK) {
		con_write(&con, "No display\r\n", 12);
		free(*fb);
		*fb = NULL;
		return &con;
	}
	fbuf = *fb;
	ux_lcd_backlight(100);
	buttons = ux_buttons_open() == UX_OK;
	lcdcon_init(&lcd, *fb, 320, 240, &con, keys_next);
	/* on the terminal if one is connected, else on the display */
	return lcdcon_auto(&lcd, 300);
}
#endif

static void basic_task(void *arg)
{
	struct bas_stream *cons = &con;
	void *arena, *fb = NULL;

	con_init();
#if CONFIG_UX_LCD_ILI9341
	/* the framebuffer first, while the heap is not fragmented */
	cons = lcd_console(&fb);
#endif
	arena = malloc(CONFIG_EBASIC_MEMORY);
	if (esp_fs_init() < 0)
		cons->write(cons, "No file system\r\n", 16);
	if (!arena || bas_init(arena, CONFIG_EBASIC_MEMORY, cons) < 0) {
		cons->write(cons, "Not enough memory\r\n", 19);
		vTaskDelete(NULL);
	}
#if CONFIG_UX_LCD_ILI9341
	if (fb)
		bas_gfx(fb, 320, 240);
#endif
	(void)fb;
#if CONFIG_UX_LCD_ILI9341
	/* XRECV/XSEND on the UART, not the console mixing the buttons */
	bas_serial(&con);
#endif
	esp_ext_register();
#if CONFIG_UX_BUTTONS_ODROID_GO
	/* MENU, VOLUME, SELECT and START send F1 to F4: break, backspace and
	 * Esc as before, START pairs a Bluetooth keyboard if there is one
	 */
	bas_key_set(1, "\x03");
	bas_key_set(2, "\x08");
	bas_key_set(3, "\x1b");
#if CONFIG_EBASIC_BT_KEYBOARD
	bas_key_set(4, "BTKEYB\r");
	bas_hint("F4 (START): pair a Bluetooth keyboard\n");
#else
	bas_key_set(4, "\t");
#endif
#endif
#if CONFIG_EBASIC_BT_KEYBOARD
	/* in the background: it takes a while and the console is ready */
	if (fb)
#if CONFIG_EBASIC_BT_LAYOUT_FR
		ux_btkb_start("ebasic", UX_KB_FR);
#else
		ux_btkb_start("ebasic", UX_KB_US);
#endif
#endif
	if (esp_fs_exists("autorun.bas"))
		bas_exec("RUN \"autorun\"");
	for (;;)
		bas_repl();	/* SYSTEM restarts the interpreter */
}

void app_main(void)
{
#ifdef CONFIG_EBASIC_TZ
	if (*CONFIG_EBASIC_TZ)
		port_setenv("TZ", CONFIG_EBASIC_TZ);
#endif
#if !CONFIG_IDF_TARGET_ESP8266 && !CONFIG_FREERTOS_UNICORE
	/* on the second core, away from Wi-Fi, lwIP and Bluetooth (core 0):
	 * their packets and beacons would otherwise take the program's time
	 */
	xTaskCreatePinnedToCore(basic_task, "basic", CONFIG_EBASIC_STACK, NULL, 1, NULL,
	                        portNUM_PROCESSORS - 1);
#else
	xTaskCreate(basic_task, "basic", CONFIG_EBASIC_STACK, NULL, 1, NULL);
#endif
}

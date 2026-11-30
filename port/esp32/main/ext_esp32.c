/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF and ESP8266_RTOS_SDK port extensions:
 *
 *   PIN, PINMODE, PULSE, COUNT, DHT, ADC, PWM, I2C...  see ../../../glue/hw_espux.c
 *   RESET       restarts the board
 *   MEM         shows the system's memory (heap) left, besides FRE's
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "esp_system.h"
#include "espux_sys.h"
#include "esp_log.h"
#if !CONFIG_IDF_TARGET_ESP8266
#include "esp_heap_caps.h"
#endif
#include "sdkconfig.h"
#include "basic.h"
#include "port_esp32.h"
#include "hw_espux.h"
#if !CONFIG_IDF_TARGET_ESP8266
#include "soc/uart_pins.h"
#endif
#if !CONFIG_IDF_TARGET_ESP8266
#include "espux_ramfs.h"
#endif
#if CONFIG_UX_LCD_ILI9341
#include "espux_lcd.h"
#include "lcdcon.h"
#endif
#if CONFIG_EBASIC_WIFI
#include "net_espux.h"
#endif

static void x_reset(int func)
{
	if (func)
		bas_error(2);
	ux_restart();
}

#if CONFIG_UX_LCD_ILI9341
static int brightness = 100;

/* BRIGHTNESS n sets the backlight from 0 (off) to 100 (the default),
 * BRIGHTNESS returns it
 */
static void x_brightness(int func)
{
	long v;

	if (func) {
		bas_ret_int(brightness);
		return;
	}
	v = bas_arg_int();
	if (v < 0 || v > 100 || ux_lcd_backlight(v) != UX_OK)
		bas_error(5);
	brightness = v;
}
#endif

/* sizes in kB; <big> is the largest block, ~0 when unknown */
static void mem_line(const char *what, unsigned free, unsigned big, unsigned low)
{
	char l[80];
	int n;

	n = snprintf(l, sizeof(l), "%-7s%4u kB free, ", what, free >> 10);
	if (big != ~0U)
		n += snprintf(l + n, sizeof(l) - n, "%u kB in one block, ", big >> 10);
	snprintf(l + n, sizeof(l) - n, "%u kB at lowest\n", low >> 10);
	bas_print(l, strlen(l));
}

/* MEM: what the system has left for Wi-Fi, Bluetooth, files... */
static void x_mem(int func)
{
	if (func || !bas_arg_end())
		bas_error(2);
#if CONFIG_IDF_TARGET_ESP8266
	mem_line("Heap:", esp_get_free_heap_size(), ~0U, esp_get_minimum_free_heap_size());
#else
	/* internal RAM, which PSRAM cannot replace for DMA, stacks... */
	mem_line("Heap:", heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
	         heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
	         heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
	mem_line("DMA:", heap_caps_get_free_size(MALLOC_CAP_DMA),
	         heap_caps_get_largest_free_block(MALLOC_CAP_DMA),
	         heap_caps_get_minimum_free_size(MALLOC_CAP_DMA));
	if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM))
		mem_line("PSRAM:", heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
		         heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
		         heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM));
	{
		char l[64];
		long bytes;
		int files;

		ux_ramfs_usage(&files, &bytes, NULL);
		snprintf(l, sizeof(l), "%-7s%4ld kB in %d file%s\n", "RAM:", (bytes + 1023) >> 10,
		         files, files == 1 ? "" : "s");
		bas_print(l, strlen(l));
	}
#endif
}

static const struct bas_ext esp_ext[] = {
	HW_EXT
	{ "RESET", x_reset, BAS_STMT },
	{ "MEM", x_mem, BAS_STMT },
#if CONFIG_UX_LCD_ILI9341
	{ "CONSOLE", lcdcon_x_console, BAS_BOTH },
	{ "BRIGHTNESS", x_brightness, BAS_BOTH },
#endif
#if CONFIG_EBASIC_BT_KEYBOARD
	{ "BTKEYB", esp_btkb_x, BAS_BOTH },
#endif
#if CONFIG_EBASIC_WIFI
	{ "WIFI", net_wifi_x, BAS_STMT },
	{ "WIFI$", net_wifi_ip_x, BAS_FUNC },
	{ "NTP", net_ntp_x, BAS_STMT },
#endif
#if BAS_ESH
	{ "SHELL", esp_shell_x, BAS_BOTH },
	{ "SHELL$", esp_shell_str_x, BAS_FUNC },
#endif
};

#define BIT_IF(n) ((n) >= 0 && (n) < 64 ? 1ULL << (n) : 0)

/* the pins out of PIN's and the others' reach besides those espux's
 * drivers reserve (SPI bus, SD card, display, buttons): the console's,
 * and the backlight, which BRIGHTNESS drives
 */
static void esp_hw_init(void)
{
	uint64_t r = 0;

#if CONFIG_IDF_TARGET_ESP8266
	r |= BIT_IF(1) | BIT_IF(3);     /* the console's UART0 */
#elif CONFIG_EBASIC_CONSOLE_UART && defined(U0TXD_GPIO_NUM)
	r |= BIT_IF(U0TXD_GPIO_NUM) | BIT_IF(U0RXD_GPIO_NUM);
#endif
#if CONFIG_UX_LCD_ILI9341
	r |= BIT_IF(CONFIG_UX_LCD_BL);
#endif
	ux_hw_init();
	ux_pin_reserve(r);
}

void esp_ext_register(void)
{
	esp_hw_init();
	bas_ext_register(esp_ext, sizeof(esp_ext) / sizeof(esp_ext[0]));
}

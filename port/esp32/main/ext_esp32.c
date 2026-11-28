/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF and ESP8266_RTOS_SDK port extensions:
 *
 *   PIN n, v    drives GPIO n to level v (0 or not 0)
 *   PIN(n)      reads GPIO n (also the level of a driven one)
 *   RESET       restarts the board
 *   MEM         shows the system's memory (heap) left, besides FRE's
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_system.h"
#if !CONFIG_IDF_TARGET_ESP8266
#include "esp_heap_caps.h"
#endif
#include "sdkconfig.h"
#include "basic.h"
#include "port_esp32.h"
#if CONFIG_EBASIC_LCD_ILI9341
#include "lcdcon.h"
#endif

static uint64_t outputs;	/* pins driven by PIN n, v */

#if CONFIG_IDF_TARGET_ESP8266
/* GPIO6-11 are the flash; the input buffer stays on with the output */
#define PIN_OK(n)      (GPIO_IS_VALID_GPIO(n) && ((n) < 6 || (n) > 11))
#define PIN_OUT_OK(n)  PIN_OK(n)
#define PIN_OUT_MODE   GPIO_MODE_OUTPUT
#define gpio_reset_pin(n)
#else
#define PIN_OK(n)      GPIO_IS_VALID_GPIO(n)
#define PIN_OUT_OK(n)  GPIO_IS_VALID_OUTPUT_GPIO(n)
#define PIN_OUT_MODE   GPIO_MODE_INPUT_OUTPUT
#endif

static void x_pin(int func)
{
	long n = bas_arg_int();

	if (n < 0 || !PIN_OK(n))
		bas_error(5);
	if (func) {
		if (!(outputs >> n & 1))
			gpio_set_direction(n, GPIO_MODE_INPUT);
		bas_ret_int(gpio_get_level(n));
		return;
	}
	if (!bas_arg_next())
		bas_error(2);
	if (!PIN_OUT_OK(n))
		bas_error(5);
	if (!(outputs >> n & 1)) {
		gpio_reset_pin(n);
		gpio_set_direction(n, PIN_OUT_MODE);
		outputs |= 1ULL << n;
	}
	gpio_set_level(n, bas_arg_int() != 0);
}

static void x_reset(int func)
{
	if (func)
		bas_error(2);
	esp_restart();
}

#if CONFIG_EBASIC_LCD_ILI9341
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
	if (v < 0 || v > 100 || esp_lcd_brightness(v) < 0)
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

		esp_ramfs_usage(&files, &bytes);
		snprintf(l, sizeof(l), "%-7s%4ld kB in %d file%s\n", "RAM:", (bytes + 1023) >> 10,
		         files, files == 1 ? "" : "s");
		bas_print(l, strlen(l));
	}
#endif
}

static const struct bas_ext esp_ext[] = {
	{ "PIN", x_pin },
	{ "RESET", x_reset },
	{ "MEM", x_mem },
#if CONFIG_EBASIC_LCD_ILI9341
	{ "CONSOLE", lcdcon_x_console },
	{ "BRIGHTNESS", x_brightness },
#endif
#if CONFIG_EBASIC_BT_KEYBOARD
	{ "BTKEYB", esp_btkb_x },
#endif
#if CONFIG_EBASIC_WIFI
	{ "WIFI", esp_wifi_x },
	{ "WIFI$", esp_wifi_ip_x },
#endif
};

void esp_ext_register(void)
{
	bas_ext_register(esp_ext, sizeof(esp_ext) / sizeof(esp_ext[0]));
}

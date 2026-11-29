/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF and ESP8266_RTOS_SDK port extensions:
 *
 *   PIN, PINMODE, PULSE, COUNT, DHT, ADC, PWM, I2C...  see hw_esp32.c
 *   RESET       restarts the board
 *   MEM         shows the system's memory (heap) left, besides FRE's
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "esp_system.h"
#include "esp_log.h"
#if !CONFIG_IDF_TARGET_ESP8266
#include "esp_heap_caps.h"
#endif
#include "sdkconfig.h"
#include "basic.h"
#include "port_esp32.h"
#if !CONFIG_IDF_TARGET_ESP8266
#include "espux_ramfs.h"
#endif
#if CONFIG_UX_LCD_ILI9341
#include "espux_lcd.h"
#include "lcdcon.h"
#endif
#if CONFIG_EBASIC_WIFI
#include "net_lwip.h"
#endif

static void x_reset(int func)
{
	if (func)
		bas_error(2);
	esp_restart();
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
	{ "PIN", esp_pin_x },
	{ "PINMODE", esp_pinmode_x },
	{ "PULSE", esp_pulse_x },
	{ "COUNT", esp_count_x },
	{ "DHT", esp_dht_x },
	{ "ADC", esp_adc_x },
#if !CONFIG_IDF_TARGET_ESP8266
	{ "PWM", esp_pwm_x },
	{ "I2C", esp_i2c_x },
	{ "I2CSCAN", esp_i2cscan_x },
	{ "I2CWRITE", esp_i2cwrite_x },
	{ "I2CREAD$", esp_i2cread_x },
#endif
	{ "RESET", x_reset },
	{ "MEM", x_mem },
#if CONFIG_UX_LCD_ILI9341
	{ "CONSOLE", lcdcon_x_console },
	{ "BRIGHTNESS", x_brightness },
#endif
#if CONFIG_EBASIC_BT_KEYBOARD
	{ "BTKEYB", esp_btkb_x },
#endif
#if CONFIG_EBASIC_WIFI
	{ "WIFI", net_wifi_x },
	{ "WIFI$", net_wifi_ip_x },
#endif
};

void esp_ext_register(void)
{
	esp_hw_init();
	bas_ext_register(esp_ext, sizeof(esp_ext) / sizeof(esp_ext[0]));
}

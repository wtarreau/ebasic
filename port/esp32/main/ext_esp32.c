/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF and ESP8266_RTOS_SDK port extensions:
 *
 *   PIN n, v    drives GPIO n to level v (0 or not 0)
 *   PIN(n)      reads GPIO n (also the level of a driven one)
 *   PINMODE n, mode$  "IN", "OUT", "OD" (open drain), "UP", "DOWN" or
 *               "FLOAT" (pull resistors)
 *   RESET       restarts the board
 *   MEM         shows the system's memory (heap) left, besides FRE's
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_system.h"
#include "esp_log.h"
#if !CONFIG_IDF_TARGET_ESP8266
#include "esp_heap_caps.h"
#include "esp_rom_gpio.h"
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
#define PIN_OD_MODE    GPIO_MODE_OUTPUT_OD
#else
#define PIN_OK(n)      GPIO_IS_VALID_GPIO(n)
#define PIN_OUT_OK(n)  GPIO_IS_VALID_OUTPUT_GPIO(n)
#define PIN_OUT_MODE   GPIO_MODE_INPUT_OUTPUT
#define PIN_OD_MODE    GPIO_MODE_INPUT_OUTPUT_OD
#endif

/* the pad of GPIO n to its GPIO function: gpio_set_direction() leaves
 * the one it had, which on GPIO12-15 is JTAG after a reset (the pin then
 * reads but does not drive)
 */
void esp_pin_gpio(int n)
{
#if CONFIG_IDF_TARGET_ESP8266
	gpio_config_t c = { .pin_bit_mask = 1UL << n, .mode = GPIO_MODE_INPUT };

	esp_log_level_set("gpio", ESP_LOG_WARN);
	gpio_config(&c);
#else
	esp_rom_gpio_pad_select_gpio(n);
#endif
}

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
		esp_pin_gpio(n);
		gpio_set_direction(n, PIN_OUT_MODE);
		outputs |= 1ULL << n;
	}
	gpio_set_level(n, bas_arg_int() != 0);
}

void esp_pin_forget(int n)
{
	outputs &= ~(1ULL << n);
}

/* PINMODE n, mode: the direction ("IN", "OUT", "OD" for open drain) or
 * the pull resistor ("UP", "DOWN", "FLOAT") of GPIO n
 */
static void x_pinmode(int func)
{
	static const char names[] = "IN\0OUT\0OD\0UP\0DOWN\0FLOAT\0";
	const char *p;
	char m[8];
	long n;
	int i;

	if (func)
		bas_error(2);
	n = bas_arg_int();
	if (n < 0 || n >= 64 || !PIN_OK(n))
		bas_error(5);
	if (!bas_arg_next())
		bas_error(2);
	esp_arg_name(m, sizeof(m));
	for (i = 0, p = names; *p && strcmp(p, m); p += strlen(p) + 1, i++)
		;
	if (!*p)
		bas_error(5);
	if ((i == 1 || i == 2) && !PIN_OUT_OK(n))
		bas_error(5);
	switch (i) {
	case 0:
		gpio_set_direction(n, GPIO_MODE_INPUT);
		outputs &= ~(1ULL << n);
		break;
	case 1:
		esp_pin_gpio(n);
		gpio_set_direction(n, PIN_OUT_MODE);
		outputs |= 1ULL << n;
		break;
	case 2:
		esp_pin_gpio(n);
		gpio_set_direction(n, PIN_OD_MODE);
		outputs |= 1ULL << n;
		break;
	case 3:
		gpio_set_pull_mode(n, GPIO_PULLUP_ONLY);
		break;
	case 4:
		gpio_set_pull_mode(n, GPIO_PULLDOWN_ONLY);
		break;
	default:
		gpio_set_pull_mode(n, GPIO_FLOATING);
	}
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
	{ "PINMODE", x_pinmode },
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

/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF and ESP8266_RTOS_SDK port extensions:
 *
 *   PIN n, v    drives GPIO n to level v (0 or not 0)
 *   PIN(n)      reads GPIO n (also the level of a driven one)
 *   RESET       restarts the board
 */
#include <stdint.h>
#include "driver/gpio.h"
#include "esp_system.h"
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

static const struct bas_ext esp_ext[] = {
	{ "PIN", x_pin },
	{ "RESET", x_reset },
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

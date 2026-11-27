/*
 * ebasic - ESP-IDF port extensions:
 *
 *   PIN n, v    drives GPIO n to level v (0 or not 0)
 *   PIN(n)      reads GPIO n (also the level of a driven one)
 *   RESET       restarts the board
 */
#include <stdint.h>
#include "driver/gpio.h"
#include "esp_system.h"
#include "basic.h"
#include "port_esp32.h"

static uint64_t outputs;	/* pins driven by PIN n, v */

static void x_pin(int func)
{
	long n = bas_arg_int();

	if (!GPIO_IS_VALID_GPIO(n))
		bas_error(5);
	if (func) {
		if (!(outputs >> n & 1))
			gpio_set_direction(n, GPIO_MODE_INPUT);
		bas_ret_int(gpio_get_level(n));
		return;
	}
	if (!bas_arg_next())
		bas_error(2);
	if (!GPIO_IS_VALID_OUTPUT_GPIO(n))
		bas_error(5);
	if (!(outputs >> n & 1)) {
		gpio_reset_pin(n);
		gpio_set_direction(n, GPIO_MODE_INPUT_OUTPUT);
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

static const struct bas_ext esp_ext[] = {
	{ "PIN", x_pin },
	{ "RESET", x_reset },
};

void esp_ext_register(void)
{
	bas_ext_register(esp_ext, sizeof(esp_ext) / sizeof(esp_ext[0]));
}

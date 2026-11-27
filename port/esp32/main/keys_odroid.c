/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF port: the ODROID-GO buttons as keys. The cross is read
 * on two ADC inputs (GPIO34 left/right, GPIO35 up/down), the other
 * buttons on GPIOs, all active low. They are polled by the LCD console
 * every 20 ms; a key pressed gives the bytes a terminal would send, the
 * cross repeating while held.
 */
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "sdkconfig.h"
#include "basic.h"
#include "port_esp32.h"

#if CONFIG_EBASIC_BUTTONS_ODROID_GO

enum { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_SELECT, B_START, B_MENU, B_VOLUME, B_NUM };

/* what each button types */
static const char *const keys[B_NUM] = {
	"\x1b[A", "\x1b[B", "\x1b[D", "\x1b[C",    /* the cross: arrows */
	"\r", " ",                                 /* A: Enter, B: space */
	"\x1b", "\t",                              /* SELECT: Esc, START: Tab */
	"\x03", "\x08",                            /* MENU: break, VOLUME: backspace */
};

static const int8_t pins[B_NUM] = { -1, -1, -1, -1, 32, 33, 27, 39, 13, 0 };

#define REPEAT_DELAY  400   /* ms before the cross repeats */
#define REPEAT_RATE   80    /* ms between repeats */

static adc_oneshot_unit_handle_t adc;
static unsigned held;          /* buttons down and already reported */
static unsigned long since;    /* time of the next repeat */
static const char *out;        /* bytes left to return */

int esp_buttons_init(void)
{
	adc_oneshot_unit_init_cfg_t unit = { .unit_id = ADC_UNIT_1 };
	adc_oneshot_chan_cfg_t chan = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12 };
	int i;

	for (i = 0; i < B_NUM; i++) {
		if (pins[i] >= 0) {
			gpio_set_direction(pins[i], GPIO_MODE_INPUT);
			/* GPIO39 has no pull-up, the board has one */
			if (pins[i] < 34)
				gpio_set_pull_mode(pins[i], GPIO_PULLUP_ONLY);
		}
	}
	if (adc_oneshot_new_unit(&unit, &adc) != ESP_OK ||
	    adc_oneshot_config_channel(adc, ADC_CHANNEL_6, &chan) != ESP_OK ||   /* GPIO34 */
	    adc_oneshot_config_channel(adc, ADC_CHANNEL_7, &chan) != ESP_OK) {   /* GPIO35 */
		adc = NULL;
		return -1;
	}
	return 0;
}

static unsigned read_buttons(void)
{
	unsigned b = 0;
	int i, x = 0, y = 0;

	/* the cross divides the voltage: high for left/up, mid for right/down */
	if (adc && adc_oneshot_read(adc, ADC_CHANNEL_6, &x) == ESP_OK) {
		if (x > 2048 + 1024)
			b |= 1 << B_LEFT;
		else if (x > 1024)
			b |= 1 << B_RIGHT;
	}
	if (adc && adc_oneshot_read(adc, ADC_CHANNEL_7, &y) == ESP_OK) {
		if (y > 2048 + 1024)
			b |= 1 << B_UP;
		else if (y > 1024)
			b |= 1 << B_DOWN;
	}
	for (i = 0; i < B_NUM; i++)
		if (pins[i] >= 0 && !gpio_get_level(pins[i]))
			b |= 1 << i;
	return b;
}

/* the next byte typed with the buttons, <0 if none */
int esp_buttons_key(void)
{
	unsigned b, now;
	int i;

	if (out && *out)
		return (unsigned char)*out++;
	b = read_buttons();
	now = port_ms();
	out = NULL;
	held &= b;	/* released ones */
	for (i = 0; i < B_NUM; i++) {
		if (!(b & 1 << i))
			continue;
		if (!(held & 1 << i)) {
			/* newly pressed, another one is seen at the next poll */
			held |= 1 << i;
			out = keys[i];
			since = now + REPEAT_DELAY;
			break;
		}
		if (i <= B_RIGHT && (int)(now - since) >= 0) {
			out = keys[i];
			since = now + REPEAT_RATE;
			break;
		}
	}
	return out ? (unsigned char)*out++ : -1;
}

#endif

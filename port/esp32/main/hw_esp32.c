/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP32 and ESP8266 hardware statements, over espux's hardware
 * layer (espux_hw.h, shared with esp32shell):
 *
 *   PIN n, v | PIN(n)            drives or reads GPIO n
 *   PINMODE n, mode$             IN, OUT, OD, UP, DOWN, FLOAT
 *   PULSE(pin, level [, ms])     length in us of the next pulse at level
 *   COUNT(pin, ms [, edge$])     edges seen during ms (RISE, FALL, ANY)
 *   DHT(pin [, what$ [, type]])  DHT22 / DHT11: temperature, H humidity
 *   ADC(pin)                     millivolts on an analog pin
 * and on the ESP32 only:
 *   PWM pin, freq [, duty]       square wave, duty in % (0 stops it)
 *   I2C sda, scl [, khz] | OFF   the I2C bus; I2C alone shows it
 *   I2CSCAN                      lists the addresses which answer
 *   I2CWRITE addr, data$         writes bytes
 *   I2CREAD$(addr, n [, data$])  writes data$ (a register) then reads n
 */
#include <string.h>
#include <stdio.h>
#include "sdkconfig.h"
#if !CONFIG_IDF_TARGET_ESP8266
#include "soc/uart_pins.h"
#endif
#include "espux_hw.h"
#include "basic.h"
#include "port_esp32.h"

/* espux's errors as GW-BASIC ones: "Illegal function call", "Device
 * unavailable", "Device Timeout", "Device I/O Error", "Out of memory"
 */
static void hw_check(ux_err_t e)
{
	switch (e) {
	case UX_OK:
		return;
	case UX_EBUSY:
	case UX_ENOTSUP:
		bas_error(68);
	case UX_ETIMEOUT:
		bas_error(24);
	case UX_ENOMEM:
		bas_error(7);
	case UX_EINVAL:
		bas_error(5);
	default:
		bas_error(57);
	}
}

/* a name as a bare word or a string, in any case: its index in names (a
 * list of strings ended by an empty one), or "Illegal function call"
 */
static int name_arg(const char *names)
{
	char buf[8];
	int n = bas_arg_word(buf, sizeof(buf)), i;

	if (!n)
		n = bas_arg_str(buf, sizeof(buf) - 1);
	buf[n] = 0;
	for (i = 0; i < n; i++)
		if (buf[i] >= 'a' && buf[i] <= 'z')
			buf[i] -= 32;
	for (i = 0; *names; names += strlen(names) + 1, i++)
		if (!strcmp(names, buf))
			return i;
	bas_error(5);
}

#define BIT_IF(n) ((n) >= 0 && (n) < 64 ? 1ULL << (n) : 0)

/* the pins of the board's devices, out of PIN's and the others' reach */
void esp_hw_init(void)
{
	uint64_t r = 0;

#if CONFIG_IDF_TARGET_ESP8266
	r |= BIT_IF(1) | BIT_IF(3);     /* the console's UART0 */
#elif CONFIG_EBASIC_CONSOLE_UART && defined(U0TXD_GPIO_NUM)
	r |= BIT_IF(U0TXD_GPIO_NUM) | BIT_IF(U0RXD_GPIO_NUM);
#endif
#if CONFIG_EBASIC_SD_SPI || CONFIG_EBASIC_LCD_ILI9341
	r |= BIT_IF(CONFIG_EBASIC_SPI_MOSI) | BIT_IF(CONFIG_EBASIC_SPI_MISO) |
	     BIT_IF(CONFIG_EBASIC_SPI_SCK);
#endif
#if CONFIG_EBASIC_SD_SPI
	r |= BIT_IF(CONFIG_EBASIC_SD_CS) | BIT_IF(CONFIG_EBASIC_SD_SPI_OTHER_CS);
#endif
#if CONFIG_EBASIC_SD_SDMMC
	r |= BIT_IF(CONFIG_EBASIC_SDMMC_CLK) | BIT_IF(CONFIG_EBASIC_SDMMC_CMD) |
	     BIT_IF(CONFIG_EBASIC_SDMMC_D0);
#if CONFIG_EBASIC_SDMMC_WIDTH == 4
	r |= BIT_IF(CONFIG_EBASIC_SDMMC_D1) | BIT_IF(CONFIG_EBASIC_SDMMC_D2) |
	     BIT_IF(CONFIG_EBASIC_SDMMC_D3);
#endif
#endif
#if CONFIG_EBASIC_LCD_ILI9341
	r |= BIT_IF(CONFIG_EBASIC_LCD_CS) | BIT_IF(CONFIG_EBASIC_LCD_DC) |
	     BIT_IF(CONFIG_EBASIC_LCD_BL);
#endif
#if CONFIG_EBASIC_BUTTONS_ODROID_GO
	/* the buttons, and the joystick on GPIO34 and 35 */
	r |= BIT_IF(0) | BIT_IF(13) | BIT_IF(27) | BIT_IF(32) | BIT_IF(33) |
	     BIT_IF(34) | BIT_IF(35) | BIT_IF(39);
#endif
	ux_hw_init();
	ux_pin_reserve(r);
#if UX_HAVE_PWM && CONFIG_EBASIC_LCD_ILI9341
	/* LEDC timer and channel 0 drive the backlight */
	ux_pwm_reserve_first();
#endif
}

static int hw_break(void *arg)
{
	return bas_break();
}

/* PIN n, v drives GPIO n to level v (0 or not 0); PIN(n) reads it */
void esp_pin_x(int func)
{
	long n = bas_arg_int();

	if (!ux_pin_ok(n))
		bas_error(5);
	if (func) {
		bas_ret_int(ux_pin_read(n));
		return;
	}
	if (!bas_arg_next())
		bas_error(2);
	hw_check(ux_pin_write(n, bas_arg_int() != 0));
}

/* PINMODE n, mode: the direction (IN, OUT, OD for open drain) or the
 * pull resistor (UP, DOWN, FLOAT) of GPIO n
 */
void esp_pinmode_x(int func)
{
	long n;

	if (func)
		bas_error(2);
	n = bas_arg_int();
	if (!bas_arg_next())
		bas_error(2);
	hw_check(ux_pin_mode(n, name_arg("IN\0OUT\0OD\0UP\0DOWN\0FLOAT\0")));
}

/* PULSE(pin, level [, ms]): the length in us of the next pulse at level
 * (one already there is skipped), like Arduino's pulseIn(); 0 if none
 * ended within ms (1000 by default)
 */
void esp_pulse_x(int func)
{
	long pin, lvl, ms = 1000, us;

	if (!func)
		bas_error(2);
	pin = bas_arg_int();
	if (!bas_arg_next())
		bas_error(2);
	lvl = bas_arg_int();
	if (bas_arg_next())
		ms = bas_arg_int();
	hw_check(ux_pulse(pin, lvl, ms, &us, hw_break, NULL));
	bas_ret_int(us);
}

/* COUNT(pin, ms [, edge$]): the edges seen on the pin during ms (the
 * rising ones by default, FALL or ANY)
 */
void esp_count_x(int func)
{
	unsigned long n;
	long pin, ms;
	int edge = UX_RISE;

	if (!func)
		bas_error(2);
	pin = bas_arg_int();
	if (!bas_arg_next())
		bas_error(2);
	ms = bas_arg_int();
	if (bas_arg_next())
		edge = name_arg("RISE\0FALL\0ANY\0");
	hw_check(ux_count(pin, ms, edge, &n, hw_break, NULL));
	bas_ret_int(n);
}

/* DHT(pin [, what$ [, type]]): the temperature in degrees C (T, the
 * default) or the relative humidity in % (H) from a DHT22 (the default)
 * or DHT11 sensor; two readings within 2 s give the same measure
 */
void esp_dht_x(int func)
{
	long pin, type = 22;
	int what = 0, t, h;

	if (!func)
		bas_error(2);
	pin = bas_arg_int();
	if (bas_arg_next()) {
		what = name_arg("T\0H\0");
		if (bas_arg_next())
			type = bas_arg_int();
	}
	hw_check(ux_dht(pin, type, &t, &h));
	bas_ret_num((bas_num)(what ? h : t) / 10);
}

/* ADC(pin): millivolts on an analog pin */
void esp_adc_x(int func)
{
	int mv;

	if (!func)
		bas_error(2);
	hw_check(ux_adc(bas_arg_int(), &mv));
	bas_ret_int(mv);
}

#if UX_HAVE_PWM
/* PWM pin, freq [, duty]: a square wave of freq Hz, high during duty %
 * of the period (50 by default); PWM pin, 0 stops it
 */
void esp_pwm_x(int func)
{
	bas_num d = 50;
	long pin, freq;

	if (func)
		bas_error(2);
	pin = bas_arg_int();
	if (!bas_arg_next())
		bas_error(2);
	freq = bas_arg_int();
	if (bas_arg_next())
		d = bas_arg_num();
	if (freq < 0)
		bas_error(5);
	hw_check(ux_pwm(pin, freq, d));
}
#endif

#if UX_HAVE_I2C
/* I2C sda, scl [, khz]: the bus on these pins, 100 kHz by default;
 * I2C OFF frees them, I2C alone shows the bus
 */
void esp_i2c_x(int func)
{
	char w[4], l[48];
	long sda, scl, khz = 100, hz;
	int s, c;

	if (func)
		bas_error(2);
	if (bas_arg_end()) {
		if (ux_i2c_info(&s, &c, &hz))
			snprintf(l, sizeof(l), "SDA %d, SCL %d, %ld kHz\n", s, c, hz / 1000);
		else
			snprintf(l, sizeof(l), "Off\n");
		bas_print(l, strlen(l));
		return;
	}
	if (bas_arg_word(w, sizeof(w))) {
		if (strcmp(w, "OFF") || !bas_arg_end())
			bas_error(2);
		ux_i2c_close();
		return;
	}
	sda = bas_arg_int();
	if (!bas_arg_next())
		bas_error(2);
	scl = bas_arg_int();
	if (bas_arg_next())
		khz = bas_arg_int();
	if (khz < 1 || khz > 1000)
		bas_error(5);
	hw_check(ux_i2c_open(sda, scl, khz * 1000));
}

/* I2CSCAN: the addresses of the devices which answer, in hex */
void esp_i2cscan_x(int func)
{
	char l[8];
	int a, found = 0;
	ux_err_t e;

	if (func || !bas_arg_end())
		bas_error(2);
	for (a = 0x08; a < 0x78 && !bas_break(); a++) {
		e = ux_i2c_probe(a);
		if (e == UX_OK) {
			snprintf(l, sizeof(l), "%s&H%02X", found++ ? " " : "", a);
			bas_print(l, strlen(l));
		} else if (e != UX_EIO)
			hw_check(e);
	}
	if (found)
		bas_print("\n", 1);
	else
		bas_print("None\n", 5);
}

/* I2CWRITE addr, data$: writes the bytes of data$ */
void esp_i2cwrite_x(int func)
{
	char w[256];
	long addr;
	int n;

	if (func)
		bas_error(2);
	addr = bas_arg_int();
	if (!bas_arg_next())
		bas_error(2);
	n = bas_arg_str(w, sizeof(w));
	if (!n)
		bas_error(5);
	hw_check(ux_i2c_xfer(addr, w, n, NULL, 0));
}

/* I2CREAD$(addr, n [, data$]): writes data$ (usually a register number,
 * CHR$(r)) if given, then reads n bytes (1 to 255)
 */
void esp_i2cread_x(int func)
{
	char w[256], r[256];
	long addr, n;
	int wn = 0;

	if (!func)
		bas_error(2);
	addr = bas_arg_int();
	if (!bas_arg_next())
		bas_error(2);
	n = bas_arg_int();
	if (bas_arg_next())
		wn = bas_arg_str(w, sizeof(w));
	if (n < 1 || n > 255)
		bas_error(5);
	hw_check(ux_i2c_xfer(addr, w, wn, r, n));
	bas_ret_str(r, n);
}
#endif

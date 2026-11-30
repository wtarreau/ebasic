/* SPDX-License-Identifier: MIT */
/*
 * ebasic - hardware statements of the ports over espux (ESP32, ESP8266,
 * Wio Terminal), on its hardware layer (espux_hw.h, shared with
 * esp32shell); the port reserves its own pins (console, backlight...):
 *
 *   PIN n, v | PIN(n)            drives or reads GPIO n
 *   PINMODE n, mode$             IN, OUT, OD, UP, DOWN, FLOAT
 *   PULSE(pin, level [, ms])     length in us of the next pulse at level
 *   COUNT(pin, ms [, edge$])     edges seen during ms (RISE, FALL, ANY)
 *   DHT(pin [, what$ [, type]])  DHT22 / DHT11: temperature, H humidity
 *   ADC(pin)                     millivolts on an analog pin
 *   WS2812 pin, c [, c]...       colours of a chain of LEDs, &HRRGGBB
 *                                each or strings of R, G, B bytes
 * where espux has PWM and I2C (UX_HAVE_PWM, UX_HAVE_I2C):
 *   PWM pin, freq [, duty]       square wave, duty in % (0 stops it)
 *   I2C sda, scl [, khz] | OFF   the I2C bus; I2C alone shows it
 *   I2CSCAN                      lists the addresses which answer
 *   I2CWRITE addr, data$         writes bytes
 *   I2CREAD$(addr, n [, data$])  writes data$ (a register) then reads n
 *   RTC [UPDATE]                 the clock from a DS1307/DS3231, or to it
 */
#include <string.h>
#include <stdio.h>
#include <sys/time.h>
#include "espux_hw.h"
#include "espux_rtc.h"
#include "espux_sys.h"
#include "basic.h"
#include "hw_ux.h"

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
	case UX_ENOENT:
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

static int hw_break(void *arg)
{
	return bas_break();
}

/* PIN n, v drives GPIO n to level v (0 or not 0); PIN(n) reads it */
void hw_pin_x(int func)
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

/* ON PIN in the core: espux's edge latches (interrupts) */
int port_pin_watch(int pin, int edge)
{
	if (!ux_pin_ok(pin))
		return -1;
	return ux_pin_latch(pin, edge == 0 ? UX_FALL : edge == 1 ? UX_RISE : UX_ANY) == UX_OK ? 0 : -1;
}

int port_pin_edge(int pin)
{
	return ux_pin_latched(pin) > 0;
}

void port_pin_unwatch(int pin)
{
	ux_pin_unlatch(pin);
}

/* PINMODE n, mode: the direction (IN, OUT, OD for open drain) or the
 * pull resistor (UP, DOWN, FLOAT) of GPIO n
 */
void hw_pinmode_x(int func)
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
void hw_pulse_x(int func)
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
void hw_count_x(int func)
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
void hw_dht_x(int func)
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
void hw_adc_x(int func)
{
	int mv;

	if (!func)
		bas_error(2);
	hw_check(ux_adc(bas_arg_int(), &mv));
	bas_ret_int(mv);
}

/* WS2812 pin, c [, c]...: the colours of a chain of WS2812 LEDs, the
 * first LED first; each c is a number &HRRGGBB for one LED, or a string
 * of 3 bytes (R, G, B) per LED, e.g. STRING$(30, 0) for 10 off. They
 * are sent in the chain's order, G, R, B.
 */
#define WS_LEDS 300
void hw_ws2812_x(int func)
{
	static uint8_t buf[WS_LEDS * 3];
	char s[256];
	long pin, v;
	int len = 0, n, i;

	if (func)
		bas_error(2);
	pin = bas_arg_int();
	if (!bas_arg_next())
		bas_error(2);
	do {
		n = bas_arg_str_or_int(s, sizeof(s), &v);
		if (n < 0) {
			if (len + 3 > (int)sizeof(buf))
				bas_error(5);
			buf[len++] = v >> 8;
			buf[len++] = v >> 16;
			buf[len++] = v;
			continue;
		}
		if (n % 3 || len + n > (int)sizeof(buf))
			bas_error(5);
		for (i = 0; i < n; i += 3) {
			buf[len++] = s[i + 1];
			buf[len++] = s[i];
			buf[len++] = s[i + 2];
		}
	} while (bas_arg_next());
	hw_check(ux_ws2812(pin, buf, len));
}

#if UX_HAVE_PWM
/* PWM pin, freq [, duty]: a square wave of freq Hz, high during duty %
 * of the period (50 by default); PWM pin, 0 stops it
 */
void hw_pwm_x(int func)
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
void hw_i2c_x(int func)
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

/* RTC: the board's clock set from a DS1307 / DS3231 on the I2C bus, for
 * DATE$ and TIME$ without network; RTC UPDATE: the board's clock (set
 * by the network) written to it. "Device unavailable" when its time
 * was never set or was lost.
 */
void hw_rtc_x(int func)
{
	struct timeval tv = { 0 };
	long long t;

	if (func)
		bas_error(2);
	if (!bas_arg_end()) {
		name_arg("UPDATE\0");
		gettimeofday(&tv, NULL);
		/* never set */
		if (!ux_clock_valid(tv.tv_sec))
			bas_error(5);
		hw_check(ux_rtc_write(NULL, tv.tv_sec));
		return;
	}
	hw_check(ux_rtc_read(NULL, &t));
	tv.tv_sec = t;
	settimeofday(&tv, NULL);
}

/* I2CSCAN: the addresses of the devices which answer, in hex */
void hw_i2cscan_x(int func)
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
void hw_i2cwrite_x(int func)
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
void hw_i2cread_x(int func)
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

// SPDX-License-Identifier: MIT
/*
 * ebasic - Wio Terminal hardware statements, the same as the ESP ports':
 *
 *   PIN n, v | PIN(n)            drives or reads Arduino pin n
 *   PINMODE n, mode$             IN, OUT, OD, UP, DOWN, FLOAT
 *   PULSE(pin, level [, ms])     length in us of the next pulse at level
 *   COUNT(pin, ms [, edge$])     edges seen during ms (RISE, FALL, ANY)
 *   DHT(pin [, what$ [, type]])  DHT22 / DHT11: temperature, H humidity
 *   ADC(pin)                     millivolts on an analog pin
 *   PWM pin, freq [, duty]       square wave, duty in % (0 stops it)
 *   I2C sda, scl [, khz] | OFF   the I2C bus; I2C alone shows it
 *   I2CSCAN                      lists the addresses which answer
 *   I2CWRITE addr, data$         writes bytes
 *   I2CREAD$(addr, n [, data$])  writes data$ (a register) then reads n
 *
 * Pin numbers are the Arduino ones: 0-8 for the header's and Grove's
 * D0-D8 (A0-A8 too), 12 the buzzer, and the board's own above.
 */
#include <Arduino.h>
#include <Wire.h>
#include "wiring_private.h"

extern "C" {
#include "basic.h"
}

/* ---- pins ---- */

static uint8_t outputs[(PINS_COUNT + 7) / 8];  /* driven by PIN or PINMODE */
static uint8_t opendrain[(PINS_COUNT + 7) / 8];

#define BIT(a, n)    ((a)[(n) >> 3] >> ((n) & 7) & 1)
#define SET(a, n)    ((a)[(n) >> 3] |= 1 << ((n) & 7))
#define CLR(a, n)    ((a)[(n) >> 3] &= ~(1 << ((n) & 7)))

#define PIN_GROUP(n) (PORT->Group[g_APinDescription[n].ulPort])
#define PIN_MASK(n)  (1UL << g_APinDescription[n].ulPin)

static void pwm_release(int pin);

static int pin_arg(void)
{
	long n = bas_arg_int();

	if (n < 0 || n >= (long)PINS_COUNT || g_APinDescription[n].ulPinType == PIO_NOT_A_PIN)
		bas_error(5);
	return n;
}

/* a name as a bare word or a string, in capitals; its length */
static int name_arg(char *buf, int size)
{
	int n = bas_arg_word(buf, size), i;

	if (!n)
		n = bas_arg_str(buf, size - 1);
	buf[n] = 0;
	for (i = 0; i < n; i++)
		if (buf[i] >= 'a' && buf[i] <= 'z')
			buf[i] -= 32;
	return n;
}

/* the pin goes back to a plain GPIO, no longer driven by PIN */
static void pin_forget(int n)
{
	CLR(outputs, n);
	CLR(opendrain, n);
}

/* open drain, which the SAMD51 does not have: low is driven, high is
 * the output turned off (an external pull-up then raises the line)
 */
static void od_set(int n, int v)
{
	PIN_GROUP(n).OUTCLR.reg = PIN_MASK(n);
	if (v)
		PIN_GROUP(n).DIRCLR.reg = PIN_MASK(n);
	else
		PIN_GROUP(n).DIRSET.reg = PIN_MASK(n);
}

/* PIN n, v drives pin n to v; PIN(n) reads it, also a driven one */
void wio_pin_x(int func)
{
	int n = pin_arg();

	if (func) {
		if (!BIT(outputs, n))
			pinMode(n, INPUT);
		bas_ret_int(digitalRead(n) == HIGH);
		return;
	}
	if (!bas_arg_next())
		bas_error(2);
	if (!BIT(outputs, n)) {
		pwm_release(n);
		pinMode(n, OUTPUT);
		SET(outputs, n);
	}
	if (BIT(opendrain, n))
		od_set(n, bas_arg_int() != 0);
	else
		digitalWrite(n, bas_arg_int() ? HIGH : LOW);
}

/* PINMODE n, mode: IN, OUT, OD (open drain), or an input with its pull
 * resistor UP, DOWN or FLOAT
 */
void wio_pinmode_x(int func)
{
	char m[8];
	int n;

	if (func)
		bas_error(2);
	n = pin_arg();
	if (!bas_arg_next())
		bas_error(2);
	name_arg(m, sizeof(m));
	if (strcmp(m, "IN") && strcmp(m, "OUT") && strcmp(m, "OD") && strcmp(m, "UP") &&
	    strcmp(m, "DOWN") && strcmp(m, "FLOAT"))
		bas_error(5);
	pwm_release(n);
	pin_forget(n);
	if (!strcmp(m, "OUT")) {
		pinMode(n, OUTPUT);
		SET(outputs, n);
	} else if (!strcmp(m, "OD")) {
		pinMode(n, INPUT);	/* the input buffer stays on */
		od_set(n, 1);
		SET(outputs, n);
		SET(opendrain, n);
	} else if (!strcmp(m, "UP"))
		pinMode(n, INPUT_PULLUP);
	else if (!strcmp(m, "DOWN"))
		pinMode(n, INPUT_PULLDOWN);
	else
		pinMode(n, INPUT);
}

/* ---- PULSE and COUNT, by interrupts ---- */

static volatile struct {
	int pin, level, phase;  /* 0: in a pulse already, 1: before, 2: in it, 3: done */
	unsigned long t0, t1, count;
} irq;

static void pulse_isr(void)
{
	unsigned long now = micros();

	if (digitalRead(irq.pin) == irq.level) {
		if (irq.phase == 1) {
			irq.t0 = now;
			irq.phase = 2;
		}
	} else if (irq.phase == 2) {
		irq.t1 = now;
		irq.phase = 3;
	} else if (irq.phase == 0)
		irq.phase = 1;
}

static void count_isr(void)
{
	irq.count++;
}

/* the pin's interrupt on <mode>, or "Illegal function call" */
static void irq_attach(int pin, void (*fn)(void), int mode)
{
	if (g_APinDescription[pin].ulExtInt == NOT_AN_INTERRUPT)
		bas_error(5);
	irq.pin = pin;
	/* readable by the handler, whatever its pull resistor */
	PIN_GROUP(pin).PINCFG[g_APinDescription[pin].ulPin].bit.INEN = 1;
	attachInterrupt(pin, fn, mode);
}

static void irq_detach(int pin)
{
	detachInterrupt(pin);
	/* back to a GPIO, keeping its pull resistor */
	PIN_GROUP(pin).PINCFG[g_APinDescription[pin].ulPin].bit.PMUXEN = 0;
}

/* PULSE(pin, level [, ms]): the length in us of the next pulse at level
 * (one already there is skipped); 0 if none ended within ms (1000)
 */
void wio_pulse_x(int func)
{
	unsigned long start;
	long lvl, ms = 1000, r = 0;
	int pin;

	if (!func)
		bas_error(2);
	pin = pin_arg();
	if (!bas_arg_next())
		bas_error(2);
	lvl = bas_arg_int();
	if (bas_arg_next())
		ms = bas_arg_int();
	if ((lvl != 0 && lvl != 1) || ms < 1)
		bas_error(5);
	irq.level = lvl;
	irq.phase = 1;
	irq_attach(pin, pulse_isr, CHANGE);
	noInterrupts();
	if (digitalRead(pin) == lvl)
		irq.phase = 0;
	interrupts();
	start = millis();
	while (millis() - start < (unsigned long)ms && irq.phase != 3 && !bas_break())
		delay(1);
	irq_detach(pin);
	if (irq.phase == 3)
		r = irq.t1 - irq.t0;
	bas_ret_int(r);
}

/* COUNT(pin, ms [, edge$]): the edges seen during ms, the rising ones
 * by default, FALL or ANY (up to some 100 kHz)
 */
void wio_count_x(int func)
{
	unsigned long start;
	char e[8];
	long ms;
	int pin, mode = RISING;

	if (!func)
		bas_error(2);
	pin = pin_arg();
	if (!bas_arg_next())
		bas_error(2);
	ms = bas_arg_int();
	if (bas_arg_next()) {
		name_arg(e, sizeof(e));
		mode = !strcmp(e, "RISE") ? RISING : !strcmp(e, "FALL") ? FALLING :
		       !strcmp(e, "ANY") ? CHANGE : -1;
	}
	if (ms < 1 || ms > 3600000 || mode < 0)
		bas_error(5);
	irq.count = 0;
	irq_attach(pin, count_isr, mode);
	start = millis();
	while (millis() - start < (unsigned long)ms && !bas_break())
		delay(1);
	irq_detach(pin);
	bas_ret_int(irq.count);
}

/* ---- DHT11 / DHT22 (AM2302) ---- */

#define CYC_US (F_CPU / 1000000)

/* how long the pin stays at level, in us, timed by the cycle counter;
 * -1 beyond max
 */
static int dht_level(volatile uint32_t *in, uint32_t mask, int level, int max)
{
	uint32_t t0 = DWT->CYCCNT, d;

	while (!!(*in & mask) == level) {
		d = DWT->CYCCNT - t0;
		if (d > (uint32_t)max * CYC_US)
			return -1;
	}
	return (DWT->CYCCNT - t0) / CYC_US;
}

static struct {
	int pin, type, t, h, used;
	unsigned long ms;
} dht_last = { -1, 0, 0, 0, 0, 0 };

static void dht_read(int pin, int type)
{
	volatile uint32_t *in = &PIN_GROUP(pin).IN.reg;
	uint32_t mask = PIN_MASK(pin);
	unsigned char b[5] = { 0 };
	int i, h, err = 0;

	if (dht_last.pin == pin && dht_last.type == type && millis() - dht_last.ms < 2000)
		return;
	while (dht_last.used && millis() - dht_last.ms < 2000)
		delay(10);
	pwm_release(pin);
	pin_forget(pin);
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
	pinMode(pin, INPUT_PULLUP);
	/* the start signal: low for 20 ms (DHT11) or 1.1 ms (DHT22) */
	PIN_GROUP(pin).OUTCLR.reg = mask;
	PIN_GROUP(pin).DIRSET.reg = mask;
	if (type == 11)
		delay(20);
	else
		delayMicroseconds(1100);
	noInterrupts();
	/* released: the pull-up (OUT at 1 with the output off) raises it */
	PIN_GROUP(pin).DIRCLR.reg = mask;
	PIN_GROUP(pin).OUTSET.reg = mask;
	if (dht_level(in, mask, 1, 100) < 0 || dht_level(in, mask, 0, 120) < 0 ||
	    dht_level(in, mask, 1, 120) < 0)
		err = 1;
	for (i = 0; i < 40 && !err; i++) {
		if (dht_level(in, mask, 0, 100) < 0 || (h = dht_level(in, mask, 1, 120)) < 0)
			err = 2;
		else if (h > 45)
			b[i / 8] |= 0x80 >> (i % 8);
	}
	interrupts();
	dht_last.ms = millis();
	dht_last.used = 1;
	dht_last.pin = -1;
	if (err == 1)
		bas_error(24);
	if (err || ((b[0] + b[1] + b[2] + b[3]) & 0xff) != b[4])
		bas_error(57);
	if (type == 11) {
		dht_last.h = b[0] * 10 + b[1] % 10;
		dht_last.t = (b[2] & 0x7f) * 10 + b[3] % 10;
		if (b[3] & 0x80)
			dht_last.t = -dht_last.t;
	} else {
		dht_last.h = b[0] << 8 | b[1];
		dht_last.t = (b[2] & 0x7f) << 8 | b[3];
		if (b[2] & 0x80)
			dht_last.t = -dht_last.t;
	}
	dht_last.pin = pin;
	dht_last.type = type;
}

/* DHT(pin [, what$ [, type]]): temperature in degrees C (T) or relative
 * humidity in % (H) from a DHT22 (the default) or DHT11
 */
void wio_dht_x(int func)
{
	char what[4] = "T";
	long type = 22;
	int pin;

	if (!func)
		bas_error(2);
	pin = pin_arg();
	if (bas_arg_next()) {
		name_arg(what, sizeof(what));
		if (bas_arg_next())
			type = bas_arg_int();
	}
	if ((strcmp(what, "T") && strcmp(what, "H")) || (type != 11 && type != 22))
		bas_error(5);
	dht_read(pin, type);
	bas_ret_num((bas_num)(*what == 'T' ? dht_last.t : dht_last.h) / 10);
}

/* ---- ADC ---- */

/* ADC(pin): millivolts on an analog pin, 0 to 3300 */
void wio_adc_x(int func)
{
	static int ready;
	int pin;

	if (!func)
		bas_error(2);
	pin = pin_arg();
	if (g_APinDescription[pin].ulADCChannelNumber == No_ADC_Channel)
		bas_error(5);
	if (!ready) {
		analogReadResolution(12);
		ready = 1;
	}
	pwm_release(pin);
	pin_forget(pin);
	bas_ret_int(analogRead(pin) * 3300L / 4095);
}

/* ---- PWM, on the timers of the pins (TC or TCC) ---- */

#define PWM_TIMERS (TCC_INST_NUM + TC_INST_NUM)

static struct {
	unsigned long freq;
	uint32_t top;           /* the period in timer counts, minus 1 */
	uint8_t users, mode;    /* 0: TCC, 1: TC 8 bits, 2: TC 16 bits (MPWM) */
} pwm_tim[PWM_TIMERS];
static uint8_t pwm_pins[(PINS_COUNT + 7) / 8];

static const uint8_t tcc_cc[] = { 6, 4, 3, 2, 2 };	/* compare channels */

/* the prescaler (as a shift) and top for freq with tops up to max;
 * -1 if too slow
 */
static int pwm_div(unsigned long freq, uint32_t max, uint32_t *top)
{
	static const uint8_t shift[] = { 0, 1, 2, 3, 4, 6, 8, 10 };
	unsigned i;

	for (i = 0; i < sizeof(shift); i++) {
		uint32_t t = (F_CPU >> shift[i]) / freq;

		if (t >= 2 && t - 1 <= max) {
			*top = t - 1;
			return i;
		}
	}
	return -1;
}

static void pwm_release(int pin)
{
	uint32_t ch;
	int t;

	if (!BIT(pwm_pins, pin))
		return;
	CLR(pwm_pins, pin);
	ch = g_APinDescription[pin].ulPWMChannel;
	t = GetTCNumber(ch);
	if (!--pwm_tim[t].users) {
		if (t < TCC_INST_NUM) {
			Tcc *tcc = (Tcc *)GetTC(ch);

			tcc->CTRLA.bit.ENABLE = 0;
			while (tcc->SYNCBUSY.bit.ENABLE)
				;
		} else {
			Tc *tc = (Tc *)GetTC(ch);

			tc->COUNT8.CTRLA.bit.ENABLE = 0;
			while (tc->COUNT8.SYNCBUSY.bit.ENABLE)
				;
		}
	}
	pinMode(pin, INPUT);
}

/* PWM pin, freq [, duty]: a square wave of freq Hz, high during duty %
 * of the period (50 by default); PWM pin, 0 stops it. Pins sharing a
 * timer (D0 and D1, D2 and D8) share their frequency.
 */
void wio_pwm_x(int func)
{
	const PinDescription *pd;
	bas_num d = 50;
	uint32_t ch, top, duty;
	long freq;
	int pin, t, c, div;

	if (func)
		bas_error(2);
	pin = pin_arg();
	if (!bas_arg_next())
		bas_error(2);
	freq = bas_arg_int();
	if (bas_arg_next())
		d = bas_arg_num();
	if (freq < 0 || freq > 1000000 || d < 0 || d > 100)
		bas_error(5);
	pd = &g_APinDescription[pin];
	if (!(pd->ulPinAttribute & (PIN_ATTR_PWM_E | PIN_ATTR_PWM_F | PIN_ATTR_PWM_G)) ||
	    pd->ulPWMChannel == NOT_ON_PWM)
		bas_error(5);
	pwm_release(pin);
	pin_forget(pin);
	if (!freq)
		return;
	ch = pd->ulPWMChannel;
	t = GetTCNumber(ch);
	c = GetTCChannelNumber(ch);
	if (pwm_tim[t].users) {
		/* the timer runs already for another pin: same frequency, and
		 * a 16-bit TC gives its channel 0 to the period
		 */
		if (pwm_tim[t].freq != (unsigned long)freq || (pwm_tim[t].mode == 2 && c == 0))
			bas_error(68);
		top = pwm_tim[t].top;
	} else {
		div = -1;
		if (t < TCC_INST_NUM) {
			div = pwm_div(freq, 0xffff, &top);
			pwm_tim[t].mode = 0;
		} else if (c == 1 && (div = pwm_div(freq, 0xffff, &top)) >= 0)
			pwm_tim[t].mode = 2;    /* 16 bits, CC0 holds the period */
		else {
			div = pwm_div(freq, 0xff, &top);
			pwm_tim[t].mode = 1;
		}
		if (div < 0)
			bas_error(5);   /* too slow for this pin */
		GCLK->PCHCTRL[GCLK_CLKCTRL_IDs[t]].reg = GCLK_PCHCTRL_GEN_GCLK0 | GCLK_PCHCTRL_CHEN;
		while (!(GCLK->PCHCTRL[GCLK_CLKCTRL_IDs[t]].reg & GCLK_PCHCTRL_CHEN))
			;
		if (t < TCC_INST_NUM) {
			Tcc *tcc = (Tcc *)GetTC(ch);

			tcc->CTRLA.bit.SWRST = 1;
			while (tcc->SYNCBUSY.bit.SWRST)
				;
			tcc->CTRLA.reg = TCC_CTRLA_PRESCALER(div) | TCC_CTRLA_PRESCSYNC_GCLK;
			tcc->WAVE.reg = TCC_WAVE_WAVEGEN_NPWM;
			while (tcc->SYNCBUSY.bit.WAVE)
				;
			tcc->PER.reg = top;
			while (tcc->SYNCBUSY.bit.PER)
				;
		} else {
			Tc *tc = (Tc *)GetTC(ch);

			tc->COUNT8.CTRLA.bit.SWRST = 1;
			while (tc->COUNT8.SYNCBUSY.bit.SWRST)
				;
			if (pwm_tim[t].mode == 1) {
				tc->COUNT8.CTRLA.reg = TC_CTRLA_MODE_COUNT8 | TC_CTRLA_PRESCALER(div);
				tc->COUNT8.WAVE.reg = TC_WAVE_WAVEGEN_NPWM;
				tc->COUNT8.PER.reg = top;
				while (tc->COUNT8.SYNCBUSY.bit.PER)
					;
			} else {
				tc->COUNT16.CTRLA.reg = TC_CTRLA_MODE_COUNT16 | TC_CTRLA_PRESCALER(div);
				tc->COUNT16.WAVE.reg = TC_WAVE_WAVEGEN_MPWM;
				tc->COUNT16.CC[0].reg = top;
				while (tc->COUNT16.SYNCBUSY.bit.CC0)
					;
			}
		}
		pwm_tim[t].freq = freq;
		pwm_tim[t].top = top;
	}
	duty = (uint32_t)(d * (top + 1) / 100 + 0.5f);
	if (t < TCC_INST_NUM) {
		Tcc *tcc = (Tcc *)GetTC(ch);

		tcc->CC[c % tcc_cc[t]].reg = duty;
		while (tcc->SYNCBUSY.reg & (TCC_SYNCBUSY_CC0 << (c % tcc_cc[t])))
			;
		tcc->CTRLA.bit.ENABLE = 1;
		while (tcc->SYNCBUSY.bit.ENABLE)
			;
	} else {
		Tc *tc = (Tc *)GetTC(ch);

		if (pwm_tim[t].mode == 1) {
			tc->COUNT8.CC[c].reg = duty > 0xff ? 0xff : duty;
			while (tc->COUNT8.SYNCBUSY.reg & (TC_SYNCBUSY_CC0 << c))
				;
		} else {
			tc->COUNT16.CC[1].reg = duty;
			while (tc->COUNT16.SYNCBUSY.bit.CC1)
				;
		}
		tc->COUNT8.CTRLA.bit.ENABLE = 1;
		while (tc->COUNT8.SYNCBUSY.bit.ENABLE)
			;
	}
	if (pd->ulPinAttribute & PIN_ATTR_PWM_E)
		pinPeripheral(pin, PIO_TIMER);
	else if (pd->ulPinAttribute & PIN_ATTR_PWM_F)
		pinPeripheral(pin, PIO_TIMER_ALT);
	else
		pinPeripheral(pin, PIO_TCC_PDEC);
	pwm_tim[t].users++;
	SET(pwm_pins, pin);
}

/* ---- I2C ---- */

static TwoWire *i2c_bus;
static int i2c_khz;

/* I2C sda, scl [, khz]: the bus on 46, 45 (the left Grove port and the
 * header's BCM2, BCM3, as Wire) or 78, 77 (the accelerometer's, also on
 * the header's BCM0, BCM1, as Wire1); I2C OFF; I2C alone shows it
 */
void wio_i2c_x(int func)
{
	char w[4], l[48];
	long khz = 100;
	int sda, scl;
	TwoWire *bus;

	if (func)
		bas_error(2);
	if (bas_arg_end()) {
		if (i2c_bus)
			snprintf(l, sizeof(l), "SDA %d, SCL %d, %d kHz\n",
			         i2c_bus == &Wire ? PIN_WIRE_SDA : PIN_WIRE1_SDA,
			         i2c_bus == &Wire ? PIN_WIRE_SCL : PIN_WIRE1_SCL, i2c_khz);
		else
			snprintf(l, sizeof(l), "Off\n");
		bas_print(l, strlen(l));
		return;
	}
	if (bas_arg_word(w, sizeof(w))) {
		if (strcmp(w, "OFF") || !bas_arg_end())
			bas_error(2);
		if (i2c_bus)
			i2c_bus->end();
		i2c_bus = NULL;
		return;
	}
	sda = pin_arg();
	if (!bas_arg_next())
		bas_error(2);
	scl = pin_arg();
	if (bas_arg_next())
		khz = bas_arg_int();
	if (sda == PIN_WIRE_SDA && scl == PIN_WIRE_SCL)
		bus = &Wire;
	else if (sda == PIN_WIRE1_SDA && scl == PIN_WIRE1_SCL)
		bus = &Wire1;
	else
		bas_error(5);
	if (khz < 1 || khz > 1000)
		bas_error(5);
	if (i2c_bus)
		i2c_bus->end();
	pwm_release(sda);
	pwm_release(scl);
	pin_forget(sda);
	pin_forget(scl);
	i2c_bus = bus;
	i2c_bus->begin();
	i2c_bus->setClock(khz * 1000);
	i2c_khz = khz;
}

static int i2c_addr(void)
{
	long a = bas_arg_int();

	if (a < 0 || a > 0x7f)
		bas_error(5);
	if (!i2c_bus)
		bas_error(68);
	return a;
}

void wio_i2cscan_x(int func)
{
	char l[8];
	int a, found = 0;

	if (func || !bas_arg_end())
		bas_error(2);
	if (!i2c_bus)
		bas_error(68);
	for (a = 0x08; a < 0x78 && !bas_break(); a++) {
		i2c_bus->beginTransmission(a);
		if (i2c_bus->endTransmission() == 0) {
			snprintf(l, sizeof(l), "%s&H%02X", found++ ? " " : "", a);
			bas_print(l, strlen(l));
		}
	}
	if (found)
		bas_print("\n", 1);
	else
		bas_print("None\n", 5);
}

void wio_i2cwrite_x(int func)
{
	char w[256];
	int addr, n;

	if (func)
		bas_error(2);
	addr = i2c_addr();
	if (!bas_arg_next())
		bas_error(2);
	n = bas_arg_str(w, sizeof(w));
	i2c_bus->beginTransmission(addr);
	i2c_bus->write((const uint8_t *)w, n);
	if (i2c_bus->endTransmission() != 0)
		bas_error(57);
}

void wio_i2cread_x(int func)
{
	char w[256], r[256];
	long n;
	int addr, wn = 0, i;

	if (!func)
		bas_error(2);
	addr = i2c_addr();
	if (!bas_arg_next())
		bas_error(2);
	n = bas_arg_int();
	if (bas_arg_next())
		wn = bas_arg_str(w, sizeof(w));
	if (n < 1 || n > 255)
		bas_error(5);
	if (wn) {
		/* the register, then a repeated start */
		i2c_bus->beginTransmission(addr);
		i2c_bus->write((const uint8_t *)w, wn);
		if (i2c_bus->endTransmission(false) != 0)
			bas_error(57);
	}
	if (i2c_bus->requestFrom(addr, (size_t)n) != n)
		bas_error(57);
	for (i = 0; i < n; i++)
		r[i] = i2c_bus->read();
	bas_ret_str(r, n);
}

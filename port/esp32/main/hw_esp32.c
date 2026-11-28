/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP32 and ESP8266 hardware statements, as esp32shell's:
 *
 *   PULSE(pin, level [, ms])     length in us of the next pulse at level
 *   COUNT(pin, ms [, edge$])     edges seen during ms ("RISE", "FALL", "ANY")
 *   DHT(pin [, what$ [, type]])  DHT22 / DHT11: temperature, "H" humidity
 *   ADC(pin)                     millivolts on an analog pin
 * and on the ESP32 only:
 *   PWM pin, freq [, duty]       square wave, duty in % (0 stops it)
 *   I2C sda, scl [, khz] | OFF   the I2C bus; I2C alone shows it
 *   I2CSCAN                      lists the addresses which answer
 *   I2CWRITE addr, data$         writes bytes
 *   I2CREAD$(addr, n [, data$])  writes data$ (a register) then reads n
 *
 * Errors: 5 for a bad pin or value, 24 "Device Timeout" when a DHT does
 * not answer, 57 "Device I/O Error" when a device misbehaves, 68 "Device
 * unavailable" when the bus is not set up or the peripheral is busy.
 */
#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#if CONFIG_IDF_TARGET_ESP8266
#include "rom/ets_sys.h"
#include "driver/adc.h"
#else
#include "esp_rom_sys.h"
#include "soc/soc_caps.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"
#endif
#if SOC_PCNT_SUPPORTED
#include "driver/pulse_cnt.h"
#endif
#include "basic.h"
#include "bas_port.h"
#include "port_esp32.h"

/* a pin number argument: "Illegal function call" if invalid */
static int pin_arg(void)
{
	long n = bas_arg_int();

#if CONFIG_IDF_TARGET_ESP8266
	/* GPIO6-11 are the flash */
	if (n < 0 || n >= GPIO_NUM_MAX || !GPIO_IS_VALID_GPIO(n) || (n >= 6 && n <= 11))
#else
	/* GPIO_IS_VALID_GPIO() shifts by n, undefined past 63 */
	if (n < 0 || n >= GPIO_NUM_MAX || !GPIO_IS_VALID_GPIO(n))
#endif
		bas_error(5);
	return n;
}

/* a name as a bare word or a string, in capitals; its length */
int esp_arg_name(char *buf, int size)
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

static int isr_ready;	/* the GPIO interrupt service is installed */

/* the GPIO interrupt service, once; 0 if ready */
static int isr_service(void)
{
	int e;

	if (!isr_ready) {
		e = gpio_install_isr_service(0);
		isr_ready = e == ESP_OK || e == ESP_ERR_INVALID_STATE;
	}
	return isr_ready ? 0 : -1;
}

/* ---- PULSE ---- */

struct gpulse {
	SemaphoreHandle_t sem;
	int pin, level;
	volatile int phase;     /* 0: in a pulse already, 1: before, 2: in it, 3: done */
	volatile int64_t t0, t1;
};

static void IRAM_ATTR pulse_isr(void *arg)
{
	struct gpulse *p = arg;
	int64_t now = esp_timer_get_time();
	BaseType_t woken = pdFALSE;

	if (gpio_get_level(p->pin) == p->level) {
		if (p->phase == 1) {
			p->t0 = now;
			p->phase = 2;
		}
	} else if (p->phase == 2) {
		p->t1 = now;
		p->phase = 3;
		xSemaphoreGiveFromISR(p->sem, &woken);
	} else if (p->phase == 0)
		p->phase = 1;
	if (woken)
		portYIELD_FROM_ISR();
}

/* PULSE(pin, level [, ms]): the length in us of the next pulse at level
 * (one already there is skipped), timed by interrupts, like Arduino's
 * pulseIn(); 0 if none ended within ms (1000 by default)
 */
void esp_pulse_x(int func)
{
	struct gpulse p = { 0 };
	unsigned long start;
	long lvl, ms = 1000, r = 0;

	if (!func)
		bas_error(2);
	p.pin = pin_arg();
	if (!bas_arg_next())
		bas_error(2);
	lvl = bas_arg_int();
	if (bas_arg_next())
		ms = bas_arg_int();
	if ((lvl != 0 && lvl != 1) || ms < 1)
		bas_error(5);
	p.level = lvl;
	p.sem = xSemaphoreCreateBinary();
	if (!p.sem)
		bas_error(7);
	p.phase = gpio_get_level(p.pin) == p.level ? 0 : 1;
	if (isr_service() || gpio_set_intr_type(p.pin, GPIO_INTR_ANYEDGE) != ESP_OK ||
	    gpio_isr_handler_add(p.pin, pulse_isr, &p) != ESP_OK) {
		vSemaphoreDelete(p.sem);
		bas_error(68);
	}
#if !CONFIG_IDF_TARGET_ESP8266
	gpio_intr_enable(p.pin);
#endif
	start = port_ms();
	while (port_ms() - start < (unsigned long)ms && !bas_break()) {
		if (xSemaphoreTake(p.sem, pdMS_TO_TICKS(50)) == pdTRUE) {
			r = p.t1 - p.t0;
			break;
		}
	}
	gpio_isr_handler_remove(p.pin);
	gpio_set_intr_type(p.pin, GPIO_INTR_DISABLE);
	vSemaphoreDelete(p.sem);
	bas_ret_int(r);
}

/* ---- COUNT ---- */

#if !SOC_PCNT_SUPPORTED
static void IRAM_ATTR count_isr(void *arg)
{
	++*(volatile unsigned long *)arg;
}
#endif

/* waits ms milliseconds, ^C stopping */
static void count_wait(long ms)
{
	unsigned long start = port_ms(), left;

	while ((left = ms - (port_ms() - start)) <= (unsigned long)ms && left && !bas_break())
		port_sleep_ms(left < 50 ? left : 50);
}

/* COUNT(pin, ms [, edge$]): the edges seen on the pin during ms (the
 * rising ones by default, "FALL" or "ANY"): the frequency is the count
 * times 1000 / ms. The pulse counter does it where the chip has one
 * (MHz), interrupts otherwise (up to some 10 kHz).
 */
void esp_count_x(int func)
{
	volatile unsigned long n = 0;
	char e[8];
	int pin, edge = 0;
	long ms;

	if (!func)
		bas_error(2);
	pin = pin_arg();
	if (!bas_arg_next())
		bas_error(2);
	ms = bas_arg_int();
	if (bas_arg_next()) {
		esp_arg_name(e, sizeof(e));
		edge = !strcmp(e, "RISE") ? 0 : !strcmp(e, "FALL") ? 1 : !strcmp(e, "ANY") ? 2 : -1;
	}
	if (ms < 1 || ms > 3600000 || edge < 0)
		bas_error(5);
#if SOC_PCNT_SUPPORTED
	{
		pcnt_unit_config_t uc = {
			.low_limit = -1, .high_limit = 32767, .flags.accum_count = 1,
		};
		pcnt_chan_config_t cc = { .edge_gpio_num = pin, .level_gpio_num = -1 };
		pcnt_unit_handle_t u = NULL;
		pcnt_channel_handle_t ch = NULL;
		int v;

		if (pcnt_new_unit(&uc, &u) != ESP_OK ||
		    pcnt_new_channel(u, &cc, &ch) != ESP_OK ||
		    pcnt_channel_set_edge_action(ch,
		        edge != 1 ? PCNT_CHANNEL_EDGE_ACTION_INCREASE : PCNT_CHANNEL_EDGE_ACTION_HOLD,
		        edge != 0 ? PCNT_CHANNEL_EDGE_ACTION_INCREASE : PCNT_CHANNEL_EDGE_ACTION_HOLD) != ESP_OK ||
		    pcnt_unit_add_watch_point(u, 32767) != ESP_OK ||
		    pcnt_unit_enable(u) != ESP_OK || pcnt_unit_clear_count(u) != ESP_OK) {
			if (ch)
				pcnt_del_channel(ch);
			if (u)
				pcnt_del_unit(u);
			bas_error(68);
		}
		pcnt_unit_start(u);
		count_wait(ms);
		pcnt_unit_stop(u);
		pcnt_unit_get_count(u, &v);
		n = v;
		pcnt_unit_disable(u);
		pcnt_del_channel(ch);
		pcnt_del_unit(u);
	}
#else
	if (isr_service() ||
	    gpio_set_intr_type(pin, edge == 0 ? GPIO_INTR_POSEDGE : edge == 1 ? GPIO_INTR_NEGEDGE :
	                            GPIO_INTR_ANYEDGE) != ESP_OK ||
	    gpio_isr_handler_add(pin, count_isr, (void *)&n) != ESP_OK)
		bas_error(68);
#if !CONFIG_IDF_TARGET_ESP8266
	gpio_intr_enable(pin);
#endif
	count_wait(ms);
	gpio_isr_handler_remove(pin);
	gpio_set_intr_type(pin, GPIO_INTR_DISABLE);
#endif
	bas_ret_int(n);
}

/* ---- DHT11 / DHT22 (AM2302) temperature and humidity sensors ---- */

#if CONFIG_IDF_TARGET_ESP8266
#define DHT_ENTER() portENTER_CRITICAL()
#define DHT_EXIT()  portEXIT_CRITICAL()
#define dht_delay_us(us) os_delay_us(us)
#else
static portMUX_TYPE dht_mux = portMUX_INITIALIZER_UNLOCKED;
#define DHT_ENTER() portENTER_CRITICAL(&dht_mux)
#define DHT_EXIT()  portEXIT_CRITICAL(&dht_mux)
#define dht_delay_us(us) esp_rom_delay_us(us)
#endif

/* how long the pin stays at level, in us; -1 beyond max */
static int dht_level(int pin, int level, int max)
{
	int64_t t0 = esp_timer_get_time();
	int d;

	while (gpio_get_level(pin) == level) {
		d = esp_timer_get_time() - t0;
		if (d > max)
			return -1;
	}
	return esp_timer_get_time() - t0;
}

/* the last reading, given again within 2 s: the sensor needs them apart,
 * and DHT(p) then DHT(p, "H") read both values of one measure
 */
static struct {
	int pin, type, t, h, used;
	unsigned long ms;
} dht_last = { .pin = -1 };

/* reads the sensor into dht_last, or raises an error */
static void dht_read(int pin, int type)
{
	unsigned char b[5] = { 0 };
	int i, h, err = 0;

	if (dht_last.pin == pin && dht_last.type == type && port_ms() - dht_last.ms < 2000)
		return;
	/* a value taken more than 2 s apart from the previous one */
	while (dht_last.used && port_ms() - dht_last.ms < 2000)
		port_sleep_ms(50);
	esp_pin_forget(pin);
	esp_pin_gpio(pin);
	gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY);
#if CONFIG_IDF_TARGET_ESP8266
	/* its pins are always readable */
	gpio_set_direction(pin, GPIO_MODE_OUTPUT_OD);
#else
	gpio_set_direction(pin, GPIO_MODE_INPUT_OUTPUT_OD);
#endif
	/* the start signal: low for 20 ms (DHT11) or 1.1 ms (DHT22) */
	gpio_set_level(pin, 0);
	if (type == 11)
		vTaskDelay(pdMS_TO_TICKS(20));
	else
		dht_delay_us(1100);
	/* the answer takes about 4 ms, timed with interrupts off */
	DHT_ENTER();
	gpio_set_level(pin, 1);
	/* the sensor pulls low after 20-40 us, for 80 us, then high for 80 */
	if (dht_level(pin, 1, 100) < 0 || dht_level(pin, 0, 120) < 0 || dht_level(pin, 1, 120) < 0)
		err = 1;
	/* 40 bits: low for 50 us, then high for 26-28 us (0) or 70 us (1) */
	for (i = 0; i < 40 && !err; i++) {
		if (dht_level(pin, 0, 100) < 0 || (h = dht_level(pin, 1, 120)) < 0)
			err = 2;
		else if (h > 45)
			b[i / 8] |= 0x80 >> (i % 8);
	}
	DHT_EXIT();
	gpio_set_direction(pin, GPIO_MODE_INPUT);
	dht_last.ms = port_ms();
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

/* DHT(pin [, what$ [, type]]): the temperature in degrees C ("T", the
 * default) or the relative humidity in % ("H") from a DHT22 (AM2302, the
 * default type) or DHT11 sensor. It needs a pull-up resistor (most
 * modules have one); two readings within 2 s give the same measure.
 */
void esp_dht_x(int func)
{
	char what[4] = "T";
	long type = 22;
	int pin;

	if (!func)
		bas_error(2);
	pin = pin_arg();
	if (bas_arg_next()) {
		esp_arg_name(what, sizeof(what));
		if (bas_arg_next())
			type = bas_arg_int();
	}
	if ((strcmp(what, "T") && strcmp(what, "H")) || (type != 11 && type != 22))
		bas_error(5);
	dht_read(pin, type);
	bas_ret_num((bas_num)(*what == 'T' ? dht_last.t : dht_last.h) / 10);
}

/* ---- ADC ---- */

#if CONFIG_IDF_TARGET_ESP8266
/* ADC(0): the only analog input (TOUT, A0), 0 to 1000 mV at the chip
 * (the Wemos D1 mini divides 3.2 V down to it)
 */
void esp_adc_x(int func)
{
	static int ready;
	uint16_t v;

	if (!func)
		bas_error(2);
	if (bas_arg_int() != 0)
		bas_error(5);
	if (!ready) {
		adc_config_t c = { .mode = ADC_READ_TOUT_MODE, .clk_div = 8 };

		if (adc_init(&c) != ESP_OK)
			bas_error(68);
		ready = 1;
	}
	if (adc_read(&v) != ESP_OK)
		bas_error(57);
	bas_ret_int(v * 1000L / 1023);
}
#else
static adc_oneshot_unit_handle_t adc_unit[SOC_ADC_PERIPH_NUM];
static adc_cali_handle_t adc_cali[SOC_ADC_PERIPH_NUM];
static int adc_cali_tried[SOC_ADC_PERIPH_NUM];

/* ADC(pin): millivolts on an analog pin (0 to about 3100), calibrated
 * when the chip allows. On the ESP32, ADC2's pins are busy while Wi-Fi
 * is on: GPIO32 to 39 are always available.
 */
void esp_adc_x(int func)
{
	adc_oneshot_chan_cfg_t cc = {
		.atten = ADC_ATTEN_DB_12,
		.bitwidth = ADC_BITWIDTH_DEFAULT,
	};
	adc_unit_t unit;
	adc_channel_t ch;
	int pin, raw, mv;

	if (!func)
		bas_error(2);
	pin = pin_arg();
	if (adc_oneshot_io_to_channel(pin, &unit, &ch) != ESP_OK)
		bas_error(5);
	if (!adc_unit[unit]) {
		adc_oneshot_unit_init_cfg_t uc = { .unit_id = unit };

		if (adc_oneshot_new_unit(&uc, &adc_unit[unit]) != ESP_OK) {
			adc_unit[unit] = NULL;
			bas_error(68);
		}
	}
	adc_oneshot_config_channel(adc_unit[unit], ch, &cc);
	/* on the ESP32, Wi-Fi takes ADC2 */
	if (adc_oneshot_read(adc_unit[unit], ch, &raw) != ESP_OK)
		bas_error(68);
	if (!adc_cali_tried[unit]) {
		adc_cali_tried[unit] = 1;
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
		adc_cali_curve_fitting_config_t cf = {
			.unit_id = unit, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT,
		};
		if (adc_cali_create_scheme_curve_fitting(&cf, &adc_cali[unit]) != ESP_OK)
			adc_cali[unit] = NULL;
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
		adc_cali_line_fitting_config_t lf = {
			.unit_id = unit, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT,
		};
		if (adc_cali_create_scheme_line_fitting(&lf, &adc_cali[unit]) != ESP_OK)
			adc_cali[unit] = NULL;
#endif
	}
	if (!adc_cali[unit] || adc_cali_raw_to_voltage(adc_cali[unit], raw, &mv) != ESP_OK)
		mv = raw * 3100 / ((1 << SOC_ADC_RTC_MAX_BITWIDTH) - 1);	/* uncalibrated */
	bas_ret_int(mv);
}

/* ---- PWM (LEDC, low speed mode) ---- */

#define PWM_CH  SOC_LEDC_CHANNEL_NUM
#define PWM_TIM 4                       /* LEDC timers on all chips */
#if CONFIG_EBASIC_LCD_ILI9341
#define PWM_FIRST 1                     /* timer and channel 0: the backlight */
#else
#define PWM_FIRST 0
#endif

static struct {
	int pin;                        /* -1: free */
	int timer;
} pwm_ch[PWM_CH];
static struct {
	unsigned long freq;
	int res, users;
} pwm_tim[PWM_TIM];
static int pwm_init;

/* a timer running at freq, set up if needed; -1 if all are used */
static int pwm_timer(unsigned long freq)
{
	ledc_timer_config_t tc = {
		.speed_mode = LEDC_LOW_SPEED_MODE,
		.clk_cfg = LEDC_AUTO_CLK,
	};
	int i, res;

	for (i = PWM_FIRST; i < PWM_TIM; i++)
		if (pwm_tim[i].users && pwm_tim[i].freq == freq)
			return i;
	for (i = PWM_FIRST; i < PWM_TIM && pwm_tim[i].users; i++)
		;
	if (i == PWM_TIM)
		return -1;
	/* the finest duty resolution the 80 MHz clock allows */
	for (res = 1; res < 13 && (freq << (res + 1)) <= 80000000UL; res++)
		;
	tc.timer_num = i;
	tc.freq_hz = freq;
	tc.duty_resolution = res;
	if (ledc_timer_config(&tc) != ESP_OK)
		return -1;
	pwm_tim[i].freq = freq;
	pwm_tim[i].res = res;
	return i;
}

/* PWM pin, freq [, duty]: a square wave of freq Hz, high during duty %
 * of the period (50 by default; 7.5 at 50 Hz is a servo's 1.5 ms);
 * PWM pin, 0 stops it. Up to 8 pins (7 with a display), with up to 4
 * (3) frequencies at once.
 */
void esp_pwm_x(int func)
{
	ledc_channel_config_t cc = {
		.speed_mode = LEDC_LOW_SPEED_MODE,
		.intr_type = LEDC_INTR_DISABLE,
	};
	bas_num d = 50;
	long freq;
	unsigned long full;
	int pin, ch, free_ch = -1, t, i;

	if (func)
		bas_error(2);
	pin = pin_arg();
	if (!bas_arg_next())
		bas_error(2);
	freq = bas_arg_int();
	if (bas_arg_next())
		d = bas_arg_num();
	if (freq < 0 || freq > 40000000 || d < 0 || d > 100)
		bas_error(5);
	if (!pwm_init) {
		for (i = 0; i < PWM_CH; i++)
			pwm_ch[i].pin = -1;
		pwm_init = 1;
	}
	for (ch = PWM_FIRST; ch < PWM_CH && pwm_ch[ch].pin != pin; ch++)
		if (pwm_ch[ch].pin < 0 && free_ch < 0)
			free_ch = ch;
	if (ch < PWM_CH) {
		/* the pin's channel and timer are given back, then taken again */
		ledc_stop(LEDC_LOW_SPEED_MODE, ch, 0);
		pwm_tim[pwm_ch[ch].timer].users--;
		pwm_ch[ch].pin = -1;
		free_ch = ch;
	}
	esp_pin_forget(pin);
	if (!freq) {
		/* given back as an input, not left driven low by the LEDC */
		gpio_reset_pin(pin);
		return;
	}
	if (free_ch < 0)
		bas_error(68);
	t = pwm_timer(freq);
	if (t < 0)
		bas_error(68);
	full = 1UL << pwm_tim[t].res;
	cc.gpio_num = pin;
	cc.channel = free_ch;
	cc.timer_sel = t;
	cc.duty = (unsigned long)(d * full / 100 + 0.5f);
	if (ledc_channel_config(&cc) != ESP_OK)
		bas_error(5);
	pwm_tim[t].users++;
	pwm_ch[free_ch].pin = pin;
	pwm_ch[free_ch].timer = t;
}

/* ---- I2C ---- */

static i2c_master_bus_handle_t i2c_bus;
static int i2c_sda, i2c_scl, i2c_khz;

/* I2C sda, scl [, khz]: the bus on these pins (with the internal
 * pull-ups) at 100 kHz by default; I2C OFF frees them, I2C alone shows
 * the bus
 */
void esp_i2c_x(int func)
{
	i2c_master_bus_config_t bc = {
		.i2c_port = -1,
		.clk_source = I2C_CLK_SRC_DEFAULT,
		.glitch_ignore_cnt = 7,
		.flags.enable_internal_pullup = true,
	};
	char w[4], l[48];
	long khz = 100;
	int sda, scl;

	if (func)
		bas_error(2);
	if (bas_arg_end()) {
		if (i2c_bus)
			snprintf(l, sizeof(l), "SDA %d, SCL %d, %d kHz\n", i2c_sda, i2c_scl, i2c_khz);
		else
			snprintf(l, sizeof(l), "Off\n");
		bas_print(l, strlen(l));
		return;
	}
	if (bas_arg_word(w, sizeof(w))) {
		if (strcmp(w, "OFF") || !bas_arg_end())
			bas_error(2);
		if (i2c_bus)
			i2c_del_master_bus(i2c_bus);
		i2c_bus = NULL;
		return;
	}
	sda = pin_arg();
	if (!bas_arg_next())
		bas_error(2);
	scl = pin_arg();
	if (bas_arg_next())
		khz = bas_arg_int();
	if (khz < 1 || khz > 1000 || sda == scl)
		bas_error(5);
	/* a device which does not answer is reported once, as an error */
	esp_log_level_set("i2c.master", ESP_LOG_NONE);
	if (i2c_bus)
		i2c_del_master_bus(i2c_bus);
	i2c_bus = NULL;
	bc.sda_io_num = sda;
	bc.scl_io_num = scl;
	if (i2c_new_master_bus(&bc, &i2c_bus) != ESP_OK) {
		i2c_bus = NULL;
		bas_error(5);
	}
	esp_pin_forget(sda);
	esp_pin_forget(scl);
	i2c_sda = sda;
	i2c_scl = scl;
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

/* a transfer with the device at addr: writes wn bytes, then reads rn */
static void i2c_xfer(int addr, const uint8_t *w, int wn, uint8_t *r, int rn)
{
	i2c_device_config_t dc = {
		.dev_addr_length = I2C_ADDR_BIT_LEN_7,
		.device_address = addr,
		.scl_speed_hz = i2c_khz * 1000,
	};
	i2c_master_dev_handle_t dev;
	esp_err_t e;

	if (i2c_master_bus_add_device(i2c_bus, &dc, &dev) != ESP_OK)
		bas_error(68);
	if (wn && rn)
		e = i2c_master_transmit_receive(dev, w, wn, r, rn, 200);
	else if (rn)
		e = i2c_master_receive(dev, r, rn, 200);
	else
		e = i2c_master_transmit(dev, w, wn, 200);
	i2c_master_bus_rm_device(dev);
	if (e != ESP_OK)
		bas_error(57);
}

/* I2CSCAN: the addresses of the devices which answer, in hex */
void esp_i2cscan_x(int func)
{
	char l[8];
	int a, found = 0;

	if (func || !bas_arg_end())
		bas_error(2);
	if (!i2c_bus)
		bas_error(68);
	for (a = 0x08; a < 0x78 && !bas_break(); a++) {
		if (i2c_master_probe(i2c_bus, a, 50) == ESP_OK) {
			snprintf(l, sizeof(l), "%s&H%02X", found++ ? " " : "", a);
			bas_print(l, strlen(l));
		}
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
	int addr, n;

	if (func)
		bas_error(2);
	addr = i2c_addr();
	if (!bas_arg_next())
		bas_error(2);
	n = bas_arg_str(w, sizeof(w));
	i2c_xfer(addr, (uint8_t *)w, n, NULL, 0);
}

/* I2CREAD$(addr, n [, data$]): writes data$ (usually a register number,
 * CHR$(r)) if given, then reads n bytes (1 to 255)
 */
void esp_i2cread_x(int func)
{
	char w[256], r[256];
	long n;
	int addr, wn = 0;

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
	i2c_xfer(addr, (uint8_t *)w, wn, (uint8_t *)r, n);
	bas_ret_str(r, n);
}
#endif

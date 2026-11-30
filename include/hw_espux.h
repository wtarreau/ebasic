/* SPDX-License-Identifier: MIT */
/*
 * ebasic - the hardware statements over espux (glue/hw_espux.c), for the
 * extension tables of the ports; PWM and I2C where espux has them
 * (UX_HAVE_PWM, UX_HAVE_I2C). ux_hw_init() first.
 */
#ifndef HW_ESPUX_H
#define HW_ESPUX_H

#include "espux_hw.h"

#ifdef __cplusplus
extern "C" {
#endif

void hw_pin_x(int func);
void hw_pinmode_x(int func);
void hw_pulse_x(int func);
void hw_count_x(int func);
void hw_dht_x(int func);
void hw_adc_x(int func);
void hw_ws2812_x(int func);
void hw_clcd_x(int func);
void hw_pwm_x(int func);
void hw_i2c_x(int func);
void hw_i2cscan_x(int func);
void hw_i2cwrite_x(int func);
void hw_i2cread_x(int func);
void hw_rtc_x(int func);

/* their entries, PWM and I2C included where available (no #if inside
 * a table of the ports)
 */
#if UX_HAVE_PWM
#define HW_PWM_EXT { "PWM", hw_pwm_x, BAS_STMT },
#else
#define HW_PWM_EXT
#endif
#if UX_HAVE_I2C
#define HW_I2C_EXT { "I2C", hw_i2c_x, BAS_STMT }, { "I2CSCAN", hw_i2cscan_x, BAS_STMT }, \
	{ "I2CWRITE", hw_i2cwrite_x, BAS_STMT }, { "I2CREAD$", hw_i2cread_x, BAS_FUNC }, \
	{ "RTC", hw_rtc_x, BAS_STMT },
#else
#define HW_I2C_EXT
#endif
#define HW_EXT \
	{ "PIN", hw_pin_x, BAS_BOTH }, { "PINMODE", hw_pinmode_x, BAS_STMT }, \
	{ "PULSE", hw_pulse_x, BAS_FUNC }, { "COUNT", hw_count_x, BAS_FUNC }, \
	{ "DHT", hw_dht_x, BAS_FUNC }, { "ADC", hw_adc_x, BAS_FUNC }, \
	{ "WS2812", hw_ws2812_x, BAS_STMT }, { "CLCD", hw_clcd_x, BAS_STMT }, \
	HW_PWM_EXT HW_I2C_EXT

#ifdef __cplusplus
}
#endif

#endif

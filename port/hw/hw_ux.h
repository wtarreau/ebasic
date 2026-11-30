/* SPDX-License-Identifier: MIT */
/*
 * ebasic - the hardware statements over espux (hw_ux.c), for the
 * extension tables of the ports; PWM and I2C where espux has them
 * (UX_HAVE_PWM, UX_HAVE_I2C). ux_hw_init() first.
 */
#ifndef HW_UX_H
#define HW_UX_H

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
#define HW_PWM_EXT { "PWM", hw_pwm_x },
#else
#define HW_PWM_EXT
#endif
#if UX_HAVE_I2C
#define HW_I2C_EXT { "I2C", hw_i2c_x }, { "I2CSCAN", hw_i2cscan_x }, \
	{ "I2CWRITE", hw_i2cwrite_x }, { "I2CREAD$", hw_i2cread_x }, { "RTC", hw_rtc_x },
#else
#define HW_I2C_EXT
#endif
#define HW_EXT \
	{ "PIN", hw_pin_x }, { "PINMODE", hw_pinmode_x }, { "PULSE", hw_pulse_x }, \
	{ "COUNT", hw_count_x }, { "DHT", hw_dht_x }, { "ADC", hw_adc_x }, \
	{ "WS2812", hw_ws2812_x }, HW_PWM_EXT HW_I2C_EXT

#ifdef __cplusplus
}
#endif

#endif

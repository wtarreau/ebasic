/* SPDX-License-Identifier: MIT */
#ifndef PORT_ESP32_H
#define PORT_ESP32_H

int  esp_fs_init(void);
int  esp_fs_exists(const char *name);
void esp_ext_register(void);

/* the board's buttons as keys (keys_odroid.c) */
int  esp_buttons_key(void);

/* BTKEYB, over espux's Bluetooth keyboard (keys_bt.c) */
void esp_btkb_x(int func);

/* GPIO, ADC, PWM, I2C... over espux (hw_esp32.c; PWM and I2C not on
 * ESP8266)
 */
void esp_hw_init(void);
void esp_pin_x(int func);
void esp_pinmode_x(int func);
void esp_pulse_x(int func);
void esp_count_x(int func);
void esp_dht_x(int func);
void esp_adc_x(int func);
void esp_pwm_x(int func);
void esp_i2c_x(int func);
void esp_i2cscan_x(int func);
void esp_i2cwrite_x(int func);
void esp_i2cread_x(int func);

/* Wi-Fi (net_esp32.c) */
void esp_wifi_x(int func);
void esp_wifi_ip_x(int func);

#endif

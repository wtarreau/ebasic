/* SPDX-License-Identifier: MIT */
#ifndef PORT_ESP32_H
#define PORT_ESP32_H

int  esp_fs_init(void);
int  esp_fs_exists(const char *name);
void esp_ext_register(void);
int  esp_spi_bus(void);

/* the display and the buttons (lcd_esp32.c, keys_odroid.c) */
int  esp_lcd_init(void *fb);
int  esp_lcd_brightness(int pct);   /* 0 to 100 */
int  esp_buttons_init(void);
int  esp_buttons_key(void);

/* a Bluetooth keyboard (keys_bt.c) */
void esp_btkb_init(void);
int  esp_btkb_key(void);
void esp_btkb_x(int func);
int  esp_btkb_loaded(void);         /* 0 after BTKEYB UNLOAD */

/* the RAM disk, "RAM:name" (ramfs_esp32.c, not on ESP8266) */
int  esp_ramfs_init(void);
void esp_ramfs_usage(int *files, long *bytes);

/* GPIO, ADC, PWM, I2C... (hw_esp32.c; PWM and I2C not on ESP8266) */
int  esp_arg_name(char *buf, int size);
void esp_pin_forget(int n);         /* no longer driven by PIN */
void esp_pin_gpio(int n);           /* the pad to its GPIO function */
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

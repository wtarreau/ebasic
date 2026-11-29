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

/* Wi-Fi: WIFI and WIFI$ in ../../net/net_lwip.c (net_lwip.h) */

#endif

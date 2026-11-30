/* SPDX-License-Identifier: MIT */
#ifndef PORT_ESP32_H
#define PORT_ESP32_H

#include "espux_storage.h"

/* the mount points of FLASH:, SD: and RAM: */
#if UX_HAVE_SD && (CONFIG_UX_SD_SPI || CONFIG_UX_SD_SDMMC)
#define HAVE_SD 1
#else
#define HAVE_SD 0
#endif
#define FLASH_DIR "/f"
#define SD_DIR    "/sd"
#define RAM_DIR   "/ram"

int  esp_fs_init(void);
int  esp_fs_exists(const char *name);
void esp_ext_register(void);

/* the board's buttons as keys (keys_odroid.c) */
int  esp_buttons_key(void);

/* BTKEYB, over espux's Bluetooth keyboard (keys_bt.c) */
void esp_btkb_x(int func);

/* Wi-Fi: WIFI and WIFI$ in ../../../glue/net_espux.c (include/net_espux.h) */

/* SHELL and SHELL$, with esp32shell built in (shell_esp32.c) */
void esp_shell_x(int func);
void esp_shell_str_x(int func);

#endif

#ifndef PORT_ESP32_H
#define PORT_ESP32_H

int  esp_fs_init(void);
int  esp_fs_exists(const char *name);
void esp_ext_register(void);

#endif

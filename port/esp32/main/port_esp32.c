/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF and ESP8266_RTOS_SDK port: time, file systems and
 * PEEK/POKE.
 *
 * Plain names and those starting with "FLASH:" (the core adds it, the
 * first current directory) are files of the internal flash (LittleFS on
 * ESP32, SPIFFS on ESP8266, flat names as on the diskettes of the time), names starting
 * with "SD:" are on the SD card (FAT, with directories), those starting
 * with "RAM:" on the RAM disk of ESP32 (flat, lost at restart). The card is
 * mounted on first use, and again after an I/O error or when its first
 * sector changed (removed, swapped), so that it may be changed between
 * commands.
 */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#if CONFIG_IDF_TARGET_ESP8266
#include "esp_spiffs.h"
#include "esp8266/eagle_soc.h"
#define esp_ptr_byte_accessible(p) IS_DRAM(p)
#else
#include "esp_memory_utils.h"
#include "esp_littlefs.h"
#endif
#include "basic.h"
#include "port_esp32.h"
#if !CONFIG_IDF_TARGET_ESP8266
#include "espux_ramfs.h"
#endif

/* the ESP32's SD/MMC host has fixed pins, which a display may use (the
 * ESP8266 SDK has neither of them, nor soc_caps.h)
 */
#if CONFIG_EBASIC_SD_SDMMC && CONFIG_EBASIC_LCD_ILI9341
#include "soc/soc_caps.h"
#endif
#if CONFIG_EBASIC_SD_SDMMC && CONFIG_EBASIC_LCD_ILI9341 && !SOC_SDMMC_USE_GPIO_MATRIX
#define SDMMC_PIN(p) ((p) == 14 || (p) == 15 || (p) == 2 || (CONFIG_EBASIC_SDMMC_WIDTH == 4 && \
                      ((p) == 4 || (p) == 12 || (p) == 13)))
#if SDMMC_PIN(CONFIG_EBASIC_LCD_BL) || SDMMC_PIN(CONFIG_EBASIC_LCD_DC) || SDMMC_PIN(CONFIG_EBASIC_LCD_CS)
#error "the SD/MMC host (GPIO 14, 15, 2...) takes a pin of the LCD: put the SD card on SPI"
#endif
#endif

#if CONFIG_EBASIC_SD_SDMMC || CONFIG_EBASIC_SD_SPI
#include "esp_vfs_fat.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "sdmmc_cmd.h"
#if CONFIG_EBASIC_SD_SDMMC
#include "driver/sdmmc_host.h"
#else
#include "driver/sdspi_host.h"
#endif
#define HAVE_SD 1
#else
#define HAVE_SD 0
#endif

#if CONFIG_EBASIC_SD_SPI || CONFIG_EBASIC_LCD_ILI9341
#include "driver/spi_master.h"
#include "driver/gpio.h"

/* the SPI bus shared by the SD card and the LCD, initialized once. On the
 * ESP32, VSPI's native pins (MOSI 23, MISO 19, SCK 18, CS 5) avoid the
 * GPIO matrix and its speed limits.
 */
#if CONFIG_IDF_TARGET_ESP32
#include "soc/dport_reg.h"
#define SPI_HOST_ID SPI3_HOST
#else
#define SPI_HOST_ID SPI2_HOST
#endif

int esp_spi_bus(void)
{
	static int state;	/* 0: not yet, 1: ready, -1: failed */
	spi_bus_config_t bus = {
		.mosi_io_num = CONFIG_EBASIC_SPI_MOSI,
		.miso_io_num = CONFIG_EBASIC_SPI_MISO,
		.sclk_io_num = CONFIG_EBASIC_SPI_SCK,
		.quadwp_io_num = -1,
		.quadhd_io_num = -1,
		.max_transfer_sz = 16384,
	};

	if (!state) {
#if CONFIG_IDF_TARGET_ESP32
		/* what a previous firmware left survives a software restart:
		 * the ODROID-GO launcher, after flashing, restarts with the
		 * card and the display on HSPI, connected to DMA channel 1.
		 * The driver then connects our host to the first free channel,
		 * also 1, without disconnecting HSPI: both on the same channel,
		 * no transfer worked until a power cycle. Older IDFs did not
		 * reset the controllers either.
		 */
		DPORT_SET_PERI_REG_MASK(DPORT_PERIP_RST_EN_REG,
		                        DPORT_SPI2_RST | DPORT_SPI3_RST | DPORT_SPI_DMA_RST);
		DPORT_CLEAR_PERI_REG_MASK(DPORT_PERIP_RST_EN_REG,
		                          DPORT_SPI2_RST | DPORT_SPI3_RST | DPORT_SPI_DMA_RST);
		DPORT_REG_WRITE(DPORT_SPI_DMA_CHAN_SEL_REG, 0);
#endif
		state = spi_bus_initialize(SPI_HOST_ID, &bus, SPI_DMA_CH_AUTO) == ESP_OK ? 1 : -1;
	}
	return state > 0 ? SPI_HOST_ID : -1;
}
#endif

#define FLASH_DIR "/f"
#define SD_DIR    "/sd"
#define RAM_DIR   "/ram"

/* ---- time ---- */

unsigned long port_ms(void)
{
	return (unsigned long)(esp_timer_get_time() / 1000);
}

void port_sleep_ms(unsigned long ms)
{
	vTaskDelay(ms ? pdMS_TO_TICKS(ms) : 1);
}

/* lets the idle task run now and then for the task watchdog */
void port_yield(void)
{
	static unsigned long last;
	unsigned long now = port_ms();

	if (now - last >= 500) {
		last = now;
		vTaskDelay(1);
	}
}

/* ---- PEEK/POKE: internal data RAM only ---- */

#if BAS_PEEKPOKE
int port_peek(unsigned long addr)
{
	return esp_ptr_byte_accessible((void *)addr) ? *(volatile unsigned char *)addr : -1;
}

int port_poke(unsigned long addr, int val)
{
	if (!esp_ptr_byte_accessible((void *)addr))
		return -1;
	*(volatile unsigned char *)addr = val;
	return 0;
}
#endif

/* ---- file systems ---- */

int esp_fs_init(void)
{
#if CONFIG_IDF_TARGET_ESP8266
	esp_vfs_spiffs_conf_t conf = {
		.base_path = FLASH_DIR,
		.partition_label = "storage",
		.max_files = BAS_FILES + 1,
		.format_if_mount_failed = true,
	};

	return esp_vfs_spiffs_register(&conf) == ESP_OK ? 0 : -1;
#else
	esp_vfs_littlefs_conf_t conf = {
		.base_path = FLASH_DIR,
		.partition_label = "storage",
		.format_if_mount_failed = true,
	};

	ux_ramfs_mount("/ram");	/* "RAM:", espux's RAM disk */
	return esp_vfs_littlefs_register(&conf) == ESP_OK ? 0 : -1;
#endif
}

#if HAVE_SD
static sdmmc_card_t *sd_card;
static uint8_t *sd_sec0, *sd_buf;   /* sector 0 at mount time, read buffer */
static int64_t sd_checked;          /* time of the last check, in us */

/* 1 if the mounted card is still there and the same: a card inserted
 * since is not initialized and cannot return data (on SPI it is not even
 * in SPI mode, and its silence reads as a valid status, so that a status
 * command does not tell), and another card has another first sector (its
 * partition table or boot sector, which writing files does not change).
 * Checked at most every 250 ms.
 */
static int sd_same(void)
{
	int64_t now = esp_timer_get_time();
	esp_err_t e;

	if (now - sd_checked < 250000)
		return 1;
	esp_log_level_set("*", ESP_LOG_NONE);
	e = sdmmc_read_sectors(sd_card, sd_buf, 0, 1);
	esp_log_level_set("*", ESP_LOG_ERROR);
	if (e != ESP_OK || memcmp(sd_buf, sd_sec0, 512))
		return 0;
	sd_checked = now;
	return 1;
}

static int sd_mount(void)
{
	esp_vfs_fat_sdmmc_mount_config_t mc = {
		.format_if_mount_failed = false,
		.max_files = BAS_FILES + 1,
		.allocation_unit_size = 16 * 1024,
	};
	sdmmc_host_t host;
	esp_err_t e;

	/* removed or swapped: the old card's FAT state must go */
	if (sd_card) {
		if (sd_same())
			return 0;
		esp_vfs_fat_sdcard_unmount(SD_DIR, sd_card);
		sd_card = NULL;
	}
	/* DMA capable, for the SD/MMC and SPI hosts */
	if (!sd_sec0) {
		sd_sec0 = heap_caps_malloc(512, MALLOC_CAP_DMA);
		sd_buf = heap_caps_malloc(512, MALLOC_CAP_DMA);
		if (!sd_sec0 || !sd_buf) {
			free(sd_sec0);
			free(sd_buf);
			sd_sec0 = sd_buf = NULL;
			return -1;
		}
	}
	/* without a card, the drivers' errors would fill the console */
	esp_log_level_set("*", ESP_LOG_NONE);
#if CONFIG_EBASIC_SD_SDMMC
	sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();

	host = (sdmmc_host_t)SDMMC_HOST_DEFAULT();
	slot.width = CONFIG_EBASIC_SDMMC_WIDTH;
	slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
#if SOC_SDMMC_USE_GPIO_MATRIX
	slot.clk = CONFIG_EBASIC_SDMMC_CLK;
	slot.cmd = CONFIG_EBASIC_SDMMC_CMD;
	slot.d0 = CONFIG_EBASIC_SDMMC_D0;
	slot.d1 = CONFIG_EBASIC_SDMMC_D1;
	slot.d2 = CONFIG_EBASIC_SDMMC_D2;
	slot.d3 = CONFIG_EBASIC_SDMMC_D3;
#endif
	e = esp_vfs_fat_sdmmc_mount(SD_DIR, &host, &slot, &mc, &sd_card);
#else
	sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();

	host = (sdmmc_host_t)SDSPI_HOST_DEFAULT();
#if CONFIG_EBASIC_SD_SPI_OTHER_CS >= 0
	gpio_set_direction(CONFIG_EBASIC_SD_SPI_OTHER_CS, GPIO_MODE_OUTPUT);
	gpio_set_level(CONFIG_EBASIC_SD_SPI_OTHER_CS, 1);
#endif
	if (esp_spi_bus() < 0) {
		esp_log_level_set("*", ESP_LOG_ERROR);
		return -1;
	}
	host.slot = esp_spi_bus();
	slot.gpio_cs = CONFIG_EBASIC_SD_CS;
	slot.host_id = host.slot;
	e = esp_vfs_fat_sdspi_mount(SD_DIR, &host, &slot, &mc, &sd_card);
#endif
	if (e == ESP_OK && sdmmc_read_sectors(sd_card, sd_sec0, 0, 1) != ESP_OK) {
		esp_vfs_fat_sdcard_unmount(SD_DIR, sd_card);
		e = ESP_FAIL;
	}
	esp_log_level_set("*", ESP_LOG_ERROR);
	if (e != ESP_OK) {
		sd_card = NULL;
		return -1;
	}
	sd_checked = esp_timer_get_time();
	return 0;
}

/* after an I/O error the card was probably removed: remount next time */
static void sd_check(void)
{
	if (sd_card && (errno == EIO || errno == ENODEV)) {
		esp_vfs_fat_sdcard_unmount(SD_DIR, sd_card);
		sd_card = NULL;
	}
}
#else
static void sd_check(void)
{
}
#endif

/* no absolute path nor ".." component */
static int bad_name(const char *n)
{
	const char *p;

	if (*n == '/')
		return 1;
	for (p = n; *p; p++)
		if ((p == n || p[-1] == '/') && p[0] == '.' && p[1] == '.' && (!p[2] || p[2] == '/'))
			return 1;
	return 0;
}

/* maps a BASIC name to a VFS path into buf; an empty name is the top
 * directory. "Device unavailable" without card.
 */
static char *map_name(const char *name, char *buf, int size, int dir)
{
	const char *top = FLASH_DIR;

	if (!strncasecmp(name, "FLASH:", 6))
		name += 6;
	else if (!strncasecmp(name, "SD:", 3)) {
#if HAVE_SD
		if (sd_mount())
			bas_error(68);
		name += 3;
		top = SD_DIR;
#else
		bas_error(68);
#endif
	} else if (!strncasecmp(name, "RAM:", 4)) {
#if CONFIG_IDF_TARGET_ESP8266
		bas_error(68);
#else
		name += 4;
		top = RAM_DIR;
#endif
	}
	if (bad_name(name) || (!*name && !dir))
		return NULL;
	snprintf(buf, size, *name ? "%s/%s" : "%s", top, name);
	return buf;
}

#define FD2H(fd) ((void *)(intptr_t)((fd) + 1))
#define H2FD(h)  ((int)(intptr_t)(h) - 1)

void *port_fs_open(const char *name, const char *mode)
{
	char path[300];
	struct stat st;
	int flags, fd;

	if (!map_name(name, path, sizeof(path), 0))
		return NULL;
	switch (mode[0]) {
	case 'r': flags = O_RDONLY; break;
	case 'w': flags = O_WRONLY | O_CREAT | O_TRUNC; break;
	case 'a': flags = O_WRONLY | O_CREAT | O_APPEND; break;
	default: return NULL;
	}
	fd = open(path, flags, 0666);
	if (fd < 0) {
		sd_check();
		return NULL;
	}
	if (fstat(fd, &st) == 0 && S_ISDIR(st.st_mode)) {
		close(fd);
		return NULL;
	}
	return FD2H(fd);
}

int port_fs_read(void *f, void *buf, int len)
{
	int n = read(H2FD(f), buf, len);

	if (n < 0)
		sd_check();
	return n;
}

int port_fs_write(void *f, const void *buf, int len)
{
	int n = write(H2FD(f), buf, len);

	if (n < 0)
		sd_check();
	return n;
}

long port_fs_size(void *f)
{
	struct stat st;

	return fstat(H2FD(f), &st) ? -1 : (long)st.st_size;
}

void port_fs_close(void *f)
{
	close(H2FD(f));
}

int port_fs_remove(const char *name)
{
	char path[300];

	return map_name(name, path, sizeof(path), 0) ? unlink(path) : -1;
}

int port_fs_rename(const char *from, const char *to)
{
	char a[300], b[300];

	/* map both first: the card is mounted by the first one */
	if (!map_name(from, a, sizeof(a), 0) || !map_name(to, b, sizeof(b), 0))
		return -1;
	if (strncmp(a, b, 3))
		return -1;	/* across devices */
	return rename(a, b);
}

/* not on SPIFFS (ESP8266) nor on the RAM disk, which have none */
int port_fs_mkdir(const char *name)
{
	char path[300];

	return map_name(name, path, sizeof(path), 0) ? mkdir(path, 0777) : -1;
}

int port_fs_rmdir(const char *name)
{
	char path[300];

	return map_name(name, path, sizeof(path), 0) ? rmdir(path) : -1;
}

static int name_cmp(const void *a, const void *b)
{
	return strcmp(*(char * const *)a, *(char * const *)b);
}

int port_fs_list(const char *dir, int (*cb)(void *arg, const char *name, long size), void *arg)
{
	char path[300], file[300 + 258], **names = NULL, **nn;
	struct dirent *de;
	struct stat st;
	int n = 0, i;
	DIR *d;

	if (!map_name(dir, path, sizeof(path), 1))
		return -1;
	d = opendir(path);
	if (!d) {
		sd_check();
		return -1;
	}
	while ((de = readdir(d))) {
		if (de->d_name[0] == '.')
			continue;
		nn = realloc(names, (n + 1) * sizeof(*names));
		if (!nn)
			break;
		names = nn;
		names[n] = strdup(de->d_name);
		if (!names[n])
			break;
		n++;
	}
	closedir(d);
	qsort(names, n, sizeof(*names), name_cmp);
	for (i = 0; i < n; i++) {
		snprintf(file, sizeof(file), "%s/%s", path, names[i]);
		if (!stat(file, &st) && cb(arg, names[i], S_ISDIR(st.st_mode) ? -1 : (long)st.st_size))
			break;
	}
	for (i = 0; i < n; i++)
		free(names[i]);
	free(names);
	return 0;
}

/* 1 if the file exists, for the "autorun" program */
int esp_fs_exists(const char *name)
{
	char path[300];
	struct stat st;

	return map_name(name, path, sizeof(path), 0) && !stat(path, &st);
}

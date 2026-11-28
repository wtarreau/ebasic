/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF port: ILI9341 320x240 display on the SPI bus shared
 * with the SD card. The interpreter draws in a framebuffer of palette
 * indexes; port_gfx_flush() sends the changed rectangle, converted to
 * RGB565, a few rows per transfer.
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_heap_caps.h"
#include "sdkconfig.h"
#include "basic.h"
#include "port_esp32.h"

#if CONFIG_EBASIC_LCD_ILI9341

#define LCD_W     320
#define LCD_H     240
#define BUF_ROWS  16

static spi_device_handle_t lcd;
static const uint8_t *fbuf;
static uint16_t *line;     /* BUF_ROWS rows of RGB565, big endian */

/* sends a command byte (DC low) then its parameters (DC high) */
static void lcd_cmd(int cmd, const void *data, int len)
{
	spi_transaction_t t = { .length = 8, .flags = SPI_TRANS_USE_TXDATA };

	t.tx_data[0] = cmd;
	gpio_set_level(CONFIG_EBASIC_LCD_DC, 0);
	spi_device_polling_transmit(lcd, &t);
	if (len) {
		memset(&t, 0, sizeof(t));
		t.length = len * 8;
		t.tx_buffer = data;
		gpio_set_level(CONFIG_EBASIC_LCD_DC, 1);
		spi_device_polling_transmit(lcd, &t);
	}
}

/* initialization: power, gamma and timing values of most ILI9341 panels;
 * a length of 0x80 waits 120 ms after the command
 */
static const uint8_t init_seq[] = {
	0x01, 0x80,                                  /* software reset */
	0xef, 3, 0x03, 0x80, 0x02,
	0xcf, 3, 0x00, 0xc1, 0x30,                   /* power control B */
	0xed, 4, 0x64, 0x03, 0x12, 0x81,             /* power on sequence */
	0xe8, 3, 0x85, 0x00, 0x78,                   /* driver timing A */
	0xcb, 5, 0x39, 0x2c, 0x00, 0x34, 0x02,       /* power control A */
	0xf7, 1, 0x20,                               /* pump ratio */
	0xea, 2, 0x00, 0x00,                         /* driver timing B */
	0xc0, 1, 0x23,                               /* power control 1 */
	0xc1, 1, 0x10,                               /* power control 2 */
	0xc5, 2, 0x3e, 0x28,                         /* VCOM control 1 */
	0xc7, 1, 0x86,                               /* VCOM control 2 */
	0x36, 1, CONFIG_EBASIC_LCD_MADCTL,           /* orientation */
	0x3a, 1, 0x55,                               /* 16 bits per pixel */
	0xb1, 2, 0x00, 0x18,                         /* frame rate */
	0xb6, 3, 0x08, 0x82, 0x27,                   /* display function */
	0xf2, 1, 0x00,                               /* 3 gamma off */
	0x26, 1, 0x01,                               /* gamma curve */
	0xe0, 15, 0x0f, 0x31, 0x2b, 0x0c, 0x0e, 0x08, 0x4e, 0xf1,
	          0x37, 0x07, 0x10, 0x03, 0x0e, 0x09, 0x00,
	0xe1, 15, 0x00, 0x0e, 0x14, 0x03, 0x11, 0x07, 0x31, 0xc1,
	          0x48, 0x08, 0x0f, 0x0c, 0x31, 0x36, 0x0f,
	0x11, 0x80,                                  /* sleep out */
	0x29, 0,                                     /* display on */
};

static uint16_t rgb565(uint32_t c)
{
	uint16_t v = (c >> 8 & 0xf800) | (c >> 5 & 0x07e0) | (c >> 3 & 0x001f);

	return v >> 8 | v << 8;	/* sent most significant byte first */
}

void port_gfx_flush(int x, int y, int w, int h)
{
	const uint32_t *pal = bas_gfx_palette();
	uint8_t a[4];
	int r, n, i, j, px;

	if (!lcd || w <= 0 || h <= 0)
		return;
	a[0] = x >> 8, a[1] = x, a[2] = (x + w - 1) >> 8, a[3] = x + w - 1;
	lcd_cmd(0x2a, a, 4);                         /* columns */
	a[0] = y >> 8, a[1] = y, a[2] = (y + h - 1) >> 8, a[3] = y + h - 1;
	lcd_cmd(0x2b, a, 4);                         /* rows */
	lcd_cmd(0x2c, NULL, 0);                      /* memory write */
	gpio_set_level(CONFIG_EBASIC_LCD_DC, 1);
	for (r = 0; r < h; r += n) {
		spi_transaction_t t = { 0 };
		uint16_t *p = line;

		n = h - r < BUF_ROWS ? h - r : BUF_ROWS;
		for (j = y + r; j < y + r + n; j++) {
			for (i = x; i < x + w; i++) {
#if BAS_GFX_BPP == 4
				px = fbuf[(j * LCD_W + i) >> 1];
				px = i & 1 ? px & 15 : px >> 4;
#else
				px = fbuf[j * LCD_W + i];
#endif
				*p++ = rgb565(pal[px]);
			}
		}
		t.length = n * w * 16;
		t.tx_buffer = line;
		spi_device_polling_transmit(lcd, &t);
	}
}

/* sets up the display for the framebuffer <fb>, returns <0 on failure */
int esp_lcd_init(void *fb)
{
	spi_device_interface_config_t dev = {
		.clock_speed_hz = CONFIG_EBASIC_LCD_MHZ * 1000000,
		.mode = 0,
		.spics_io_num = CONFIG_EBASIC_LCD_CS,
		.queue_size = 1,
		/* only written: no full duplex limits on the clock */
		.flags = SPI_DEVICE_HALFDUPLEX,
	};
	const uint8_t *p = init_seq;
	int host = esp_spi_bus();

	line = heap_caps_malloc(BUF_ROWS * LCD_W * 2, MALLOC_CAP_DMA);
	if (host < 0 || !line || spi_bus_add_device(host, &dev, &lcd) != ESP_OK) {
		lcd = NULL;
		return -1;
	}
	fbuf = fb;
	/* the pins may start in another function (GPIO14 is JTAG's MTMS) */
	gpio_reset_pin(CONFIG_EBASIC_LCD_DC);
	gpio_set_direction(CONFIG_EBASIC_LCD_DC, GPIO_MODE_OUTPUT);
	while (p < init_seq + sizeof(init_seq)) {
		int n = p[1] & 0x7f;

		lcd_cmd(p[0], p + 2, n);
		if (p[1] & 0x80)
			vTaskDelay(pdMS_TO_TICKS(120));
		p += 2 + n;
	}
	esp_lcd_brightness(100);
	return 0;
}

/* The backlight is driven in PWM by the LEDC (timer and channel 0, used
 * by nothing else here), at 5 kHz. The duty cycle grows with the square
 * of the level, closer to the perceived brightness. Returns <0 without
 * backlight pin.
 */
int esp_lcd_brightness(int pct)
{
#if CONFIG_EBASIC_LCD_BL >= 0
	static int ready;

	if (!ready) {
		ledc_timer_config_t t = {
			.speed_mode = LEDC_LOW_SPEED_MODE,
			.duty_resolution = LEDC_TIMER_13_BIT,
			.timer_num = LEDC_TIMER_0,
			.freq_hz = 5000,
			.clk_cfg = LEDC_AUTO_CLK,
		};
		ledc_channel_config_t c = {
			.gpio_num = CONFIG_EBASIC_LCD_BL,
			.speed_mode = LEDC_LOW_SPEED_MODE,
			.channel = LEDC_CHANNEL_0,
			.timer_sel = LEDC_TIMER_0,
			.duty = 0,
		};

		if (ledc_timer_config(&t) != ESP_OK || ledc_channel_config(&c) != ESP_OK)
			return -1;
		ready = 1;
	}
	ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, (uint32_t)pct * pct * 8191 / 10000);
	ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
	return 0;
#else
	(void)pct;
	return -1;
#endif
}

#endif

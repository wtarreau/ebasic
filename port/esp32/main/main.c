/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF and ESP8266_RTOS_SDK entry point: the console on UART0
 * or on the USB Serial/JTAG port, or on a display with the keys from
 * there and from the buttons, and the interpreter task. A program named
 * "autorun" in the internal flash is run at startup.
 */
#include <stdint.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "basic.h"
#include "port_esp32.h"
#if CONFIG_EBASIC_LCD_ILI9341
#include "esp_heap_caps.h"
#include "lcdcon.h"
#endif

#if CONFIG_EBASIC_CONSOLE_USB
#include "driver/usb_serial_jtag.h"

static int con_getch(struct bas_stream *s, int to)
{
	uint8_t ch;

	return usb_serial_jtag_read_bytes(&ch, 1, to < 0 ? portMAX_DELAY : pdMS_TO_TICKS(to)) == 1 ? ch : BAS_TIMEOUT;
}

/* without a host reading, the output is dropped after a short wait */
static int con_write(struct bas_stream *s, const void *buf, int len)
{
	return usb_serial_jtag_write_bytes(buf, len, pdMS_TO_TICKS(100));
}

static void con_init(void)
{
	usb_serial_jtag_driver_config_t cfg = {
		.rx_buffer_size = 1024,
		.tx_buffer_size = 1024,
	};

	usb_serial_jtag_driver_install(&cfg);
}

#define con_ctl NULL

#else
#include "driver/uart.h"

#define CON_UART UART_NUM_0

static int con_getch(struct bas_stream *s, int to)
{
	uint8_t ch;

	return uart_read_bytes(CON_UART, &ch, 1, to < 0 ? portMAX_DELAY : pdMS_TO_TICKS(to)) == 1 ? ch : BAS_TIMEOUT;
}

static int con_write(struct bas_stream *s, const void *buf, int len)
{
	return uart_write_bytes(CON_UART, buf, len);
}

/* BAUDRATE */
static int con_ctl(struct bas_stream *s, int op, long *val)
{
	uint32_t baud;

	if (op == BAS_CTL_GET_SPEED) {
		if (uart_get_baudrate(CON_UART, &baud) != ESP_OK)
			return -1;
		/* the driver reports the speed it computed, e.g. 115201 */
		*val = (baud + 5) / 10 * 10;
		return 0;
	}
	/* the UART driver adds no CR: BAS_CTL_BINARY has nothing to do */
	if (op != BAS_CTL_SET_SPEED)
		return op == BAS_CTL_BINARY ? 0 : -1;
	if (*val < 300 || *val > 5000000)
		return -1;
	uart_wait_tx_done(CON_UART, portMAX_DELAY);
	return uart_set_baudrate(CON_UART, *val) == ESP_OK ? 0 : -1;
}

static void con_init(void)
{
	uart_config_t cfg = {
		.baud_rate = CONFIG_EBASIC_UART_BAUD,
		.data_bits = UART_DATA_8_BITS,
		.parity = UART_PARITY_DISABLE,
		.stop_bits = UART_STOP_BITS_1,
		.flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
#if !CONFIG_IDF_TARGET_ESP8266
		.source_clk = UART_SCLK_DEFAULT,
#endif
	};

	/* a large input buffer for pasted programs */
	uart_driver_install(CON_UART, 4096, 2048, 0, NULL, 0);
	uart_param_config(CON_UART, &cfg);
}
#endif

static struct bas_stream con = {
	con_getch, con_write, BAS_STREAM_TTY | BAS_STREAM_CRLF, NULL, con_ctl
};

#if CONFIG_EBASIC_LCD_ILI9341
static struct lcdcon lcd;

#if CONFIG_EBASIC_BUTTONS_ODROID_GO
static int buttons;   /* the buttons could be set up */
#endif

#if CONFIG_EBASIC_BUTTONS_ODROID_GO || CONFIG_EBASIC_BT_KEYBOARD
/* the keys typed with the buttons and on a Bluetooth keyboard */
static int keys_next(void)
{
	int c = -1;

#if CONFIG_EBASIC_BUTTONS_ODROID_GO
	if (buttons)
		c = esp_buttons_key();
#endif
#if CONFIG_EBASIC_BT_KEYBOARD
	if (c < 0)
		c = esp_btkb_key();
#endif
	return c;
}
#endif

static int (*keys_init(void))(void)
{
#if CONFIG_EBASIC_BUTTONS_ODROID_GO
	buttons = esp_buttons_init() == 0;
#endif
#if CONFIG_EBASIC_BUTTONS_ODROID_GO || CONFIG_EBASIC_BT_KEYBOARD
	return keys_next;
#else
	return NULL;
#endif
}

/* the display or the UART terminal becomes the console, the keys come
 * from both
 */
static struct bas_stream *lcd_console(void **fb)
{
	size_t size = BAS_GFX_BPP == 4 ? 320 * 240 / 2 : 320 * 240;

	*fb = NULL;
#if CONFIG_EBASIC_LCD_FB_PSRAM
	*fb = heap_caps_malloc(size, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#endif
	if (!*fb)
		*fb = heap_caps_malloc(size, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
	if (!*fb || esp_lcd_init(*fb) < 0) {
		con_write(&con, "No display\r\n", 12);
		free(*fb);
		*fb = NULL;
		return &con;
	}
	lcdcon_init(&lcd, *fb, 320, 240, &con, keys_init());
	/* on the terminal if one is connected, else on the display */
	return lcdcon_auto(&lcd, 300);
}
#endif

static void basic_task(void *arg)
{
	struct bas_stream *cons = &con;
	void *arena, *fb = NULL;

	con_init();
#if CONFIG_EBASIC_LCD_ILI9341
	/* the framebuffer first, while the heap is not fragmented */
	cons = lcd_console(&fb);
#endif
	arena = malloc(CONFIG_EBASIC_MEMORY);
	if (esp_fs_init() < 0)
		cons->write(cons, "No file system\r\n", 16);
	if (!arena || bas_init(arena, CONFIG_EBASIC_MEMORY, cons) < 0) {
		cons->write(cons, "Not enough memory\r\n", 19);
		vTaskDelete(NULL);
	}
#if CONFIG_EBASIC_LCD_ILI9341
	if (fb)
		bas_gfx(fb, 320, 240);
#endif
	(void)fb;
#if CONFIG_EBASIC_LCD_ILI9341
	/* XRECV/XSEND on the UART, not the console mixing the buttons */
	bas_serial(&con);
#endif
	esp_ext_register();
#if CONFIG_EBASIC_BUTTONS_ODROID_GO
	/* MENU, VOLUME, SELECT and START send F1 to F4: break, backspace and
	 * Esc as before, START pairs a Bluetooth keyboard if there is one
	 */
	bas_key_set(1, "\x03");
	bas_key_set(2, "\x08");
	bas_key_set(3, "\x1b");
#if CONFIG_EBASIC_BT_KEYBOARD
	bas_key_set(4, "BTKEYB\r");
	bas_hint("F4 (START): pair a Bluetooth keyboard\n");
#else
	bas_key_set(4, "\t");
#endif
#endif
#if CONFIG_EBASIC_BT_KEYBOARD
	/* in the background: it takes a while and the console is ready */
	if (fb)
		esp_btkb_init();
#endif
	if (esp_fs_exists("autorun.bas"))
		bas_exec("RUN \"autorun\"");
	for (;;)
		bas_repl();	/* SYSTEM restarts the interpreter */
}

void app_main(void)
{
#if !CONFIG_IDF_TARGET_ESP8266 && !CONFIG_FREERTOS_UNICORE
	/* on the second core, away from Wi-Fi, lwIP and Bluetooth (core 0):
	 * their packets and beacons would otherwise take the program's time
	 */
	xTaskCreatePinnedToCore(basic_task, "basic", CONFIG_EBASIC_STACK, NULL, 1, NULL,
	                        portNUM_PROCESSORS - 1);
#else
	xTaskCreate(basic_task, "basic", CONFIG_EBASIC_STACK, NULL, 1, NULL);
#endif
}

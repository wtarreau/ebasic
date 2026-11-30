/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF port: the board's buttons (espux_buttons.h: the
 * ODROID-GO's) as keys, polled by the LCD console every 20 ms. A button
 * pressed gives the bytes a terminal would send, the cross repeating
 * while held (see ../../../glue/lcdkeys.c). MENU, VOLUME, SELECT and START
 * are the function keys F1 to F4, whose text is set by main.c and
 * changed with KEY.
 */
#include "espux_buttons.h"
#include "basic.h"
#include "port_esp32.h"
#include "lcdkeys.h"

/* what each button types, in the order of enum ux_button */
static const char *const keys_map[UX_BTN_NUM] = {
	"\x1b[A", "\x1b[B", "\x1b[D", "\x1b[C",    /* the cross: arrows */
	"\r", " ",                                 /* A: Enter, B: space */
	"\x1bOR", "\x1bOS",                        /* SELECT: F3, START: F4 */
	"\x1bOP", "\x1bOQ",                        /* MENU: F1, VOLUME: F2 */
};

static struct lcdkeys keys = LCDKEYS_INIT(keys_map, UX_BTN_NUM, 0xf, ux_buttons_read);

/* the next byte typed with the buttons, <0 if none */
int esp_buttons_key(void)
{
	return lcdkeys_next(&keys);
}

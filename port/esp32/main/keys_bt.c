/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF port: BTKEYB, over espux's Bluetooth keyboard
 * (espux_btkb.h, the ESP32 only). BTKEYB looks for a keyboard in pairing
 * mode and pairs with the nearest one; afterwards it reconnects by
 * itself, at startup or when a key is pressed on it. BTKEYB DROP forgets
 * the keyboard, BTKEYB UNLOAD stops Bluetooth until the next reset,
 * giving its memory (several tens of kB) to Wi-Fi or others.
 */
#include <stdio.h>
#include <string.h>
#include "sdkconfig.h"
#include "espux_btkb.h"
#include "basic.h"
#include "port_esp32.h"

#if CONFIG_EBASIC_BT_KEYBOARD

static void say(const char *s)
{
	bas_print_utf8(s, strlen(s));
}

static int brk(void *arg)
{
	return bas_break();
}

/* pairing's progress */
static void pair_cb(void *arg, enum ux_btkb_event ev, const char *info)
{
	char buf[64];

	if (ev == UX_BTKB_FOUND)
		snprintf(buf, sizeof(buf), "Pairing with %s\r\n", *info ? info : "a keyboard");
	else
		snprintf(buf, sizeof(buf), "Type %s then Enter on the keyboard\r\n", info);
	say(buf);
}

/* BTKEYB pairs with the nearest keyboard in pairing mode, BTKEYB DROP
 * forgets it, BTKEYB UNLOAD stops Bluetooth; BTKEYB returns -1 when a
 * keyboard is connected
 */
void esp_btkb_x(int func)
{
	char buf[64];
	long freed;
	ux_err_t e;
	int i;

	if (func) {
		bas_ret_int(ux_btkb_connected() ? -1 : 0);
		return;
	}
	if (!ux_btkb_loaded()) {
		say("Bluetooth was unloaded, RESET to use it again\r\n");
		bas_error(68);
	}
	if (!bas_arg_end()) {
		/* a bare word, or a string as in older programs */
		if (!bas_arg_word(buf, sizeof(buf))) {
			bas_arg_str(buf, sizeof(buf));
			for (i = 0; buf[i]; i++)
				if (buf[i] >= 'a' && buf[i] <= 'z')
					buf[i] -= 32;
		}
		if (!strcmp(buf, "DROP"))
			ux_btkb_forget();
		else if (!strcmp(buf, "UNLOAD")) {
			if (ux_btkb_unload(&freed) != UX_OK)
				bas_error(68);
			snprintf(buf, sizeof(buf), "Bluetooth unloaded until RESET, %ld kB freed\r\n",
			         freed >> 10);
			say(buf);
		} else
			bas_error(5);
		return;
	}
	say("Looking for keyboards in pairing mode...\r\n");
	e = ux_btkb_pair(pair_cb, NULL, brk, NULL);
	switch (e) {
	case UX_OK:
		say("Keyboard connected\r\n");
		break;
	case UX_ENOENT:
		say("No keyboard found\r\n");
		break;
	case UX_EIO:
		say("Pairing failed\r\n");
		break;
	case UX_ETIMEOUT:
		say("No connection\r\n");
		break;
	case UX_EINTR:
		break;
	default:
		bas_error(68);
	}
}

#endif

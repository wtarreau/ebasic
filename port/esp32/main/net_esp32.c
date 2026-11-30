/* SPDX-License-Identifier: MIT */
/*
 * ebasic - what the shared networking (../../../glue/net_espux.c) asks from
 * the ESP32 port: the memory Wi-Fi needs, when it is missing.
 */
#include <stdio.h>
#include <string.h>
#include "sdkconfig.h"
#include "esp_heap_caps.h"
#include "basic.h"
#include "espux_btkb.h"
#include "espux_net.h"
#include "net_espux.h"

static void out(const char *s)
{
	bas_print(s, strlen(s));
}

void net_nomem(void)
{
	char l[96];

	snprintf(l, sizeof(l), "Wi-Fi needs about %u kB of RAM: %u kB free, %u kB in one block\n",
	         (unsigned)ux_wifi_need() >> 10,
	         (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) >> 10,
	         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) >> 10);
	out(l);
#if CONFIG_EBASIC_BT_KEYBOARD
	if (ux_btkb_loaded())
		out("BTKEYB UNLOAD frees Bluetooth's memory until RESET\n");
#endif
}

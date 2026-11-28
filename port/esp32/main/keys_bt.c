/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP-IDF port: a Bluetooth Classic keyboard as keys for the LCD
 * console (ESP32 only, the other chips only have BLE). BTKEYB looks for a
 * keyboard in pairing mode and pairs with the nearest one; afterwards it
 * reconnects by itself, at startup or when a key is pressed on it. The
 * keyboard's reports give key positions, turned into the bytes a terminal
 * would send with the US or French layout chosen in menuconfig. Other
 * reports (e.g. a touchpad) are ignored. BTKEYB DROP forgets the
 * keyboard, BTKEYB UNLOAD stops Bluetooth until the next reset, giving
 * its memory (several tens of kB) to Wi-Fi or others.
 *
 * The Bluetooth callbacks run in their own tasks: they only fill a small
 * ring of typed bytes and a few status variables, read by the interpreter.
 */
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_bt_device.h"
#include "esp_gap_bt_api.h"
#include "esp_hidh.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "basic.h"
#include "port_esp32.h"

#if CONFIG_EBASIC_BT_KEYBOARD

#define REPEAT_DELAY  450   /* ms before a held key repeats */
#define REPEAT_RATE   35    /* ms between repeats */

/* ---- layouts: what the keys type, by HID usage, without and with
 * Shift, and with AltGr (French only)
 */

struct key3 { const char *n, *s, *a; };

/* usages 0x1e to 0x38: the digits row to '/' */
#define ROW_FIRST 0x1e
#define ROW_LAST  0x38

#if CONFIG_EBASIC_BT_LAYOUT_FR
/* the letters in the order of the US positions a..z, ',' where the US
 * layout has m
 */
static const char letters[] = "qbcdefghijkl,noparstuvzxyw";
static const struct key3 row[] = {
	{ "&", "1", NULL },  { "\xc3\xa9", "2", "~" }, { "\"", "3", "#" },
	{ "'", "4", "{" },   { "(", "5", "[" },        { "-", "6", "|" },
	{ "\xc3\xa8", "7", "`" }, { "_", "8", "\\" },   { "\xc3\xa7", "9", "^" },
	{ "\xc3\xa0", "0", "@" },
	{ "\r", "\r", NULL }, { "\x1b", "\x1b", NULL }, { "\x08", "\x08", NULL }, { "\t", "\t", NULL },
	{ " ", " ", NULL },
	{ ")", "\xc2\xb0", "]" },          /* 0x2d */
	{ "=", "+", "}" },                 /* 0x2e */
	{ "^", "\xc2\xa8", NULL },               /* 0x2f, not a dead key here */
	{ "$", "\xc2\xa3", "\xc2\xa4" },   /* 0x30 */
	{ "*", "\xc2\xb5", NULL },               /* 0x31 */
	{ "*", "\xc2\xb5", NULL },               /* 0x32, ISO keyboards */
	{ "m", "M", NULL },                      /* 0x33 */
	{ "\xc3\xb9", "%", NULL },               /* 0x34 */
	{ "\xc2\xb2", "", NULL },                /* 0x35 */
	{ ";", ".", NULL },                      /* 0x36 */
	{ ":", "/", NULL },                      /* 0x37 */
	{ "!", "\xc2\xa7", NULL },               /* 0x38 */
};
static const struct key3 iso = { "<", ">", NULL };   /* 0x64 */
static const char comma_shift[] = "?";         /* Shift on the ',' letter */
#define EURO_KEY 0x08                          /* AltGr+E */
#else
static const char letters[] = "abcdefghijklmnopqrstuvwxyz";
static const struct key3 row[] = {
	{ "1", "!", NULL }, { "2", "@", NULL }, { "3", "#", NULL }, { "4", "$", NULL }, { "5", "%", NULL },
	{ "6", "^", NULL }, { "7", "&", NULL }, { "8", "*", NULL }, { "9", "(", NULL }, { "0", ")", NULL },
	{ "\r", "\r", NULL }, { "\x1b", "\x1b", NULL }, { "\x08", "\x08", NULL }, { "\t", "\t", NULL },
	{ " ", " ", NULL },
	{ "-", "_", NULL }, { "=", "+", NULL }, { "[", "{", NULL }, { "]", "}", NULL }, { "\\", "|", NULL },
	{ "#", "~", NULL }, { ";", ":", NULL }, { "'", "\"", NULL }, { "`", "~", NULL }, { ",", "<", NULL },
	{ ".", ">", NULL }, { "/", "?", NULL },
};
static const struct key3 iso = { "\\", "|", NULL };
static const char comma_shift[] = "<";
#define EURO_KEY 0
#endif

_Static_assert(sizeof(row) / sizeof(row[0]) == ROW_LAST - ROW_FIRST + 1, "row");
_Static_assert(sizeof(letters) == 27, "letters");

/* usages 0x3a to 0x43: F1 to F10, with the text set by KEY */
static const char *const fkeys[] = {
	"\x1bOP", "\x1bOQ", "\x1bOR", "\x1bOS", "\x1b[15~", "\x1b[17~",
	"\x1b[18~", "\x1b[19~", "\x1b[20~", "\x1b[21~",
};

/* usages 0x49 to 0x52: the editing keys and arrows */
static const char *const edit[] = {
	"\x1b[2~", "\x1b[H", "\x1b[5~", "\x1b[3~", "\x1b[F", "\x1b[6~",
	"\x1b[C", "\x1b[D", "\x1b[B", "\x1b[A",
};

/* usages 0x54 to 0x63: the keypad, as with Num Lock on */
static const char keypad[] = "/*-+\r1234567890.";

enum { M_CTRL = 0x11, M_SHIFT = 0x22, M_ALTGR = 0x40 };

static char one[2];   /* a Ctrl-letter or a keypad key */

/* what usage <u> types with the modifiers <mod>, NULL for nothing */
static const char *key_str(int u, int mod, int caps)
{
	int shift = !!(mod & M_SHIFT);
	const struct key3 *k = NULL;
	int c;

	if (u >= 0x04 && u <= 0x1d) {
		c = letters[u - 0x04];
		if (c == ',')
			return shift ? comma_shift : ",";
		if (EURO_KEY && u == EURO_KEY && (mod & M_ALTGR))
			return "\xe2\x82\xac";
		if (mod & M_CTRL) {
			one[0] = c & 0x1f;
			return one;
		}
		one[0] = (shift ^ caps) ? c - 32 : c;
		return one;
	}
	if (u >= ROW_FIRST && u <= ROW_LAST)
		k = &row[u - ROW_FIRST];
	else if (u == 0x64)
		k = &iso;
	if (k) {
		if (mod & M_ALTGR)
			return k->a;
		return shift ? k->s : k->n;
	}
	if (u >= 0x3a && u <= 0x43)
		return fkeys[u - 0x3a];
	if (u >= 0x49 && u <= 0x52)
		return edit[u - 0x49];
	if (u >= 0x54 && u <= 0x63) {
		one[0] = keypad[u - 0x54];
		return one;
	}
	return NULL;
}

/* ---- typed bytes, filled by the HID task, read by the interpreter */

static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static char ring[64];
static unsigned rh, rt;               /* head (read), tail (write) */
static uint8_t last[6];               /* keys down in the last report */
static int rep_usage;                 /* key repeating, 0 if none */
static int rep_mod;                   /* the modifiers when it was pressed */
static int caps;                      /* Caps Lock */
static int64_t rep_next;              /* time of its next repeat, in us */

static void ring_put(const char *s)
{
	while (*s && rt - rh < sizeof(ring))
		ring[rt++ % sizeof(ring)] = *s++;
}

/* a keyboard report: modifiers, reserved, up to 6 keys down */
static void key_report(const uint8_t *d, int len)
{
	const char *s;
	int i, j;

	if (len < 8 || d[2] == 0x01)   /* too many keys down */
		return;
	taskENTER_CRITICAL(&lock);
	if (rep_usage && !memchr(d + 2, rep_usage, 6))
		rep_usage = 0;
	for (i = 2; i < 8; i++) {
		if (!d[i] || memchr(last, d[i], 6))
			continue;
		if (d[i] == 0x39) {        /* Caps Lock */
			caps = !caps;
			continue;
		}
		s = key_str(d[i], d[0], caps);
		if (!s || !*s)
			continue;
		ring_put(s);
		rep_usage = d[i];
		rep_mod = d[0];
		rep_next = esp_timer_get_time() + REPEAT_DELAY * 1000;
	}
	for (j = 0; j < 6; j++)
		last[j] = d[j + 2];
	taskEXIT_CRITICAL(&lock);
}

/* the next byte typed on the keyboard, <0 if none */
int esp_btkb_key(void)
{
	int64_t now;
	const char *s;
	int c = -1;

	taskENTER_CRITICAL(&lock);
	if (rh == rt && rep_usage) {
		now = esp_timer_get_time();
		if (now >= rep_next) {
			s = key_str(rep_usage, rep_mod, caps);
			if (s)
				ring_put(s);
			rep_next = now + REPEAT_RATE * 1000;
		}
	}
	if (rh != rt)
		c = (unsigned char)ring[rh++ % sizeof(ring)];
	taskEXIT_CRITICAL(&lock);
	return c;
}

/* ---- Bluetooth: pairing and connections */

#define MAX_FOUND 4

static volatile int bt_ready;          /* the stack is up */
static int bt_unloaded;                /* by BTKEYB UNLOAD, until reset */
static esp_hidh_dev_t *volatile kb;    /* the keyboard connected */

/* pairing in progress, reported to BTKEYB */
static volatile int scanning, opening, open_status, auth_status;
static volatile int pin_shown, passkey_shown;
static volatile uint32_t passkey;
static esp_bt_pin_code_t pin;   /* 4 digits */
static struct {
	esp_bd_addr_t bda;
	int rssi;
	char name[32];
} found[MAX_FOUND];
static volatile int nfound;

static void disc_result(struct disc_res_param *r)
{
	uint32_t cod = 0;
	int rssi = -127, i, n;
	char name[32] = "";
	uint8_t *p, len;

	for (i = 0; i < r->num_prop; i++) {
		esp_bt_gap_dev_prop_t *pr = &r->prop[i];

		if (pr->type == ESP_BT_GAP_DEV_PROP_COD)
			cod = *(uint32_t *)pr->val;
		else if (pr->type == ESP_BT_GAP_DEV_PROP_RSSI)
			rssi = *(int8_t *)pr->val;
		else if (pr->type == ESP_BT_GAP_DEV_PROP_BDNAME) {
			n = pr->len < (int)sizeof(name) ? pr->len : (int)sizeof(name) - 1;
			memcpy(name, pr->val, n);
			name[n] = 0;
		} else if (pr->type == ESP_BT_GAP_DEV_PROP_EIR && !name[0]) {
			p = esp_bt_gap_resolve_eir_data(pr->val, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &len);
			if (!p)
				p = esp_bt_gap_resolve_eir_data(pr->val, ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &len);
			if (p) {
				n = len < sizeof(name) ? len : sizeof(name) - 1;
				memcpy(name, p, n);
				name[n] = 0;
			}
		}
	}
	/* a peripheral (major class 5) with the keyboard bit */
	if (esp_bt_gap_get_cod_major_dev(cod) != ESP_BT_COD_MAJOR_DEV_PERIPHERAL ||
	    !(esp_bt_gap_get_cod_minor_dev(cod) & 0x10))
		return;
	for (i = 0; i < nfound && memcmp(found[i].bda, r->bda, 6); i++)
		;
	if (i == MAX_FOUND)
		return;
	if (i == nfound) {
		memcpy(found[i].bda, r->bda, 6);
		found[i].name[0] = 0;
		nfound = i + 1;
	}
	found[i].rssi = rssi;
	if (name[0])
		strcpy(found[i].name, name);
}

static void gap_cb(esp_bt_gap_cb_event_t ev, esp_bt_gap_cb_param_t *p)
{
	switch (ev) {
	case ESP_BT_GAP_DISC_RES_EVT:
		disc_result(&p->disc_res);
		break;
	case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:
		if (p->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED)
			scanning = 0;
		break;
	case ESP_BT_GAP_PIN_REQ_EVT:
		/* legacy pairing: the same PIN is then typed on the keyboard */
		esp_bt_gap_pin_reply(p->pin_req.bda, true, 4, pin);
		pin_shown = 1;
		break;
	case ESP_BT_GAP_KEY_NOTIF_EVT:
		/* secure simple pairing: the passkey is typed on the keyboard */
		passkey = p->key_notif.passkey;
		passkey_shown = 1;
		break;
	case ESP_BT_GAP_CFM_REQ_EVT:
		esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda, true);
		break;
	case ESP_BT_GAP_AUTH_CMPL_EVT:
		auth_status = p->auth_cmpl.stat == ESP_BT_STATUS_SUCCESS ? 1 : -1;
		break;
	default:
		break;
	}
}

static void hidh_cb(void *arg, esp_event_base_t base, int32_t id, void *data)
{
	esp_hidh_event_data_t *p = data;

	switch ((esp_hidh_event_t)id) {
	case ESP_HIDH_OPEN_EVENT:
		if (p->open.status == ESP_OK)
			kb = p->open.dev;
		if (opening) {
			open_status = p->open.status == ESP_OK ? 1 : -1;
			opening = 0;
		}
		break;
	case ESP_HIDH_INPUT_EVENT:
		if (p->input.usage == ESP_HID_USAGE_KEYBOARD)
			key_report(p->input.data, p->input.length);
		break;
	case ESP_HIDH_START_EVENT:
		/* esp_hidh_init() returns before the HID host is enabled: the
		 * keyboard paired is reconnected only now, else "HH has not
		 * been initiated"
		 */
		if (p->start.status == ESP_OK) {
			esp_bd_addr_t bda;
			int n = 1;

			bt_ready = 1;
			if (esp_bt_gap_get_bond_device_list(&n, &bda) == ESP_OK && n > 0)
				esp_hidh_dev_open(bda, ESP_HID_TRANSPORT_BT, 0);
		}
		break;
	case ESP_HIDH_CLOSE_EVENT:
		if (p->close.dev == kb) {
			kb = NULL;
			taskENTER_CRITICAL(&lock);
			memset(last, 0, sizeof(last));
			rep_usage = 0;
			taskEXIT_CRITICAL(&lock);
		}
		break;
	default:
		break;
	}
}

/* brings the stack up; the keyboard paired is reconnected once the HID
 * host has started (ESP_HIDH_START_EVENT), and also accepted when it
 * connects by itself
 */
static void bt_task(void *arg)
{
	esp_bt_controller_config_t cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
	esp_hidh_config_t hcfg = { .callback = hidh_cb, .event_stack_size = 3072 };
	esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_OUT;
	esp_bt_pin_code_t none = { 0 };

	/* the pairings are kept in the "nvs" partition (the launcher's one
	 * on the ODROID-GO, never erased here)
	 */
	/* a keyboard switched off fails to reconnect at startup: told on the
	 * UART, this would only garble the console
	 */
	esp_log_level_set("BT_HIDH", ESP_LOG_NONE);
	if (nvs_flash_init() != ESP_OK ||
	    esp_bt_controller_mem_release(ESP_BT_MODE_BLE) != ESP_OK ||
	    esp_bt_controller_init(&cfg) != ESP_OK ||
	    esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT) != ESP_OK ||
	    esp_bluedroid_init() != ESP_OK || esp_bluedroid_enable() != ESP_OK ||
	    esp_bt_gap_register_callback(gap_cb) != ESP_OK ||
	    esp_hidh_init(&hcfg) != ESP_OK)
		goto out;
	esp_bt_gap_set_device_name("ebasic");
	esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &iocap, sizeof(iocap));
	esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_VARIABLE, 0, none);
	esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);
out:
	vTaskDelete(NULL);
}

void esp_btkb_init(void)
{
	xTaskCreate(bt_task, "bt_init", 4096, NULL, 5, NULL);
}

static void forget(void)
{
	esp_bd_addr_t list[4];
	int n = 4, i;

	if (kb)
		esp_hidh_dev_close(kb);
	if (esp_bt_gap_get_bond_device_list(&n, list) == ESP_OK)
		for (i = 0; i < n; i++)
			esp_bt_gap_remove_bond_device(list[i]);
}

static void say(const char *s)
{
	bas_print_utf8(s, strlen(s));
}

/* waits while <*flag> is set, for at most <ms>; 0 on Break */
static int wait_while(volatile int *flag, int ms)
{
	while (*flag && ms > 0) {
		if (bas_break())
			return 0;
		vTaskDelay(pdMS_TO_TICKS(50));
		ms -= 50;
	}
	return 1;
}

/* 1 while Bluetooth holds its memory */
int esp_btkb_loaded(void)
{
	return !bt_unloaded;
}

/* the whole stack stopped and its memory freed, the controller's static
 * part too: it cannot start again before a reset
 */
static void unload(void)
{
	char buf[64];
	size_t before = heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
	int i;

	if (kb)
		esp_hidh_dev_close(kb);
	for (i = 0; kb && i < 40; i++)
		vTaskDelay(pdMS_TO_TICKS(50));
	bt_ready = 0;
	bt_unloaded = 1;
	esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);
	esp_hidh_deinit();
	esp_bluedroid_disable();
	esp_bluedroid_deinit();
	esp_bt_controller_disable();
	esp_bt_controller_deinit();
	esp_bt_controller_mem_release(ESP_BT_MODE_BTDM);
	snprintf(buf, sizeof(buf), "Bluetooth unloaded until RESET, %u kB freed\r\n",
	         (unsigned)((heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) - before) >> 10));
	say(buf);
}

/* BTKEYB pairs with the nearest keyboard in pairing mode, BTKEYB DROP
 * forgets it, BTKEYB UNLOAD stops Bluetooth; BTKEYB returns -1 when a
 * keyboard is connected
 */
void esp_btkb_x(int func)
{
	char buf[48];
	int i, best;

	if (func) {
		bas_ret_int(kb ? -1 : 0);
		return;
	}
	if (bt_unloaded) {
		say("Bluetooth was unloaded, RESET to use it again\r\n");
		bas_error(68);
	}
	/* START may be pressed at once: the stack takes a moment to start */
	for (i = 0; !bt_ready && i < 100 && !bas_break(); i++)
		vTaskDelay(pdMS_TO_TICKS(50));
	if (!bt_ready)
		bas_error(68);
	if (!bas_arg_end()) {
		/* a bare word, or a string as in older programs */
		if (!bas_arg_word(buf, sizeof(buf))) {
			bas_arg_str(buf, sizeof(buf));
			for (i = 0; buf[i]; i++)
				if (buf[i] >= 'a' && buf[i] <= 'z')
					buf[i] -= 32;
		}
		if (!strcmp(buf, "DROP"))
			forget();
		else if (!strcmp(buf, "UNLOAD"))
			unload();
		else
			bas_error(5);
		return;
	}

	say("Looking for keyboards in pairing mode...\r\n");
	nfound = 0;
	scanning = 1;
	if (esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 8, 0) != ESP_OK)
		bas_error(68);
	if (!wait_while(&scanning, 15000)) {
		esp_bt_gap_cancel_discovery();
		return;
	}
	if (!nfound) {
		say("No keyboard found\r\n");
		return;
	}
	for (best = 0, i = 1; i < nfound; i++)
		if (found[i].rssi > found[best].rssi)
			best = i;
	snprintf(buf, sizeof(buf), "Pairing with %s\r\n",
	         found[best].name[0] ? found[best].name : "a keyboard");
	say(buf);

	forget();
	snprintf(buf, sizeof(buf), "%04u", (unsigned)(esp_random() % 10000));
	memcpy(pin, buf, 4);
	pin_shown = passkey_shown = 0;
	auth_status = open_status = 0;
	opening = 1;
	if (!esp_hidh_dev_open(found[best].bda, ESP_HID_TRANSPORT_BT, 0)) {
		opening = 0;
		bas_error(68);
	}
	for (i = 0; opening && i < 60000; i += 50) {
		if (bas_break())
			return;
		if (pin_shown == 1 || passkey_shown == 1) {
			if (pin_shown == 1)
				snprintf(buf, sizeof(buf), "Type %.4s then Enter on the keyboard\r\n", (char *)pin);
			else
				snprintf(buf, sizeof(buf), "Type %06u then Enter on the keyboard\r\n",
				         (unsigned)passkey);
			say(buf);
			pin_shown = passkey_shown = 2;
		}
		vTaskDelay(pdMS_TO_TICKS(50));
	}
	if (open_status == 1)
		say("Keyboard connected\r\n");
	else
		say(auth_status < 0 ? "Pairing failed\r\n" : "No connection\r\n");
}

#endif

/* SPDX-License-Identifier: MIT */
/*
 * ebasic - ESP32 networking (CONFIG_EBASIC_WIFI): TCP for the core's
 * LISTEN and HTTP statements over lwIP's sockets, and the Wi-Fi station:
 *
 *   WIFI                         shows the network and the address
 *   WIFI CONNECT [ssid$ [, key$]]  joins a network (alone: the saved one)
 *   WIFI OFF                     leaves it (it stays saved)
 *   WIFI SCAN                    lists the networks around
 *   WIFI$                        the address, "" when not connected
 *
 * Nothing starts at boot: Wi-Fi takes RAM (about 50 kB), which the
 * Bluetooth keyboard also needs, and joins only when asked. The network
 * given to WIFI CONNECT is saved in NVS by the Wi-Fi driver itself, and
 * joined again after a loss until WIFI OFF.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#if CONFIG_EBASIC_QEMU_ETH
#include "esp_eth.h"
#endif
#include "basic.h"
#include "bas_port.h"
#include "port_esp32.h"
#include "espux_btkb.h"

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

/* ---- TCP ---- */

static int net_up;      /* lwIP and the event loop, which stay */

static int wait_fd(int fd, int ms)
{
	struct timeval tv = { ms / 1000, ms % 1000 * 1000 };
	fd_set rd;

	FD_ZERO(&rd);
	FD_SET(fd, &rd);
	return select(fd + 1, &rd, NULL, NULL, ms < 0 ? NULL : &tv);
}

int port_tcp_connect(const char *host, int port)
{
	struct addrinfo hints, *ai, *a;
	char ps[8];
	int s = -1;

	/* lwIP's task only exists once WIFI started it: without it, any
	 * call asserts (reboots)
	 */
	if (!net_up)
		return -1;
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	snprintf(ps, sizeof(ps), "%d", port);
	if (getaddrinfo(host, ps, &hints, &ai) || !ai)
		return -1;
	for (a = ai; a; a = a->ai_next) {
		s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
		if (s < 0)
			continue;
		if (!connect(s, a->ai_addr, a->ai_addrlen))
			break;
		close(s);
		s = -1;
	}
	freeaddrinfo(ai);
	return s;
}

int port_tcp_listen(int port)
{
	struct sockaddr_in sa;
	int one = 1, s;

	if (!net_up)
		return -1;
	s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0)
		return -1;
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_port = htons(port);
	if (bind(s, (struct sockaddr *)&sa, sizeof(sa)) || listen(s, 2)) {
		close(s);
		return -1;
	}
	return s;
}

int port_tcp_accept(int lsn, char *peer, int peerlen)
{
	struct sockaddr_in sa;
	socklen_t sl = sizeof(sa);
	int s;

	if (wait_fd(lsn, 0) <= 0)
		return -1;
	s = accept(lsn, (struct sockaddr *)&sa, &sl);
	if (s >= 0 && peer)
		snprintf(peer, peerlen, "%s:%u", inet_ntoa(sa.sin_addr), (unsigned)ntohs(sa.sin_port));
	return s;
}

int port_tcp_read(int h, void *buf, int len, int ms)
{
	int n = wait_fd(h, ms);

	if (n == 0)
		return BAS_TIMEOUT;
	if (n < 0)
		return -1;
	return recv(h, buf, len, 0);
}

int port_tcp_write(int h, const void *buf, int len)
{
	const char *p = buf;
	int done = 0, n;

	while (done < len) {
		n = send(h, p + done, len - done, MSG_NOSIGNAL);
		if (n <= 0)
			return -1;
		done += n;
	}
	return done;
}

void port_tcp_close(int h)
{
	close(h);
}

/* ---- Wi-Fi ---- */

#define GOT_IP BIT0

static EventGroupHandle_t wifi_ev;
static esp_netif_t *wifi_if;

/* heap taken by Wi-Fi, measured on ESP32: 10 kB for lwIP and the event
 * loop, 25 kB (a 20 kB block among them) for esp_wifi_init(), 10 to 15
 * kB for esp_wifi_start() and traffic. A failure halfway does not give
 * everything back, and starves other tasks meanwhile: it is checked
 * first.
 */
#if CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP
/* with PSRAM taking its buffers, esp_wifi_init() needs 18 kB inside */
#define WIFI_NEED   (30 * 1024)
#define WIFI_BLOCK  (12 * 1024)
#else
#define WIFI_NEED   (40 * 1024)
#define WIFI_BLOCK  (24 * 1024)
#endif
#define NET_NEED    (10 * 1024)
static int wifi_on;     /* joins again after a loss */

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
	(void)arg, (void)data;
	if (base == IP_EVENT && (id == IP_EVENT_STA_GOT_IP || id == IP_EVENT_ETH_GOT_IP))
		xEventGroupSetBits(wifi_ev, GOT_IP);
	else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
		xEventGroupClearBits(wifi_ev, GOT_IP);
		if (wifi_on)
			esp_wifi_connect();
	}
}

/* the driver, on first use; 0 if it runs, else a BASIC error */
static int wifi_init(void)
{
	wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
	esp_err_t e;

	if (wifi_if)
		return 0;
	/* the driver reports its failures on the UART, behind the editor's
	 * back: they are told as BASIC errors instead
	 */
	esp_log_level_set("wifi", ESP_LOG_NONE);
	esp_log_level_set("wifi_init", ESP_LOG_NONE);
	esp_log_level_set("phy_init", ESP_LOG_NONE);
#if !CONFIG_EBASIC_QEMU_ETH
	if (heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) < WIFI_NEED + (net_up ? 0 : NET_NEED) ||
	    heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) < WIFI_BLOCK)
		return 7;
#endif
	/* the saved network is in the "nvs" partition (on the ODROID-GO the
	 * launcher's one, never erased here)
	 */
	e = nvs_flash_init();
	if (e != ESP_OK)
		return 68;
	if (!wifi_ev)
		wifi_ev = xEventGroupCreate();
	if (!wifi_ev)
		return 7;
	esp_netif_init();
	e = esp_event_loop_create_default();
	if (e != ESP_OK && e != ESP_ERR_INVALID_STATE)
		return e == ESP_ERR_NO_MEM ? 7 : 68;
	net_up = 1;
#if CONFIG_EBASIC_QEMU_ETH
	{
		esp_netif_config_t ncfg = ESP_NETIF_DEFAULT_ETH();
		eth_mac_config_t mcfg = ETH_MAC_DEFAULT_CONFIG();
		eth_phy_config_t pcfg = ETH_PHY_DEFAULT_CONFIG();
		esp_eth_config_t ecfg = ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&mcfg),
		                                           esp_eth_phy_new_dp83848(&pcfg));
		esp_eth_handle_t eth;

		wifi_if = esp_netif_new(&ncfg);
		if (!wifi_if || esp_eth_driver_install(&ecfg, &eth) != ESP_OK)
			return 68;
		esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, wifi_event, NULL);
		esp_netif_attach(wifi_if, esp_eth_new_netif_glue(eth));
		esp_eth_start(eth);
		return 0;
	}
#endif
	wifi_if = esp_netif_create_default_wifi_sta();
	e = wifi_if ? esp_wifi_init(&cfg) : ESP_ERR_NO_MEM;
	if (e != ESP_OK) {
		if (wifi_if)
			esp_netif_destroy_default_wifi(wifi_if);
		wifi_if = NULL;
		return e == ESP_ERR_NO_MEM ? 7 : 68;
	}
	esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, wifi_event, NULL);
	esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL);
	esp_wifi_set_mode(WIFI_MODE_STA);
	return 0;
}

static void out(const char *s)
{
	bas_print(s, strlen(s));
}

/* BASIC error <e>, with the memory left when it is missing */
static void wifi_fail(int e)
{
	char l[96];

	if (e == 7) {
		snprintf(l, sizeof(l), "Wi-Fi needs about %u kB of RAM: %u kB free, %u kB in one block\n",
		         (unsigned)(WIFI_NEED + (net_up ? 0 : NET_NEED)) >> 10,
		         (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) >> 10,
		         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) >> 10);
		bas_print(l, strlen(l));
#if CONFIG_EBASIC_BT_KEYBOARD
		if (ux_btkb_loaded())
			out("BTKEYB UNLOAD frees Bluetooth's memory until RESET\n");
#endif
	}
	bas_error(e);
}

/* the driver set up and started */
static void wifi_start(void)
{
	esp_err_t e;
	int r = wifi_init();

	if (r)
		wifi_fail(r);
#if !CONFIG_EBASIC_QEMU_ETH
	e = esp_wifi_start();
	if (e != ESP_OK)
		wifi_fail(e == ESP_ERR_NO_MEM ? 7 : 68);
#else
	(void)e;
#endif
}

/* the station's address, or 0 */
static uint32_t wifi_ip(void)
{
	esp_netif_ip_info_t ip;

	if (!wifi_if || !(xEventGroupGetBits(wifi_ev) & GOT_IP) ||
	    esp_netif_get_ip_info(wifi_if, &ip) != ESP_OK)
		return 0;
	return ip.ip.addr;
}

static void ip_str(char *buf, uint32_t a)
{
	esp_ip4_addr_t ip = { a };

	snprintf(buf, 16, IPSTR, IP2STR(&ip));
}

/* waits for the address (20 s, ^C stops), then shows it */
static void wait_ip(void)
{
	char ip[16];
	int ms;

	for (ms = 0; !(xEventGroupGetBits(wifi_ev) & GOT_IP); ms += 100) {
		if (ms >= 20000) {
			/* it keeps trying: WIFI tells when it got there */
			out("No address yet, still trying\n");
			bas_error(24);
		}
		vTaskDelay(pdMS_TO_TICKS(100));
		if (bas_break())
			return;
	}
	ip_str(ip, wifi_ip());
	out("Connected, address ");
	out(ip);
	out("\n");
}

static void w_connect(void)
{
	wifi_config_t wc;

	wifi_start();
#if CONFIG_EBASIC_QEMU_ETH
	(void)wc;
	wifi_on = 1;
	wait_ip();
	return;
#endif
	esp_wifi_get_config(WIFI_IF_STA, &wc);
	if (!bas_arg_end()) {
		memset(&wc, 0, sizeof(wc));
		bas_arg_str((char *)wc.sta.ssid, sizeof(wc.sta.ssid));
		if (bas_arg_next())
			bas_arg_str((char *)wc.sta.password, sizeof(wc.sta.password));
		if (!wc.sta.ssid[0])
			bas_error(5);
	}
	if (!wc.sta.ssid[0]) {
		out("No saved network: WIFI CONNECT ssid$ [, key$]\n");
		bas_error(5);
	}
	wifi_on = 0;
	esp_wifi_disconnect();
	/* saved in NVS by the driver (WIFI_STORAGE_FLASH, the default) */
	if (esp_wifi_set_config(WIFI_IF_STA, &wc) != ESP_OK)
		bas_error(5);
	xEventGroupClearBits(wifi_ev, GOT_IP);
	wifi_on = 1;
	esp_wifi_connect();
	out("Joining ");
	out((char *)wc.sta.ssid);
	out("...\n");
	wait_ip();
}

static void w_status(void)
{
	wifi_ap_record_t ap;
	wifi_config_t wc;
	char ip[16], l[96];
	uint32_t a = wifi_ip();

	if (!wifi_if || !wifi_on) {
		out("Off\n");
		return;
	}
	if (esp_wifi_get_config(WIFI_IF_STA, &wc) != ESP_OK)
		memset(&wc, 0, sizeof(wc));
	ip_str(ip, a);
	if (a && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
		snprintf(l, sizeof(l), "Connected to %.32s, channel %d, %d dBm, address %s\n",
		         (char *)ap.ssid, ap.primary, ap.rssi, ip);
		out(l);
	} else if (a) {
		out("Connected, address ");
		out(ip);
		out("\n");
	} else {
		out("Joining ");
		out((char *)wc.sta.ssid);
		out("\n");
	}
}

static void w_scan(void)
{
	static const char *const auth[] = { "open", "WEP", "WPA", "WPA2", "WPA/WPA2", "WPA2-ent", "WPA3", "WPA2/WPA3" };
	wifi_ap_record_t *ap;
	uint16_t n = 0, i;
	char l[80];

	wifi_start();
	if (esp_wifi_scan_start(NULL, true) != ESP_OK)
		bas_error(57);
	esp_wifi_scan_get_ap_num(&n);
	if (n > 20)
		n = 20;
	ap = calloc(n ? n : 1, sizeof(*ap));
	if (!ap)
		bas_error(7);
	esp_wifi_scan_get_ap_records(&n, ap);
	for (i = 0; i < n; i++) {
		snprintf(l, sizeof(l), "%4d dBm  ch %2d  %-9s  %.32s\n", ap[i].rssi, ap[i].primary,
		         ap[i].authmode < sizeof(auth) / sizeof(auth[0]) ? auth[ap[i].authmode] : "?",
		         (char *)ap[i].ssid);
		out(l);
	}
	free(ap);
}

void esp_wifi_x(int func)
{
	char w[8];

	if (func)
		bas_error(2);
	if (bas_arg_end()) {
		w_status();
		return;
	}
	if (!bas_arg_word(w, sizeof(w)))
		bas_error(2);
	if (!strcmp(w, "CONNECT"))
		w_connect();
	else if (!strcmp(w, "SCAN") && bas_arg_end())
		w_scan();
	else if (!strcmp(w, "OFF") && bas_arg_end()) {
		/* the network stays saved for WIFI CONNECT */
		wifi_on = 0;
		if (wifi_if) {
			esp_wifi_disconnect();
			esp_wifi_stop();
			xEventGroupClearBits(wifi_ev, GOT_IP);
		}
	} else
		bas_error(2);
}

/* WIFI$: the address, "" without one */
void esp_wifi_ip_x(int func)
{
	char ip[16] = "";
	uint32_t a;

	if (!func)
		bas_error(2);
	a = wifi_ip();
	if (a)
		ip_str(ip, a);
	bas_ret_str(ip, strlen(ip));
}

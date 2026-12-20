/* SPDX-License-Identifier: MIT */
/*
 * ebasic - networking over espux's sockets (espux_sock.h) and network
 * setup (espux_net.h), shared by the ESP32 port (CONFIG_EBASIC_WIFI) and the
 * Wio Terminal's (make NET=1, the sockets of its RTL8720DN): TCP for the
 * core's LISTEN and HTTP statements, and the Wi-Fi station:
 *
 *   WIFI                         shows the network, the address, the MAC
 *   WIFI CONNECT [ssid$ [, key$]]  joins a network (alone: the saved one)
 *   WIFI OFF                     leaves it (it stays saved)
 *   WIFI SCAN                    lists the networks around
 *   WIFI$                        the address, "" when not connected
 *   NTP                          the time server, the clock set or not
 *   NTP UPDATE                   the clock asked again, waiting (15 s)
 *   NTP server$ | OFF            another time server, or none
 *
 * Nothing starts at boot: Wi-Fi takes RAM (about 50 kB on the ESP32,
 * which the Bluetooth keyboard also needs), and joins only when asked.
 * The network given to WIFI CONNECT is saved (the ESP32's Wi-Fi driver
 * keeps it in NVS, the Wio until reset), and joined again after a loss
 * until WIFI OFF. Once joined, the clock is set by SNTP, from
 * NET_NTP_SERVER until NTP changes it.
 *
 * The port gives (net_espux.h): NET_NTP_SERVER, net_nomem() which tells
 * what memory is missing, and NET_QEMU_ETH for QEMU's Ethernet.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "basic.h"
#include "bas_port.h"
#include "espux_net.h"
#include "espux_sock.h"
#include "net_espux.h"

/* ---- TCP: espux's sockets ---- */

static int net_up;      /* lwIP and the event loop, which stay */
static char ntp_name[64] = NET_NTP_SERVER;      /* "" for none */

/* lwIP's task only exists once WIFI started it: without it, any call
 * asserts (reboots)
 */
int port_tcp_connect(const char *host, int port)
{
	int s;

	if (!net_up)
		return -1;
	s = ux_tcp_connect(host, port);
	return s < 0 ? -1 : s;
}

int port_tcp_listen(int port)
{
	int s;

	if (!net_up)
		return -1;
	s = ux_tcp_listen(port);
	return s < 0 ? -1 : s;
}

/* polls: a pending connection or -1 */
int port_tcp_accept(int lsn, char *peer, int peerlen)
{
	int s = ux_tcp_accept(lsn, 0, peer, peerlen);

	return s < 0 ? -1 : s;
}

int port_tcp_read(int h, void *buf, int len, int ms)
{
	int n = ux_sock_recv(h, buf, len, ms);

	return n == UX_ETIMEOUT ? BAS_TIMEOUT : n < 0 ? -1 : n;
}

int port_tcp_write(int h, const void *buf, int len)
{
	return ux_sock_send(h, buf, len) == len ? len : -1;
}

void port_tcp_close(int h)
{
	ux_sock_close(h);
}

/* ---- Wi-Fi ---- */

static void out(const char *s)
{
	bas_print(s, strlen(s));
}

/* espux's error as a BASIC one, with the memory left when it is missing */
static void wifi_check(ux_err_t e)
{
	switch (e) {
	case UX_OK:
		return;
	case UX_ENOMEM:
		net_nomem();
		bas_error(7);
	case UX_EINVAL:
		bas_error(5);
	default:
		bas_error(68);
	}
}

/* the station started (QEMU's Ethernet instead with NET_QEMU_ETH),
 * the clock asked once there is an address
 */
static void wifi_start(void)
{
#if NET_QEMU_ETH
	wifi_check(ux_eth_qemu_start());
#else
	wifi_check(ux_wifi_start());
#endif
	if (*ntp_name && !ux_ntp_server())
		ux_ntp_start(ntp_name);
	net_up = 1;
}

static int net_break(void *arg)
{
	(void)arg;
	return bas_break();
}

/* waits for the address (20 s, ^C stops), then shows it */
static void wait_ip(void)
{
	char ip[16];

	switch (ux_net_wait(20000, net_break, NULL)) {
	case UX_OK:
		out("Connected, address ");
		out(ux_ip_str(ip, ux_net_ip(0)));
		out("\n");
		return;
	case UX_ETIMEOUT:
		/* it keeps trying: WIFI tells when it got there */
		out("No address yet, still trying\n");
		bas_error(24);
	default:
		return;
	}
}

static int eth_on;      /* QEMU's Ethernet, between WIFI CONNECT and OFF */

static void w_connect(void)
{
	char ssid[33], key[65] = "";
	struct ux_wifi_info i;
	ux_err_t e;

	wifi_start();
#if NET_QEMU_ETH
	(void)ssid, (void)key, (void)i, (void)e;
	eth_on = 1;
	wait_ip();
	return;
#endif
	if (!bas_arg_end()) {
		bas_arg_str(ssid, sizeof(ssid));
		if (bas_arg_next())
			bas_arg_str(key, sizeof(key));
		/* WIFI CONNECT "ssid" "key", as in a shell: the comma missing */
		if (!bas_arg_end())
			bas_error(2);
		e = ux_wifi_join(ssid, key);
	} else
		e = ux_wifi_join(NULL, NULL);
	if (e == UX_ENOENT) {
		out("No saved network: WIFI CONNECT ssid$ [, key$]\n");
		bas_error(5);
	}
	wifi_check(e);
	ux_wifi_info(&i);
	out("Joining ");
	out(i.ssid);
	out("...\n");
	wait_ip();
}

static void w_status(void)
{
	struct ux_wifi_info i;
	char ip[16], l[96];
	unsigned char m[6];
	uint32_t a = ux_net_ip(0);

#if NET_QEMU_ETH
	memset(&i, 0, sizeof(i));
	i.on = eth_on;
#else
	if (ux_wifi_info(&i) != UX_OK)
		i.on = 0;
#endif
	ux_ip_str(ip, a);
	if (!i.on)
		snprintf(l, sizeof(l), "Off");
	else if (a && i.connected)
		snprintf(l, sizeof(l), "Connected to %.32s, channel %d, %d dBm, address %s",
		         i.ssid, i.channel, i.rssi, ip);
	else if (a)
		snprintf(l, sizeof(l), "Connected, address %s", ip);
	else
		snprintf(l, sizeof(l), "Joining %.32s", i.ssid);
	out(l);
	/* the board's MAC address, also when off: to tell it on the network
	 * (the Wio knows it once Wi-Fi started)
	 */
	if (ux_wifi_mac(m) == UX_OK) {
		snprintf(l, sizeof(l), ", MAC %02x:%02x:%02x:%02x:%02x:%02x",
		         m[0], m[1], m[2], m[3], m[4], m[5]);
		out(l);
	}
	out("\n");
}

static void w_scan(void)
{
	struct ux_wifi_ap *ap;
	char l[80];
	int n, i;

	wifi_start();
	ap = calloc(20, sizeof(*ap));
	if (!ap)
		bas_error(7);
	n = ux_wifi_scan(ap, 20);
	for (i = 0; i < n; i++) {
		snprintf(l, sizeof(l), "%4d dBm  ch %2d  %-9s  %.32s\n", ap[i].rssi, ap[i].channel,
		         ap[i].auth, ap[i].ssid);
		out(l);
	}
	free(ap);
	if (n < 0)
		bas_error(57);
}

void net_wifi_x(int func)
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
		eth_on = 0;
		ux_wifi_stop();
	} else
		bas_error(2);
}

/* WIFI$: the address, "" without one */
void net_wifi_ip_x(int func)
{
	char ip[16] = "";
	uint32_t a;

	if (!func)
		bas_error(2);
	a = ux_net_ip(0);
#if NET_QEMU_ETH
	if (!eth_on)
		a = 0;
#endif
	if (a)
		ux_ip_str(ip, a);
	bas_ret_str(ip, strlen(ip));
}

/* NTP: the time server and whether the clock is set; NTP UPDATE asks
 * it again and waits for the answer; NTP server$ another one, NTP OFF
 * none. SNTP only runs once WIFI started lwIP: until then the name is
 * kept for it.
 */
void net_ntp_x(int func)
{
	char w[8], l[96];

	if (func)
		bas_error(2);
	if (bas_arg_end()) {
		if (!*ntp_name)
			snprintf(l, sizeof(l), "Off\n");
		else
			snprintf(l, sizeof(l), "%s, %s\n", ntp_name,
			         ux_time_set() ? "clock set" : "clock not set yet");
		out(l);
		return;
	}
	if (bas_arg_word(w, sizeof(w))) {
		if (!bas_arg_end())
			bas_error(2);
		if (!strcmp(w, "OFF")) {
			*ntp_name = 0;
			if (net_up)
				ux_ntp_stop();
			return;
		}
		if (strcmp(w, "UPDATE"))
			bas_error(2);
		/* no server, or no address: "Device unavailable" */
		if (!*ntp_name || !net_up)
			bas_error(68);
		switch (ux_ntp_sync(15000, net_break, NULL)) {
		case UX_OK:
			return;
		case UX_ETIMEOUT:
			bas_error(24);
		default:
			bas_error(68);
		}
	}
	bas_arg_str(l, sizeof(l));
	if (!*l || strlen(l) >= sizeof(ntp_name))
		bas_error(5);
	strcpy(ntp_name, l);
	if (net_up)
		wifi_check(ux_ntp_start(ntp_name));
}

/* SPDX-License-Identifier: MIT */
/*
 * ebasic - networking over lwIP's sockets and espux's network setup
 * (espux_net.h), shared by the ESP32 port (CONFIG_EBASIC_WIFI) and the
 * Wio Terminal's (make NET=1, the sockets of its RTL8720DN): TCP for the
 * core's LISTEN and HTTP statements, and the Wi-Fi station:
 *
 *   WIFI                         shows the network and the address
 *   WIFI CONNECT [ssid$ [, key$]]  joins a network (alone: the saved one)
 *   WIFI OFF                     leaves it (it stays saved)
 *   WIFI SCAN                    lists the networks around
 *   WIFI$                        the address, "" when not connected
 *
 * Nothing starts at boot: Wi-Fi takes RAM (about 50 kB on the ESP32,
 * which the Bluetooth keyboard also needs), and joins only when asked.
 * The network given to WIFI CONNECT is saved (the ESP32's Wi-Fi driver
 * keeps it in NVS, the Wio until reset), and joined again after a loss
 * until WIFI OFF. Once joined, the clock is set by SNTP.
 *
 * The port gives (net_lwip.h): NET_NTP_SERVER, net_nomem() which tells
 * what memory is missing, and NET_QEMU_ETH for QEMU's Ethernet.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "basic.h"
#include "bas_port.h"
#include "espux_net.h"
#include "net_lwip.h"

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

/* the Wio's RTL8720DN (Seeed's rpcUnified) has lwIP's select() under its
 * own name, and no getaddrinfo()
 */
#ifdef UX_WIO
#define net_select lwip_select
#else
#define net_select select
#endif

/* ---- TCP ---- */

static int net_up;      /* lwIP and the event loop, which stay */

static int wait_fd(int fd, int ms)
{
	struct timeval tv = { ms / 1000, ms % 1000 * 1000 };
	fd_set rd;

	FD_ZERO(&rd);
	FD_SET(fd, &rd);
	return net_select(fd + 1, &rd, NULL, NULL, ms < 0 ? NULL : &tv);
}

#ifdef UX_WIO
/* a dotted address (rpcUnified has no inet_aton()); 0 if not one */
static int dotted(const char *s, struct in_addr *a)
{
	unsigned char b[4];
	int i, v;

	for (i = 0; i < 4; i++) {
		if (*s < '0' || *s > '9')
			return 0;
		for (v = 0; *s >= '0' && *s <= '9'; s++)
			if ((v = v * 10 + *s - '0') > 255)
				return 0;
		b[i] = v;
		if (i < 3 && *s++ != '.')
			return 0;
	}
	if (*s)
		return 0;
	memcpy(a, b, 4);
	return 1;
}

int port_tcp_connect(const char *host, int port)
{
	struct sockaddr_in sa;
	struct hostent *he;
	int s;

	if (!net_up)
		return -1;
	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_port = htons(port);
	if (!dotted(host, &sa.sin_addr)) {
		he = gethostbyname(host);
		if (!he || !he->h_addr_list[0])
			return -1;
		memcpy(&sa.sin_addr, he->h_addr_list[0], sizeof(sa.sin_addr));
	}
	s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0)
		return -1;
	if (connect(s, (struct sockaddr *)&sa, sizeof(sa))) {
		close(s);
		return -1;
	}
	return s;
}
#else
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
#endif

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
	if (*NET_NTP_SERVER && !ux_ntp_server())
		ux_ntp_start(NET_NTP_SERVER);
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
	uint32_t a = ux_net_ip(0);

#if NET_QEMU_ETH
	memset(&i, 0, sizeof(i));
	i.on = eth_on;
#else
	if (ux_wifi_info(&i) != UX_OK)
		i.on = 0;
#endif
	if (!i.on) {
		out("Off\n");
		return;
	}
	ux_ip_str(ip, a);
	if (a && i.connected) {
		snprintf(l, sizeof(l), "Connected to %.32s, channel %d, %d dBm, address %s\n",
		         i.ssid, i.channel, i.rssi, ip);
		out(l);
	} else if (a) {
		out("Connected, address ");
		out(ip);
		out("\n");
	} else {
		out("Joining ");
		out(i.ssid);
		out("\n");
	}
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

/* SPDX-License-Identifier: MIT */
/*
 * ebasic - networking shared by the ports with lwIP's sockets, see
 * glue/net_espux.c. The port defines NET_NTP_SERVER ("" for none) and,
 * QEMU's Ethernet, NET_QEMU_ETH=1, before including this file in its
 * build (compiler flags), and gives net_nomem().
 */
#ifndef NET_ESPUX_H
#define NET_ESPUX_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef NET_NTP_SERVER
#define NET_NTP_SERVER "pool.ntp.org"
#endif
#ifndef NET_QEMU_ETH
#define NET_QEMU_ETH 0
#endif

/* WIFI, WIFI$ and NTP, for the port's table of statements */
void net_wifi_x(int func);
void net_wifi_ip_x(int func);
void net_ntp_x(int func);

/* from the port: writes how much memory Wi-Fi needs and what is left,
 * before the "Out of memory" error
 */
void net_nomem(void);

#ifdef __cplusplus
}
#endif

#endif

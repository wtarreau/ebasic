/* SPDX-License-Identifier: MIT */
/* with NET=1: LISTEN, HTTP and WIFI, the code shared with the ESP32 port
 * (port/net), found through the include path set by the Makefile
 */
#if BAS_NET
#include "net_lwip.c"
#endif

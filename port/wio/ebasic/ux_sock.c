/* SPDX-License-Identifier: MIT */
/* with NET=1: espux's sockets over the RTL8720DN's lwIP (<espux>/net/lwip).
 * The Arduino tools look for the library of lwIP's headers (rpcUnified) in the
 * files' order: this one comes after ux_net.cpp, which names it.
 */
#if BAS_NET
#include "sock_lwip.c"
#endif

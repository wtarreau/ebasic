/* SPDX-License-Identifier: MIT */
#ifndef PORT_UNIX_H
#define PORT_UNIX_H

#include "compat.h"
#include "basic.h"

struct ustream {
	int in, out, tty, raw, telnet, tstate;
	struct termios saved;
	int len, pos;
	unsigned char buf[256];
};

void ustream_init_stdio(struct ustream *u, struct bas_stream *s);
void ustream_init_telnet(struct ustream *u, struct bas_stream *s, int sock);
void ustream_mode(struct ustream *u, int raw);

/* ext_unix.c */
void unix_ext_register(void);
extern struct ustream *unix_console;

int  unix_png_write(int fd, int w, int h);

int  unix_tcp_listen(int port);
int  unix_tcp_accept(int lsock, char *peer, int peerlen);

#endif

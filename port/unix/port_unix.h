/* SPDX-License-Identifier: MIT */
#ifndef PORT_UNIX_H
#define PORT_UNIX_H

#include "compat.h"
#include "basic.h"

struct ustream {
	int in, out, tty, raw;
	struct termios saved;
	int len, pos;
	unsigned char buf[256];
};

void ustream_init_stdio(struct ustream *u, struct bas_stream *s);
void ustream_mode(struct ustream *u, int raw);

/* ext_unix.c */
void unix_ext_register(void);
extern struct ustream *unix_console;
extern struct bas_stream *unix_console_s;   /* the console at startup */

int  unix_png_write(int fd, const void *fb, int w, int h);

#endif

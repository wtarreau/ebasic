/* SPDX-License-Identifier: MIT */
/*
 * ebasic - the interface a port must provide. Nothing else from the
 * platform is used by the core besides memcpy/memmove/memset/memcmp.
 */
#ifndef BAS_PORT_H
#define BAS_PORT_H

#include "bas_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BAS_EOF      (-1)
#define BAS_TIMEOUT  (-2)

/* stream control operations, see struct bas_stream's ctl() */
enum {
	BAS_CTL_GET_SPEED = 1,    /* *val = current speed in bauds */
	BAS_CTL_SET_SPEED,        /* sets speed *val */
	BAS_CTL_BINARY,           /* *val != 0: bytes written as they are (no
	                           * "\n" to "\r\n" by a terminal driver) */
	BAS_CTL_LOCAL_KEY,        /* *val = a byte typed on the device itself
	                           * (buttons, keyboard), or -1: what is not
	                           * read from the serial line, for Ctrl-C
	                           * during transfers on it */
};

/* stream flags */
#define BAS_STREAM_TTY   1   /* interactive VT100: screen editor, ^C polling */
#define BAS_STREAM_CRLF  2   /* translate "\n" to "\r\n" on output */
#define BAS_STREAM_CP437 4   /* shows CP437 itself (e.g. an LCD): no detection */

/* The console (UART, telnet socket, stdin/stdout...) */
struct bas_stream {
	/* returns a byte, BAS_EOF or BAS_TIMEOUT. timeout_ms < 0 waits
	 * forever, 0 only polls.
	 */
	int  (*getch)(struct bas_stream *s, int timeout_ms);
	int  (*write)(struct bas_stream *s, const void *buf, int len);
	int flags;
	void *priv;
	/* optional (may be NULL): BAS_CTL_* operations for BAUDRATE. Returns
	 * 0 on success, <0 if unsupported or invalid.
	 */
	int  (*ctl)(struct bas_stream *s, int op, long *val);
};

/* time */
unsigned long port_ms(void);              /* monotonic milliseconds */
void port_sleep_ms(unsigned long ms);
void port_yield(void);                    /* feed watchdogs, let other tasks run */

/* the wall clock for DATE$ and TIME$: seconds since 1970-01-01 00:00
 * in the local time zone (UTC if the port has none), counting from
 * 1970-01-01 at boot on a board until the network, an RTC or DATE$ /
 * TIME$ set it; port_set_time() sets it (local time), < 0 if it cannot
 */
long long port_time(void);
int port_set_time(long long t);

/* ENVIRON and ENVIRON$: the process' environment, TZ giving the zone of
 * port_time() as a POSIX rule ("CET-1CEST,M3.5.0,M10.5.0/3"); val NULL
 * or "" removes name; < 0 if it cannot be set. port_getenv() returns
 * NULL when name is not set.
 */
int port_setenv(const char *name, const char *val);
const char *port_getenv(const char *name);

/* ON PIN: the edges of pin n watched (edge 0 falling, 1 rising, 2 both),
 * 0, or < 0 if the pin cannot be; port_pin_edge() is 1 if one came since
 * it was last asked (latched: a short pulse is not missed), and forgets
 * it; port_pin_unwatch() stops. Ports without pins return -1 and 0.
 */
int  port_pin_watch(int pin, int edge);
int  port_pin_edge(int pin);
void port_pin_unwatch(int pin);

/* file system: names may contain directories separated by '/' if the
 * port supports them
 */
void *port_fs_open(const char *name, const char *mode);  /* "r", "w", "a" */
int   port_fs_read(void *f, void *buf, int len);         /* bytes read, 0 at EOF, <0 error */
int   port_fs_write(void *f, const void *buf, int len);  /* bytes written, <0 error */
long  port_fs_size(void *f);                             /* <0 if unknown */
void  port_fs_close(void *f);
int   port_fs_remove(const char *name);                  /* 0 on success */
int   port_fs_rename(const char *from, const char *to);  /* 0 on success */
int   port_fs_mkdir(const char *name);                   /* 0 on success */
int   port_fs_rmdir(const char *name);                   /* 0 if removed (empty) */
/* calls cb() for each file of directory <dir> ("" for the top), with
 * size < 0 for subdirectories; stops if cb() returns non-zero. Returns
 * <0 if <dir> cannot be listed.
 */
int   port_fs_list(const char *dir, int (*cb)(void *arg, const char *name, long size), void *arg);

#if BAS_GRAPHICS
/* the rectangle of the framebuffer (see bas_gfx()) changed since the
 * last call, to be sent to the display
 */
void  port_gfx_flush(int x, int y, int w, int h);
#endif

#if BAS_PEEKPOKE
#if BAS_NET
/* TCP for LISTEN and HTTP (BAS_NET). Handles are >= 0; host is a name or
 * a numeric address. read() waits at most <ms>: it returns the number of
 * bytes, BAS_TIMEOUT, or 0 once the connection is closed (<0 on error).
 * accept() does not wait: <0 when no client is waiting.
 */
int   port_tcp_connect(const char *host, int port);
int   port_tcp_listen(int port);
int   port_tcp_accept(int lsn, char *peer, int peerlen);
int   port_tcp_read(int h, void *buf, int len, int ms);
int   port_tcp_write(int h, const void *buf, int len);   /* <0 on error */
void  port_tcp_close(int h);
#endif
int   port_peek(unsigned long addr);                     /* <0: illegal address */
int   port_poke(unsigned long addr, int val);            /* <0: illegal address */
#endif

#ifdef __cplusplus
}
#endif

#endif

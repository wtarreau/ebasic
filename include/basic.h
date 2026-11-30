/* SPDX-License-Identifier: MIT */
/*
 * ebasic - public API.
 */
#ifndef BASIC_H
#define BASIC_H

#include "bas_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Prepares the interpreter to work in <arena> (program, variables and
 * strings, at most 65535 bytes) with console <con>. Returns <0 if the
 * arena is too small.
 */
int  bas_init(void *arena, unsigned int size, struct bas_stream *con);

/* changes the console, e.g. when a telnet client connects */
void bas_console(struct bas_stream *con);

/* Changes the console to <con> without clearing either screen, e.g. to
 * move the text between a display and a serial terminal. The screen
 * editor's copy of the current console is saved in <save>, the one of
 * <con> restored from <restore>, saved by a previous switch. If NULL, or
 * saved from another console, what <con> shows is kept but unknown to
 * the editor, and the text starts on its last row. Each buffer holds
 * BAS_CON_STATE bytes; <save> may be NULL.
 */
#define BAS_CON_STATE (BAS_ROWS * (BAS_COLS + 1) + 16)
void bas_console_switch(struct bas_stream *con, void *save, const void *restore);

/* sets the text typed by function key n (1 to 10), as KEY n, s$ does:
 * a port may change the defaults after bas_init(), e.g. for its buttons
 * sending F1 to F4 (ESC O P to ESC O S)
 */
void bas_key_set(int n, const char *s);

/* a line shown under the banner at each start, e.g. a key to press; it
 * ends with "\n" and is not copied
 */
void bas_hint(const char *s);

/* the serial line used by XRECV and XSEND when it is not the console,
 * e.g. when the text goes to a display; NULL for the console
 */
void bas_serial(struct bas_stream *s);

/* replaces the program with <len> bytes of program text */
int  bas_load(const char *text, int len);

/* runs the program as with RUN, returns when it stops */
void bas_run(void);

/* executes a direct mode line (e.g. RUN "autorun"), returns <0 on error */
int  bas_exec(const char *line);

/* the current console, which LISTEN or CONSOLE may have changed */
struct bas_stream *bas_console_cur(void);

/* with BAS_NET, for a port's CONSOLE: the output goes to the telnet
 * session (only if its client typed last when <last>); 1 if so, 0 if
 * the client did not type last, <0 without session. Whatever the
 * output, all consoles type during a session.
 */
int  bas_console_net(int last);

/* with BAS_NET: the console moves to the clients of a TCP port in turn
 * (as LISTEN, but SYSTEM then quits), for ports without other console.
 * <password> may be NULL. Returns <0 if the port cannot be used.
 */
int  bas_listen(int port, const char *password);

/* Port extensions: statements and functions added by the port, e.g. for
 * GPIOs. fn() is called with <func> set when used in an expression, in
 * which case it must return a value with bas_ret_*(). Arguments are read
 * with the bas_arg_*() functions; the parentheses around the arguments of
 * functions are handled by the interpreter. Names are in upper case and
 * end with '$' for functions returning a string. At most 62 entries.
 * kind tells HELP where to list it: a statement when left out.
 */
#define BAS_STMT 0      /* used alone: PIN 2, 1 */
#define BAS_FUNC 1      /* in expressions: ADC(34) */
#define BAS_BOTH 2      /* both: PIN(2) too */

struct bas_ext {
	const char *name;
	void (*fn)(int func);
	int kind;
};

void bas_ext_register(const struct bas_ext *ext, int n);

#if BAS_DOUBLE
typedef double bas_num;
#else
typedef float bas_num;
#endif

long    bas_arg_int(void);                /* integer expression */
bas_num bas_arg_num(void);                /* numeric expression */
int     bas_arg_str(char *buf, int size); /* string expression, returns its length */
int     bas_arg_str_utf8(char *buf, int size); /* the same, converted to UTF-8 */
/* a string or a number: the string's length (into buf as above), or -1
 * and the integer in *v
 */
int     bas_arg_str_or_int(char *buf, int size, long *v);
int     bas_arg_next(void);               /* skips a ',' if present, returns 1 if so */
int     bas_arg_end(void);                /* 1 at the end of the arguments */
/* a bare word (e.g. OFF in "WIFI OFF") into <buf>, in upper case as the
 * program stores names: its length, or 0 (and nothing read) if the
 * argument does not start with a letter. The keywords of statements
 * are words too (CLS in "CLCD CLS"), not those of functions or others
 */
int     bas_arg_word(char *buf, int size);
void    bas_ret_int(long v);
void    bas_ret_num(bas_num v);
void    bas_ret_str(const char *s, int len);
void    bas_error(int code) __attribute__((noreturn));  /* GW-BASIC error number */
/* output through the interpreter (screen editor, telnet, PRINT #...),
 * of CP437 text, or of UTF-8 text converted to CP437
 */
void    bas_print(const char *s, int len);
void    bas_print_utf8(const char *s, int len);
/* for long operations: returns 1 if ^C was pressed, the program then
 * stops after the statement with "Break"
 */
int     bas_break(void);

#if BAS_GRAPHICS
#include <stdint.h>

/* Graphics: gives the framebuffer of <w> x <h> pixels, w * h / 2 bytes
 * with BAS_GFX_BPP=4 (16 colors, two pixels per byte, the left one in
 * the high nibble), w * h bytes with 8 (256 colors). NULL removes it.
 * Returns <0 if the size is invalid. Changed areas are reported with
 * port_gfx_flush(), the colors of the pixels are indexes in the palette
 * of 0xRRGGBB values, which PALETTE changes.
 */
int  bas_gfx(void *fb, int w, int h);
const uint32_t *bas_gfx_palette(void);
int  bas_gfx_get(int x, int y);      /* color of a pixel, -1 outside */
#endif

/* the interactive loop. Returns when the console reaches end of file
 * (returns 0) or on SYSTEM (returns 1).
 */
int  bas_repl(void);

#ifdef __cplusplus
}
#endif

#endif

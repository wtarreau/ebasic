/*
 * ebasic - public API.
 */
#ifndef BASIC_H
#define BASIC_H

#include "bas_port.h"

/* Prepares the interpreter to work in <arena> (program, variables and
 * strings, at most 65535 bytes) with console <con>. Returns <0 if the
 * arena is too small.
 */
int  bas_init(void *arena, unsigned int size, struct bas_stream *con);

/* changes the console, e.g. when a telnet client connects */
void bas_console(struct bas_stream *con);

/* replaces the program with <len> bytes of program text */
int  bas_load(const char *text, int len);

/* runs the program as with RUN, returns when it stops */
void bas_run(void);

/* the interactive loop. Returns when the console reaches end of file
 * (returns 0) or on SYSTEM (returns 1).
 */
int  bas_repl(void);

#endif

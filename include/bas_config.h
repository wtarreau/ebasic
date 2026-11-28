/* SPDX-License-Identifier: MIT */
/*
 * ebasic - build-time configuration. Every value may be overridden with -D
 * or by a port-specific header named by BAS_PORT_CONFIG.
 */
#ifndef BAS_CONFIG_H
#define BAS_CONFIG_H

#ifdef BAS_PORT_CONFIG
#include BAS_PORT_CONFIG
#endif

#ifndef BAS_HOME
#define BAS_HOME     ""     /* first current directory, e.g. "FLASH:" */
#endif
#ifndef BAS_COLS
#define BAS_COLS     80     /* max screen width kept in the shadow screen */
#endif
#ifndef BAS_ROWS
#define BAS_ROWS     25     /* max screen height */
#endif
#ifndef BAS_VSTACK
#define BAS_VSTACK   24     /* expression value stack entries */
#endif
#ifndef BAS_CSTACK
#define BAS_CSTACK   20     /* FOR/GOSUB/WHILE nesting */
#endif
#ifndef BAS_DEPTH
#define BAS_DEPTH    16     /* nested sub-expressions and FN calls */
#endif
#ifndef BAS_FILES
#define BAS_FILES    4      /* files open at once (#1..#n), 0 disables */
#endif
#ifndef BAS_FBUF
#define BAS_FBUF     32     /* buffer size per open file */
#endif

/* optional features */
#ifndef BAS_DOUBLE
#define BAS_DOUBLE   0      /* all floats are double instead of single */
#endif
#ifndef BAS_LIBM
#define BAS_LIBM     0      /* use the libm for SIN, EXP, LOG... */
#endif
#ifndef BAS_CHARSET
#define BAS_CHARSET  1      /* console in UTF-8 or ISO-8859-1, CHARSET */
#endif
#ifndef BAS_FILE_UTF8
#define BAS_FILE_UTF8 1     /* LOAD/SAVE/MERGE "file",U in UTF-8 */
#endif
#ifndef BAS_LIBC_SETJMP
#define BAS_LIBC_SETJMP 0   /* setjmp.h instead of __builtin_setjmp */
#endif
#ifndef BAS_USING
#define BAS_USING    1      /* PRINT USING */
#endif
#ifndef BAS_GRAPHICS
#define BAS_GRAPHICS 0      /* PSET, LINE, CIRCLE... in a framebuffer */
#endif
#ifndef BAS_GFX_BPP
#define BAS_GFX_BPP  8      /* framebuffer depth: 4 (16 colors) or 8 (256) */
#endif
#ifndef BAS_XMODEM
#define BAS_XMODEM   1      /* XRECV/XSEND, files over XMODEM */
#endif
#ifndef BAS_NET
#define BAS_NET      0      /* LISTEN, HTTP*, URLENC$: port_tcp_*() needed */
#endif
#ifndef BAS_PEEKPOKE
#define BAS_PEEKPOKE 1      /* PEEK/POKE, via port_peek()/port_poke() */
#endif

#endif

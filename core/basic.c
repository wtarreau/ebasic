/* SPDX-License-Identifier: MIT */
/*
 * ebasic - a small GW-BASIC-like interpreter for small systems.
 *
 * The core is a single compilation unit so that the compiler sees every
 * function and keeps them static, which matters for the code size.
 */
#include "bas_priv.h"

#include "num.c"
#include "mem.c"
#include "tok.c"
#include "charset.c"
#include "con.c"
#include "eval.c"
#include "gfx.c"
#include "file.c"
#include "xmodem.c"
#include "net.c"
#include "stmt.c"

typedef char tokens_fit_in_a_byte[T_LAST <= 0xff ? 1 : -1];

/* SPDX-License-Identifier: MIT */
/*
 * ebasic - buttons as keys for the LCD console: each button types a
 * string (e.g. "\x1b[A" for an arrow), the ones in <repeat> repeating
 * while held. The board reads its buttons into a bit mask:
 *
 *   static const char *const map[] = { "\x1b[A", "\x1b[B", "\r" };
 *   static struct lcdkeys keys = LCDKEYS_INIT(map, 3, 0x3, read_buttons);
 *   static int key(void) { return lcdkeys_next(&keys); }
 *   ...lcdcon_init(&lcd, fb, 320, 240, &uart, key);
 */
#ifndef LCDKEYS_H
#define LCDKEYS_H

#ifdef __cplusplus
extern "C" {
#endif

#define LCDKEYS_DELAY  400   /* ms before a held button repeats */
#define LCDKEYS_RATE   80    /* ms between repeats */

struct lcdkeys {
	const char *const *map;      /* what button n types */
	int num;                     /* number of buttons */
	unsigned repeat;             /* mask of the buttons which repeat */
	unsigned (*read)(void);      /* bit n set while button n is down */
	unsigned held;               /* down and already reported */
	unsigned long next;          /* time of the next repeat */
	const char *out;             /* bytes left to return */
};

#define LCDKEYS_INIT(map, num, repeat, read) { map, num, repeat, read, 0, 0, 0 }

/* the next byte typed with the buttons, <0 if none */
int lcdkeys_next(struct lcdkeys *k);

#ifdef __cplusplus
}
#endif

#endif

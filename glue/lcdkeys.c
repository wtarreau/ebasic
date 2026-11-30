/* SPDX-License-Identifier: MIT */
/*
 * ebasic - buttons as keys for the LCD console, see lcdkeys.h.
 */
#include <stddef.h>
#include "basic.h"
#include "lcdkeys.h"

int lcdkeys_next(struct lcdkeys *k)
{
	unsigned long now;
	unsigned b;
	int i;

	if (k->out && *k->out)
		return (unsigned char)*k->out++;
	b = k->read();
	now = port_ms();
	k->out = NULL;
	k->held &= b;	/* forget the released ones */
	for (i = 0; i < k->num; i++) {
		if (!(b >> i & 1))
			continue;
		if (!(k->held >> i & 1)) {
			/* newly pressed; another one is seen at the next call */
			k->held |= 1u << i;
			k->out = k->map[i];
			k->next = now + LCDKEYS_DELAY;
			break;
		}
		if ((k->repeat >> i & 1) && (long)(now - k->next) >= 0) {
			k->out = k->map[i];
			k->next = now + LCDKEYS_RATE;
			break;
		}
	}
	return k->out && *k->out ? (unsigned char)*k->out++ : -1;
}

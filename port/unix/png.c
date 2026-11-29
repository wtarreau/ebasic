/* SPDX-License-Identifier: MIT */
/*
 * ebasic - Unix port: the framebuffer written as a PNG file by espux's
 * lib (lib/png.c, through its Unix platform's ux_png_write_fd()).
 */
#include "compat.h"
#include "basic.h"
#include "port_unix.h"
#include "espux_png.h"

#if BAS_GRAPHICS

/* the display is the PNG file: nothing to update while running */
/* the picture is written at exit; EBASIC_FLUSH=1 logs the areas sent */
void port_gfx_flush(int x, int y, int w, int h)
{
	static int log = -1;

	if (log < 0)
		log = getenv("EBASIC_FLUSH") != NULL;
	if (log)
		fprintf(stderr, "flush %d %d %d %d\n", x, y, w, h);
}

/* writes the image to <fd>, which is closed (espux's PNG writer) */
int unix_png_write(int fd, const void *fb, int w, int h)
{
	int r = ux_png_write_fd(fd, fb, w, h, w, BAS_GFX_BPP, bas_gfx_palette());

	if (close(fd))
		r = -1;
	return r ? -1 : 0;
}

#endif

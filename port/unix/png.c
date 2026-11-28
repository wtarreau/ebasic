/* SPDX-License-Identifier: MIT */
/*
 * ebasic - Unix port: the framebuffer written as a PNG file, without
 * zlib: an indexed image whose data is stored in uncompressed deflate
 * blocks, which every PNG reader accepts.
 */
#include "compat.h"
#include "basic.h"
#include "port_unix.h"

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

static uint32_t crc_tab[256];

static void crc_init(void)
{
	uint32_t c;
	unsigned i, k;

	for (i = 0; i < 256; i++) {
		c = i;
		for (k = 0; k < 8; k++)
			c = c & 1 ? 0xedb88320 ^ (c >> 1) : c >> 1;
		crc_tab[i] = c;
	}
}

static uint32_t crc(uint32_t c, const unsigned char *p, unsigned n)
{
	while (n--)
		c = crc_tab[(c ^ *p++) & 255] ^ (c >> 8);
	return c;
}

struct png {
	int fd, err;
	uint32_t crc;
};

static void put(struct png *p, const void *buf, unsigned n)
{
	p->crc = crc(p->crc, buf, n);
	if (!p->err && write(p->fd, buf, n) != (ssize_t)n)
		p->err = 1;
}

static void be32(unsigned char *b, uint32_t v)
{
	b[0] = v >> 24, b[1] = v >> 16, b[2] = v >> 8, b[3] = v;
}

/* a chunk is written in pieces: chunk_start(), put()..., chunk_end() */
static void chunk_start(struct png *p, const char *type, uint32_t len)
{
	unsigned char b[4];

	be32(b, len);
	if (!p->err && write(p->fd, b, 4) != 4)
		p->err = 1;
	p->crc = 0xffffffff;
	put(p, type, 4);
}

static void chunk_end(struct png *p)
{
	unsigned char b[4];

	be32(b, ~p->crc);
	if (!p->err && write(p->fd, b, 4) != 4)
		p->err = 1;
}

/* writes the image to <fd>, which is closed */
int unix_png_write(int fd, int w, int h)
{
	static const unsigned char sig[8] = { 137, 'P', 'N', 'G', 13, 10, 26, 10 };
	const uint32_t *pal = bas_gfx_palette();
	unsigned char b[13], row[32768 + 1];
	uint32_t a1 = 1, a2 = 0, raw = (uint32_t)(w + 1) * h, left;
	unsigned blk, n, i;
	struct png p;
	int x, y, ncol = 1 << BAS_GFX_BPP;

	if (!crc_tab[1])
		crc_init();
	p.fd = fd;
	p.err = 0;
	if (write(p.fd, sig, 8) != 8)
		p.err = 1;

	be32(b, w);
	be32(b + 4, h);
	b[8] = 8;	/* bits per pixel */
	b[9] = 3;	/* indexed colors */
	b[10] = b[11] = b[12] = 0;
	chunk_start(&p, "IHDR", 13);
	put(&p, b, 13);
	chunk_end(&p);

	chunk_start(&p, "PLTE", ncol * 3);
	for (i = 0; i < (unsigned)ncol; i++) {
		b[0] = pal[i] >> 16, b[1] = pal[i] >> 8, b[2] = pal[i];
		put(&p, b, 3);
	}
	chunk_end(&p);

	/* zlib header, stored blocks of at most 65535 bytes, Adler-32; the
	 * rows (a 0 filter byte and the pixels) are cut across blocks
	 */
	blk = (raw + 65534) / 65535;
	chunk_start(&p, "IDAT", 2 + raw + 5 * blk + 4);
	put(&p, "\x78\x01", 2);
	left = n = 0;
	for (y = 0; y < h; y++) {
		row[0] = 0;
		for (x = 0; x < w; x++)
			row[x + 1] = bas_gfx_get(x, y);
		for (i = 0; i <= (unsigned)w; i++) {
			a1 = (a1 + row[i]) % 65521;
			a2 = (a2 + a1) % 65521;
		}
		for (i = 0; i <= (unsigned)w; i += n) {
			if (!left) {
				left = raw > 65535 ? 65535 : raw;
				raw -= left;
				b[0] = !raw;	/* last block */
				b[1] = left, b[2] = left >> 8;
				b[3] = ~left, b[4] = ~left >> 8;
				put(&p, b, 5);
			}
			n = w + 1 - i < left ? w + 1 - i : left;
			put(&p, row + i, n);
			left -= n;
		}
	}
	be32(b, a2 << 16 | a1);
	put(&p, b, 4);
	chunk_end(&p);

	chunk_start(&p, "IEND", 0);
	chunk_end(&p);
	if (close(p.fd))
		p.err = 1;
	return p.err ? -1 : 0;
}

#endif

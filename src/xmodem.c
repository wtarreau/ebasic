/* SPDX-License-Identifier: MIT */
/*
 * ebasic - XRECV and XSEND: files received and sent with XMODEM on the
 * serial line (the console's, or the one given by bas_serial(), e.g.
 * when the text is on a display). Blocks of 128 or 1024 bytes are
 * received, with a CRC or a checksum; 1024-byte blocks with a CRC are
 * sent, or 128-byte ones to a receiver asking for a checksum. XMODEM pads
 * the last block with ^Z (26): those are removed from received files.
 */
#if BAS_XMODEM

static void out_uint(unsigned n);

enum { SOH = 1, STX = 2, EOT = 4, ACK = 6, NAK = 21, CAN = 24, SUB = 26 };

static struct bas_stream *xm_line(void)
{
	return B.ser ? B.ser : B.con;
}

static int xm_getc(int ms)
{
	struct bas_stream *s = xm_line();

	return s->getch(s, ms);
}

static void xm_putc(int c)
{
	struct bas_stream *s = xm_line();
	uint8_t b = c;

	s->write(s, &b, 1);
}

/* raw output during the transfer, for terminal drivers adding CRs */
static void xm_binary(long on)
{
	struct bas_stream *s = xm_line();

	if (s->ctl)
		s->ctl(s, BAS_CTL_BINARY, &on);
}

/* skips what the other side still sends, until 1 s of silence */
static void xm_purge(void)
{
	while (xm_getc(1000) >= 0)
		;
}

static void xm_cancel(void)
{
	xm_putc(CAN);
	xm_putc(CAN);
	xm_purge();
}

static unsigned crc16(const uint8_t *p, int n)
{
	unsigned crc = 0;
	int i;

	while (n--) {
		crc ^= *p++ << 8;
		for (i = 0; i < 8; i++)
			crc = crc & 0x8000 ? (crc << 1 ^ 0x1021) & 0xffff : crc << 1 & 0xffff;
	}
	return crc;
}

static unsigned sum8(const uint8_t *p, int n)
{
	unsigned s = 0;

	while (n--)
		s += *p++;
	return s & 0xff;
}

/* a file name, and a 1 kB buffer in the free space between the arrays
 * and the strings, which nothing uses during the transfer
 */
static void *xm_open(const char *mode, uint8_t **buf)
{
	char name[FNAME_MAX];
	void *h;

	file_name(name, 0);
	need(1024);
	*buf = B.mem + B.arr_end;
	if (!B.cols)
		con_setup();
	con_flush();
	h = port_fs_open(name, mode);
	if (!h)
		err(*mode == 'r' ? E_NOFILE : E_FNAME);
	return h;
}

static void xm_done(void *h, long n, const char *what)
{
	xm_binary(0);
	port_fs_close(h);
	if (n < 0)
		err(E_IO);
	out_uint(n);
	out_str(what);
	out_nl();
}

/* XRECV "file" */
static void st_xrecv(void)
{
	uint8_t *buf, hdr[2];
	unsigned blk = 1, len = 0, size;
	int c, i, crc = 1, tries = 0, got = 0;
	long n = 0;
	void *h;

	h = xm_open("w", &buf);
	out_str("Send with XMODEM now, Ctrl-C cancels");
	out_nl();
	con_flush();
	xm_binary(1);
	for (;;) {
		/* ask for the first block every 3 s for a minute, with a CRC,
		 * then with a checksum for senders without CRC
		 */
		if (!got) {
			if (tries == 20)
				goto fail;
			crc = tries < 10;
			xm_putc(crc ? 'C' : NAK);
			tries++;
		}
		c = xm_getc(got ? 10000 : 3000);
		if (c < 0) {
			if (got && ++tries > 10)
				goto fail;
			if (got)
				xm_putc(NAK);
			continue;
		}
		if (c == 3 && !got) {
			xm_cancel();
			goto fail;
		}
		if (c == CAN)
			goto fail;
		if (c == EOT) {
			xm_putc(ACK);
			break;
		}
		if (c != SOH && c != STX)
			continue;
		size = c == SOH ? 128 : 1024;
		got = 1;
		hdr[0] = c = xm_getc(1000);
		hdr[1] = i = xm_getc(1000);
		if (c < 0 || i < 0 || (hdr[0] ^ hdr[1]) != 0xff)
			goto bad;
		if (hdr[0] == ((blk - 1) & 0xff)) {
			/* our ACK was lost: the block again */
			xm_purge();
			xm_putc(ACK);
			continue;
		}
		if (hdr[0] != (blk & 0xff)) {
			xm_cancel();
			goto fail;
		}
		/* the previous block is kept until now for the padding */
		if (len && port_fs_write(h, buf, len) != (int)len) {
			xm_cancel();
			goto fail;
		}
		n += len;
		len = 0;
		for (i = 0; i < (int)size + 1 + crc; i++) {
			c = xm_getc(1000);
			if (c < 0)
				goto bad;
			if (i < (int)size)
				buf[i] = c;
			else
				hdr[i - size] = c;
		}
		if (crc ? (unsigned)(hdr[0] << 8 | hdr[1]) != crc16(buf, size) : hdr[0] != sum8(buf, size))
			goto bad;
		len = size;
		blk++;
		tries = 0;
		xm_putc(ACK);
		continue;
	bad:
		if (++tries > 10) {
			xm_cancel();
			goto fail;
		}
		xm_purge();
		xm_putc(NAK);
	}
	while (len && buf[len - 1] == SUB)
		len--;
	if (len && port_fs_write(h, buf, len) != (int)len)
		goto fail;
	xm_done(h, n + len, " bytes received");
	return;
fail:
	xm_done(h, -1, NULL);
}

/* XSEND "file" */
static void st_xsend(void)
{
	unsigned blk = 1, size = 1024, sum, i;
	int c, len, tries, crc = -1;
	long n = 0;
	uint8_t *buf;
	void *h;

	h = xm_open("r", &buf);
	out_str("Receive with XMODEM now, Ctrl-C cancels");
	out_nl();
	con_flush();
	xm_binary(1);
	/* the receiver asks with 'C' for a CRC, NAK for a checksum */
	for (tries = 0; crc < 0; tries++) {
		c = xm_getc(1000);
		if (c == 'C' || c == NAK)
			crc = c == 'C';
		else if (c == 3 || c == CAN || tries == 60)
			goto fail;
	}
	if (!crc)
		size = 128;
	for (;;) {
		len = port_fs_read(h, buf, size);
		if (len < 0) {
			xm_cancel();
			goto fail;
		}
		if (!len)
			break;
		for (i = len; i < size; i++)
			buf[i] = SUB;
		for (tries = 0;; tries++) {
			if (tries == 10) {
				xm_cancel();
				goto fail;
			}
			xm_putc(size == 1024 ? STX : SOH);
			xm_putc(blk & 0xff);
			xm_putc(~blk & 0xff);
			xm_line()->write(xm_line(), buf, size);
			if (crc) {
				sum = crc16(buf, size);
				xm_putc(sum >> 8);
				xm_putc(sum & 0xff);
			} else
				xm_putc(sum8(buf, size));
			do
				c = xm_getc(10000);
			while (c >= 0 && c != ACK && c != NAK && c != CAN);
			if (c == ACK)
				break;
			if (c == CAN)
				goto fail;
		}
		n += len;
		blk++;
	}
	for (tries = 0; tries < 10; tries++) {
		xm_putc(EOT);
		if (xm_getc(5000) == ACK)
			break;
	}
	xm_done(h, tries < 10 ? n : -1, " bytes sent");
	return;
fail:
	xm_done(h, -1, NULL);
}

#endif

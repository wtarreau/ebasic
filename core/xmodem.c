/* SPDX-License-Identifier: MIT */
/*
 * ebasic - XRECV, XSEND and YSEND: files received and sent with XMODEM or
 * YMODEM on the serial line (the console's, or the one given by
 * bas_serial(), e.g. when the text is on a display).
 *
 * XRECV takes both: blocks of 128 or 1024 bytes, with a CRC or a
 * checksum, and with YMODEM a block 0 first, giving the file's name and
 * size. Without the size (XMODEM), the ^Z (26) padding the last block is
 * removed. XSEND sends 1024-byte blocks with a CRC, or 128-byte ones to a
 * receiver asking for a checksum; YSEND sends the same blocks after a
 * block 0 with the name and size, and ends the batch with an empty one.
 */
#if BAS_XMODEM

static void out_uint(unsigned n);

enum { SOH = 1, STX = 2, EOT = 4, ACK = 6, NAK = 21, CAN = 24, SUB = 26 };

static struct bas_stream *xm_line(void)
{
	return B.ser ? B.ser : B.con;
}

/* the console limited to the device's own keys, see local_break() */
static int local_getch(struct bas_stream *s, int ms)
{
	long c;

	(void)ms;
	return s->ctl(s, BAS_CTL_LOCAL_KEY, &c) < 0 || c < 0 ? BAS_TIMEOUT : (int)c;
}

/* 1 if Ctrl-C (or a function key typing it) was pressed on the device
 * itself while the transfer uses another stream: the function keys are
 * expanded as usual, by the console reading only these keys
 */
static int local_break(void)
{
	struct bas_stream loc = *B.con, *con = B.con;
	int c, brk = 0;

	loc.getch = local_getch;
	B.con = &loc;
	while ((c = stream_getc(0)) >= 0)
		if (c == 3)
			brk = 1;
	B.con = con;
	return brk;
}

/* a byte, BAS_TIMEOUT, or XM_BREAK for Ctrl-C on the device's keys,
 * polled every 50 ms while waiting
 */
#define XM_BREAK (-10)

static int xm_getc(int ms)
{
	static unsigned long kms;	/* last poll of the keys */
	struct bas_stream *s = xm_line();
	unsigned long now;
	int c, slice;

	if (s == B.con || !B.con->ctl)
		return s->getch(s, ms);
	for (;;) {
		now = port_ms();
		if (now - kms >= 50) {
			kms = now;
			if (local_break())
				return XM_BREAK;
		}
		slice = ms < 50 ? ms : 50;
		c = s->getch(s, slice);
		ms -= slice;
		if (c != BAS_TIMEOUT || ms <= 0)
			return c;
	}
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

/* the 1 kB buffer, in the free space between the arrays and the strings
 * which nothing uses during the transfer, after the prompt
 */
static uint8_t *xm_start(const char *msg)
{
	need(1024);
	if (!B.cols)
		con_setup();
	out_str(msg);
	out_nl();
	con_flush();
	xm_binary(1);
	return B.mem + B.arr_end;
}

static void xm_done(void *h, long n, const char *what)
{
	xm_binary(0);
	if (h)
		port_fs_close(h);
	if (n < 0)
		err(E_IO);
	out_uint(n);
	out_str(what);
	out_nl();
}

/* the name without its device and directories */
static const char *xm_base(const char *s)
{
	const char *b = s;

	for (; *s; s++)
		if (*s == '/' || *s == ':')
			b = s + 1;
	return b;
}

/* ---- receiving */

/* the data and check of a block into buf: 0 if right */
static int xm_body(uint8_t *buf, int size, int crc)
{
	int c, i;
	unsigned chk = 0;

	for (i = 0; i < size + 1 + crc; i++) {
		c = xm_getc(1000);
		if (c < 0)
			return c == XM_BREAK ? XM_BREAK : -1;
		if (i < size)
			buf[i] = c;
		else
			chk = chk << 8 | c;
	}
	return chk != (crc ? crc16(buf, size) : sum8(buf, size));
}

/* writes the <len> bytes of a block, but past the size given by YMODEM */
static int xm_write(void *h, const uint8_t *buf, unsigned len, long n, long total)
{
	if (total >= 0 && n + (long)len > total)
		len = n < total ? total - n : 0;
	return len && port_fs_write(h, buf, len) != (int)len ? -1 : (int)len;
}

/* YMODEM's block 0: the file name, NUL, the size in decimal (then other
 * fields); opens the file in <dir> unless already open. -1 on error.
 */
static int xm_header(const uint8_t *buf, const char *dir, void **h, long *total)
{
	char name[FNAME_MAX];
	const char *p = (const char *)buf, *b;
	unsigned nl = strlen(dir);

	if (memchr(p, 0, 127) == NULL)
		return -1;
	b = xm_base(p);
	if (!*h) {
		if (!*b || nl + strlen(b) >= sizeof(name))
			return -1;
		memcpy(name, dir, nl);
		strcpy(name + nl, b);
		*h = port_fs_open(name, "w");
		if (!*h)
			return -1;
	}
	p += strlen(p) + 1;
	if (is_digit(*p))
		for (*total = 0; is_digit(*p); p++)
			*total = *total * 10 + *p - '0';
	return 0;
}

/* XRECV ["file" | "dir/" | "SD:"]: without a file name, the one given by
 * YMODEM, in the directory given if any
 */
static void st_xrecv(void)
{
	char dir[FNAME_MAX];
	uint8_t *buf;
	unsigned blk = 1, len = 0, size, nl;
	int c, num, crc = 1, tries = 0, got = 0, ymodem = 0;
	long n = 0, total = -1;
	void *h = NULL;

	path_dir(dir);
	if (!eos(peek()))
		file_name(dir, 0);
	nl = strlen(dir);
	if (nl && dir[nl - 1] != ':' && dir[nl - 1] != '/') {
		h = port_fs_open(dir, "w");
		if (!h)
			err(E_FNAME);
	}
	/* only YMODEM gives a name, which is seen at its first block */
	buf = xm_start(h ? "Send with XMODEM or YMODEM now, Ctrl-C cancels" :
	               "No file name: send with YMODEM now, Ctrl-C cancels");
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
		/* nothing to skip before the first block: no sender yet */
		if ((c == 3 || c == XM_BREAK) && !got) {
			xm_putc(CAN);
			xm_putc(CAN);
			goto fail;
		}
		if (c == XM_BREAK)
			goto cancel;
		if (c < 0) {
			if (got && ++tries > 10)
				goto cancel;
			if (got)
				xm_putc(NAK);
			continue;
		}
		if (c == CAN)
			goto fail;
		if (c == EOT)
			break;
		if (c != SOH && c != STX)
			continue;
		size = c == SOH ? 128 : 1024;
		got = 1;
		num = xm_getc(1000);
		c = xm_getc(1000);
		if (num == XM_BREAK || c == XM_BREAK)
			goto cancel;
		if (num < 0 || c < 0 || (num ^ c) != 0xff)
			goto bad;
		if (num == (int)((blk - 1) & 0xff) && (blk > 1 || ymodem)) {
			/* our ACK was lost: the block again (block 0: its 'C' too) */
			xm_purge();
			xm_putc(ACK);
			if (blk == 1)
				xm_putc('C');
			continue;
		}
		/* only block 0 may come instead of the first one: YMODEM */
		if (num != (int)(blk & 0xff) && (blk > 1 || num)) {
			xm_cancel();
			goto fail;
		}
		if (num) {
			if (!h) {
				/* XMODEM gives no name */
				xm_cancel();
				xm_binary(0);
				err(E_FNAME);
			}
			/* the previous block is kept until now for the padding */
			c = xm_write(h, buf, len, n, total);
			if (c < 0)
				goto cancel;
			n += c;
			len = 0;
		}
		c = xm_body(buf, size, crc);
		if (c == XM_BREAK)
			goto cancel;
		if (c)
			goto bad;
		tries = 0;
		xm_putc(ACK);
		if (!num) {
			/* block 0: an empty name means nothing to send */
			if (!*buf || xm_header(buf, dir, &h, &total) < 0)
				goto cancel;
			ymodem = 1;
			xm_putc('C');
			continue;
		}
		len = size;
		blk++;
		continue;
	bad:
		if (++tries > 10)
			goto cancel;
		xm_purge();
		xm_putc(NAK);
	}
	xm_putc(ACK);
	while (total < 0 && len && buf[len - 1] == SUB)
		len--;
	c = xm_write(h, buf, len, n, total);
	if (c < 0)
		goto fail;
	n += c;
	/* YMODEM ends the batch with an empty block 0; only one file here */
	if (ymodem) {
		xm_putc('C');
		c = xm_getc(5000);
		if (c == SOH || c == STX) {
			size = c == SOH ? 128 : 1024;
			num = xm_getc(1000);
			c = xm_getc(1000);
			if (num == 0 && c == 0xff && !xm_body(buf, size, 1) && !*buf)
				xm_putc(ACK);
			else
				xm_cancel();
		}
	}
	xm_done(h, n, " bytes received");
	return;
cancel:
	xm_cancel();
fail:
	xm_done(h, -1, NULL);
}

/* ---- sending */

/* the receiver's request: 'C' for a CRC, NAK for a checksum (if <sum>),
 * waited for <s> seconds; -1 on Ctrl-C, CAN or timeout
 */
static int xm_wait_req(int s, int sum)
{
	int c;

	while (s-- > 0) {
		c = xm_getc(1000);
		if (c == 'C' || (sum && c == NAK))
			return c == 'C';
		if (c == 3 || c == CAN || c == XM_BREAK)
			return -1;
	}
	return -1;
}

/* sends block <blk> until acknowledged: 0, or -1 */
static int xm_block(unsigned blk, const uint8_t *buf, int size, int crc)
{
	unsigned sum;
	int c, tries;

	for (tries = 0; tries < 10; tries++) {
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
			return 0;
		if (c == CAN)
			return -1;
		if (c == XM_BREAK)
			break;
	}
	xm_cancel();
	return -1;
}

/* the file's blocks then EOT: the bytes sent, or -1 */
static long xm_send(void *h, uint8_t *buf, int crc)
{
	unsigned blk = 1, size = crc ? 1024 : 128;
	int len, i;
	long n = 0;

	for (;; blk++) {
		len = port_fs_read(h, buf, size);
		if (len < 0) {
			xm_cancel();
			return -1;
		}
		if (!len)
			break;
		for (i = len; i < (int)size; i++)
			buf[i] = SUB;
		if (xm_block(blk, buf, size, crc) < 0)
			return -1;
		n += len;
	}
	/* YMODEM receivers often answer the first EOT with a NAK */
	for (i = 0; i < 10; i++) {
		xm_putc(EOT);
		len = xm_getc(5000);
		if (len == ACK)
			return n;
		if (len == XM_BREAK)
			break;
	}
	xm_cancel();
	return -1;
}

/* XSEND "file", YSEND "file" */
static void st_xsend(int y)
{
	char name[FNAME_MAX];
	uint8_t *buf;
	long n = -1, size;
	int crc;
	void *h;

	file_name(name, 0);
	h = port_fs_open(name, "r");
	if (!h)
		err(E_NOFILE);
	buf = xm_start(y ? "Receive with YMODEM now, Ctrl-C cancels" :
	                   "Receive with XMODEM now, Ctrl-C cancels");
	crc = xm_wait_req(60, !y);
	if (crc < 0)
		goto done;
	if (y) {
		/* block 0: name and size, then the receiver asks again */
		memset(buf, 0, 128);
		strcpy((char *)buf, xm_base(name));
		size = port_fs_size(h);
		if (size >= 0) {
			char d[12], *p = d + sizeof(d), *o;

			*--p = 0;
			do
				*--p = '0' + size % 10;
			while (size /= 10);
			o = (char *)buf + strlen((char *)buf) + 1;
			strcpy(o, p);
		}
		if (xm_block(0, buf, 128, 1) < 0 || xm_wait_req(10, 0) < 0)
			goto done;
	}
	n = xm_send(h, buf, crc);
	if (y && n >= 0) {
		/* an empty block 0 ends the batch */
		memset(buf, 0, 128);
		if (xm_wait_req(10, 0) < 0 || xm_block(0, buf, 128, 1) < 0)
			n = -1;
	}
done:
	xm_done(h, n, " bytes sent");
}

#endif

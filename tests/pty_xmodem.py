#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""XRECV, XSEND and YSEND against XMODEM and YMODEM peers written here
from the protocols: 1K and 128-byte blocks with CRC, a corrupted block
sent again, the ^Z padding removed, a checksum receiver, YMODEM's names
and exact sizes, ^C before the transfer."""
import os
import pty
import random
import select
import shutil
import sys
import tempfile
import time

EBASIC = sys.argv[1] if len(sys.argv) > 1 else "./ebasic"
SOH, STX, EOT, ACK, NAK, CAN, SUB = 1, 2, 4, 6, 21, 24, 26


def crc16(data):
    crc = 0
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else crc << 1
            crc &= 0xffff
    return crc


class Line:
    def __init__(self, d):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execv(EBASIC, [EBASIC, "-d", d])
        self.buf = b""

    def pump(self, timeout):
        r, _, _ = select.select([self.fd], [], [], timeout)
        if not r:
            return False
        data = os.read(self.fd, 65536)
        # the terminal's answers to the size and cursor queries
        if b"\x1b[6n" in data:
            os.write(self.fd, b"\x1b[24;80R")
        self.buf += data
        return True

    def wait(self, what, timeout=10):
        end = time.time() + timeout
        while what not in self.buf:
            if time.time() > end or not self.pump(end - time.time()):
                if time.time() > end:
                    raise RuntimeError("timeout waiting for %r, got %r" % (what, self.buf[-200:]))
        i = self.buf.index(what) + len(what)
        self.buf = self.buf[i:]

    def getc(self, timeout=10):
        end = time.time() + timeout
        while not self.buf:
            if not self.pump(max(0, end - time.time())) and time.time() > end:
                raise RuntimeError("timeout waiting for a byte")
        c, self.buf = self.buf[0], self.buf[1:]
        return c

    def read(self, n):
        return bytes(self.getc() for _ in range(n))

    def send(self, data):
        os.write(self.fd, data)


def check(cond, msg):
    if not cond:
        raise RuntimeError(msg)


def block(t, n, body):
    """sends a block with a CRC until acknowledged"""
    c = crc16(body)
    t.send(bytes([STX if len(body) == 1024 else SOH, n & 0xff, ~n & 0xff]) + body +
           bytes([c >> 8, c & 0xff]))
    r = t.getc()
    check(r == ACK, "block %d answered %d" % (n, r))


def ysend(t, name, data):
    """YMODEM's sender, after the receiver's 'C'"""
    block(t, 0, (name + b"\0" + str(len(data)).encode() + b" 0").ljust(128, b"\0"))
    check(t.getc() == ord("C"), "no C after block 0")
    send_file(t, data, 1024)
    check(t.getc() == ord("C"), "no C after the file")
    block(t, 0, bytes(128))


def send_file(t, data, size, corrupt=None):
    """the sender's side, after the receiver's 'C'"""
    blocks = [data[i:i + size] for i in range(0, len(data), size)]
    for n, b in enumerate(blocks, 1):
        b = b.ljust(size, bytes([SUB]))
        while True:
            body = bytearray(b)
            if corrupt == n:
                body[5] ^= 0xff
                corrupt = None
            c = crc16(b)
            t.send(bytes([STX if size == 1024 else SOH, n & 0xff, ~n & 0xff]) + body +
                   bytes([c >> 8, c & 0xff]))
            r = t.getc()
            if r == ACK:
                break
            check(r == NAK, "block %d answered %d" % (n, r))
    t.send(bytes([EOT]))
    check(t.getc() == ACK, "EOT not acknowledged")


def recv_file(t, crc, ymodem=False):
    """the receiver's side: returns the data with its padding"""
    t.send(b"C" if crc else bytes([NAK]))
    data, expect = b"", 1
    while True:
        c = t.getc()
        if c == EOT and ymodem:
            # as rb does: the first EOT refused
            t.send(bytes([NAK]))
            check(t.getc() == EOT, "EOT not sent again")
            t.send(bytes([ACK]))
            return data
        if c == EOT:
            t.send(bytes([ACK]))
            return data
        check(c in (SOH, STX), "unexpected byte %d" % c)
        size = 1024 if c == STX else 128
        n, nn = t.getc(), t.getc()
        check(n == expect & 0xff and nn == ~n & 0xff, "block number")
        body = t.read(size)
        if crc:
            hi, lo = t.getc(), t.getc()
            check(hi << 8 | lo == crc16(body), "CRC")
        else:
            check(t.getc() == sum(body) & 0xff, "checksum")
        data += body
        expect += 1
        t.send(bytes([ACK]))


def main():
    d = tempfile.mkdtemp()
    try:
        t = Line(d)
        t.wait(b"Ok")
        rnd = random.Random(1)
        data = bytes(rnd.randrange(256) for _ in range(3000)) + b"end"

        # 1K blocks with CRC, the second one corrupted once
        t.send(b'XRECV "in.bin"\r')
        t.wait(b"Ctrl-C cancels")
        t.wait(b"C")
        send_file(t, data, 1024, corrupt=2)
        t.wait(b"3003 bytes received")
        t.wait(b"Ok")
        check(open(os.path.join(d, "in.bin"), "rb").read() == data, "received data differs")

        # 128-byte blocks with CRC, a short text
        text = b'10 PRINT "hello"\r\n'
        t.send(b'XRECV "hi.bas"\r')
        t.wait(b"Ctrl-C cancels")
        t.wait(b"C")
        send_file(t, text, 128)
        t.wait(b"18 bytes received")
        t.send(b'LOAD "hi"\rRUN\r')
        t.wait(b"hello")
        t.wait(b"Ok")

        # sent back in 1K blocks with CRC, then to a checksum receiver
        t.send(b'XSEND "in.bin"\r')
        t.wait(b"Ctrl-C cancels\r\n")
        got = recv_file(t, True)
        check(got.rstrip(bytes([SUB])) == data and len(got) == 3072, "sent data differs (CRC)")
        t.wait(b"3003 bytes sent")
        t.send(b'XSEND "in.bin"\r')
        t.wait(b"Ctrl-C cancels\r\n")
        got = recv_file(t, False)
        check(got.rstrip(bytes([SUB])) == data and len(got) == 3072, "sent data differs (sum)")
        t.wait(b"3003 bytes sent")
        t.wait(b"Ok")

        # YMODEM: the name and exact size given, trailing ^Z kept, without
        # a name or in a directory
        ydata = data + bytes([SUB, SUB])
        t.send(b"XRECV\r")
        t.wait(b"Ctrl-C cancels")
        t.wait(b"C")
        ysend(t, b"dir/y.bin", ydata)
        t.wait(b"3005 bytes received")
        check(open(os.path.join(d, "y.bin"), "rb").read() == ydata, "YMODEM data differs")
        os.mkdir(os.path.join(d, "sub"))
        t.send(b'XRECV "sub/"\r')
        t.wait(b"Ctrl-C cancels")
        t.wait(b"C")
        ysend(t, b"z.bin", ydata[:100])
        t.wait(b"100 bytes received")
        check(open(os.path.join(d, "sub", "z.bin"), "rb").read() == ydata[:100], "sub/z.bin")

        # YSEND: block 0 with the name and size, the batch ended
        t.send(b'YSEND "y.bin"\r')
        t.wait(b"Ctrl-C cancels\r\n")
        t.send(b"C")
        check(t.read(3) == bytes([SOH, 0, 0xff]), "block 0 header")
        b0 = t.read(128)
        hi, lo = t.getc(), t.getc()
        check(hi << 8 | lo == crc16(b0), "block 0 CRC")
        check(b0.startswith(b"y.bin\x003005\x00"), "block 0 contents %r" % b0[:20])
        t.send(bytes([ACK]))
        got = recv_file(t, True, ymodem=True)
        check(got[:3005] == ydata and len(got) == 3072, "YSEND data differs")
        t.send(b"C")
        check(t.read(3) == bytes([SOH, 0, 0xff]) and t.read(130)[:128] == bytes(128), "end block 0")
        t.send(bytes([ACK]))
        t.wait(b"3005 bytes sent")
        t.wait(b"Ok")

        # XMODEM gives no name to XRECV without one
        t.send(b"XRECV\r")
        t.wait(b"Ctrl-C cancels")
        t.wait(b"C")
        t.send(bytes([SOH, 1, 0xfe]) + bytes(128) + b"\0\0")
        t.wait(b"Bad file name")
        t.wait(b"Ok")

        # ^C before the transfer, a missing file
        t.send(b'XRECV "x"\r')
        t.wait(b"Ctrl-C cancels")
        t.wait(b"C")
        t.send(b"\x03")
        t.wait(b"Device I/O Error")
        t.wait(b"Ok")
        t.send(b'XSEND "none"\r')
        t.wait(b"File not found")
        t.send(b"SYSTEM\r")
        os.waitpid(t.pid, 0)
    finally:
        shutil.rmtree(d)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except RuntimeError as e:
        print("pty_xmodem:", e)
        sys.exit(1)

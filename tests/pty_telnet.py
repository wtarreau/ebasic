#!/usr/bin/env python3
"""Serves the console over telnet from a pseudo-terminal: checks a session
and that SHELL leaves the local terminal's mode alone."""
import os
import pty
import socket
import sys
import tempfile
import termios
import time

EBASIC = sys.argv[1] if len(sys.argv) > 1 else "./ebasic"
PORT = 20000 + os.getpid() % 10000


def main():
    pid, fd = pty.fork()
    if pid == 0:
        os.execv(EBASIC, [EBASIC, "-d", tempfile.mkdtemp(), "-l", str(PORT)])
    for _ in range(50):
        try:
            s = socket.create_connection(("127.0.0.1", PORT))
            break
        except OSError:
            time.sleep(0.05)
    else:
        raise AssertionError("cannot connect")

    def recv(timeout=0.5):
        s.settimeout(timeout)
        out = b""
        try:
            while True:
                d = s.recv(4096)
                if not d:
                    break
                out += d
        except socket.timeout:
            pass
        return out

    def recv_until(text, timeout=3.0):
        s.settimeout(timeout)
        out = b""
        while text not in out:
            d = s.recv(4096)
            if not d:
                break
            out += d
        return out

    def canon():
        return bool(termios.tcgetattr(fd)[3] & termios.ICANON)

    before = canon()
    # answer the size query at once: the interpreter waits 500 ms for it
    out = recv_until(b"\x1b[6n")
    assert out.startswith(b"\xff\xfb\x01\xff\xfb\x03"), out     # negotiation
    assert b"\x1b[6n" in out, out                               # size query
    s.send(b"\x1b[24;80R")
    out = recv()
    assert b"\x1b[1;24r" in out and b"Ok" in out, out
    s.send(b"PRINT 6*7\r\n")
    assert b" 42 " in recv()
    s.send(b'SHELL "echo over-telnet"\r\n')
    assert b"over-telnet\r\n" in recv(), "SHELL output not sent to the client"
    s.send(b'SHELL\r\n')
    assert b"Illegal function call" in recv()
    assert canon() == before, "SHELL changed the local terminal's mode"
    s.send(b"SYSTEM\r\n")
    recv()
    os.waitpid(pid, 0)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except AssertionError as e:
        print("pty_telnet:", e)
        sys.exit(1)

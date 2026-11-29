#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""ON HTTPD GOSUB at the prompt of a terminal: pages printed on the
connection's file, the query, a status and type, HEAD, several requests
in a row; a line half typed when a request comes kept, CONT still
possible after one, an error in the handler, ON TIMER at the prompt,
and editing the program turning them off."""
import os
import socket
import sys
import tempfile
import time
import urllib.error
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pty_xmodem as X  # noqa: E402  (its pseudo-terminal driver)

X.EBASIC = sys.argv[1] if len(sys.argv) > 1 else "./ebasic"


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def check(cond, msg):
    if not cond:
        raise RuntimeError(msg)


def main():
    port = free_port()
    url = "http://127.0.0.1:%d" % port

    def get(path, method="GET"):
        r = urllib.request.Request(url + path, method=method)
        try:
            x = urllib.request.urlopen(r, timeout=5)
            return x.status, x.headers.get("Content-Type"), x.read()
        except urllib.error.HTTPError as e:
            return e.code, e.headers.get("Content-Type"), e.read()

    t = X.Line(tempfile.mkdtemp())
    t.wait(b"Ok")

    def run(cmd, expect=""):
        t.send(cmd.encode() + b"\r")
        t.wait(expect.encode())
        t.wait(b"Ok")

    prog = [
        "10 ON HTTPD(%d) GOSUB 1000: HTTPD ON" % port,
        "20 ON TIMER(0.05) GOSUB 2000: TIMER ON",
        "30 STOP",
        '40 PRINT "continued"',
        "50 END",
        "1000 N = N + 1: P$ = HTTPPATH$",
        '1010 IF P$ = "/err" THEN PRINT #1, "partial": ERROR 5',
        '1020 IF P$ = "/j" THEN HTTPD 201, "application/json": PRINT #1, "{}": RETURN',
        '1030 PRINT #1, "page "; P$; " "; HTTPQUERY$; N: RETURN',
        "2000 T = T + 1: RETURN",
    ]
    for line in prog:
        t.send(line.encode() + b"\r")
    run("RUN", "Break in 30")
    check(get("/a%20b?x=1") == (200, "text/plain; charset=utf-8", b"page /a b x=1 1 \n"),
          "first page")
    check(get("/j") == (201, "application/json", b"{}\n"), "status and type")
    check(get("/x", "HEAD") == (200, "text/plain; charset=utf-8", b""), "HEAD")
    t0 = time.time()
    for i in range(10):
        check(get("/n")[2] == b"page /n  %d \n" % (i + 4), "page %d" % i)
    check(time.time() - t0 < 2, "10 pages took %.1f s" % (time.time() - t0))
    # the program stopped at 30 goes on after them, the timer ran meanwhile
    run("CONT", "continued")
    # a request while a line is half typed: the line kept
    t.send(b'PRINT "kept')
    time.sleep(0.2)
    k = get("/k")
    check(k[2] == b"page /k  14 \n", "page while typing: %r" % (k,))
    run('"', "kept")
    run("PRINT T > 3", "-1")
    # an error in the handler: shown, the connection closed, still served
    check(get("/err")[2] == b"partial\n", "page of a failing handler")
    t.wait(b"Illegal function call in 1010")
    check(get("/n")[2] == b"page /n  16 \n", "page after an error")
    # editing the program turns them off
    run('60 REM')
    try:
        get("/n")
        check(False, "served after an edit")
    except urllib.error.URLError:
        pass
    t.send(b"SYSTEM\r")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Networking: the HTTP statements and functions against a local server
(GET, PUT, POST, errors, URL encoding), LISTEN with a password, a session
ended by SYSTEM then by the client, and a single listener."""
import http.server
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pty_xmodem as X  # noqa: E402  (its pseudo-terminal driver)

# a JSON reply longer than a string
OSLO = """{
  "datetime": "2026-10-31T17:15:04+01:00",
  "zone": { "name": "Europe/Oslo", "abbreviation": "CET" },
  "dst": false,
  "unixtime": 1793463304,
  "dst_from": null,
  "days": ["Mon", "Tue", "Wed"],
  "utc_datetime": "2026-10-31T16:15:04+00:00",
  "padding": "%s"
}
""" % ("x" * 200)

EBASIC = sys.argv[1] if len(sys.argv) > 1 else "./ebasic"
X.EBASIC = EBASIC
STORE = {}


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, *args):
        pass

    def reply(self, code, body=b""):
        self.send_response(code)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/hello.txt":
            self.reply(200, b"hello")
        elif self.path == "/prog.bas":
            self.reply(200, b'10 PRINT "from http"\r\n')
        elif self.path == "/oslo.json":
            body = OSLO.encode()
            self.send_response(200)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        elif self.path in ("/large.bin", "/large-noclen.bin"):
            body = bytes(range(251)) * 1200
            self.send_response(200)
            if self.path == "/large.bin":
                self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            for i in range(0, len(body), 1000):
                self.wfile.write(body[i:i + 1000])
        elif self.path == "/big":
            self.reply(200, b"x" * 300)
        elif self.path == "/secret":
            self.reply(403, b"no")
        elif self.path == "/noclen":
            # no Content-Length: the body ends with the connection
            self.send_response(200)
            self.end_headers()
            self.wfile.write(b"until close")
        elif self.path.startswith("/q?"):
            self.reply(200, self.path[3:].encode())
        elif self.path in STORE:
            self.reply(200, STORE[self.path])
        else:
            self.reply(404, b"not here")

    def do_PUT(self):
        STORE[self.path] = self.rfile.read(int(self.headers["Content-Length"]))
        STORE[self.path + ":host"] = self.headers["Host"].encode()
        self.reply(201)

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        self.reply(200, self.headers["Content-Type"].encode() + b"|" + body)


def check(cond, msg):
    if not cond:
        raise RuntimeError(msg)


class Client:
    """a telnet client answering the terminal queries"""

    def __init__(self, port):
        for _ in range(50):
            try:
                self.s = socket.create_connection(("127.0.0.1", port))
                break
            except OSError:
                time.sleep(0.05)
        else:
            raise RuntimeError("cannot connect to port %d" % port)
        self.buf = b""

    def wait(self, what, timeout=5):
        end = time.time() + timeout
        while what not in self.buf:
            self.s.settimeout(max(0.01, end - time.time()))
            try:
                d = self.s.recv(4096)
            except socket.timeout:
                raise RuntimeError("client: timeout waiting for %r, got %r" % (what, self.buf[-200:]))
            if not d:
                raise RuntimeError("client: closed waiting for %r, got %r" % (what, self.buf[-200:]))
            if b"\x1b[6n" in d:
                self.s.send(b"\x1b[24;80R")
            self.buf += d
        self.buf = self.buf[self.buf.index(what) + len(what):]

    def send(self, data):
        self.s.send(data)


def main():
    srv = http.server.HTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    url = "http://127.0.0.1:%d" % srv.server_address[1]
    d = tempfile.mkdtemp()
    try:
        t = X.Line(d)
        t.wait(b"Ok")

        def run(cmd, expect, timeout=10):
            t.send(cmd.encode() + b"\r")
            t.wait(expect.encode(), timeout)
            t.wait(b"Ok")

        run('A$ = HTTPGET$("%s/hello.txt"): PRINT A$; HTTPSTS' % url, "hello 200")
        run('PRINT HTTPGET$("%s/noclen")' % url, "until close")
        run('HTTPRECV "%s/prog.bas"' % url, "")
        run('RUN "prog"', "from http")
        # JSON: a long reply in a file, a short one in a string
        run('HTTPRECV "%s/oslo.json", "t.json"' % url, "")
        run('TYPE "t.json"', '"unixtime": 1793463304,')
        run('PRINT JSONDEC$("@t.json", "unixtime"); JSONDEC$("@t.json", "zone.name")',
            "1793463304Europe/Oslo")
        run('PRINT JSONDEC$("@t.json", "days[1]"); JSONDEC$("@t.json", "none"); "|"', "Tue|")
        run('PRINT JSONDEC$(HTTPGET$("%s/oslo.json"), "dst")' % url, "String too long")
        run('Q$ = CHR$(34): A$ = "{" + Q$ + "s" + Q$ + ":" + JSONENC$("a" + Q$ + "b") + "}"', "")
        run('PRINT A$; " "; JSONDEC$(A$, "s")', '{"s":"a\\"b"} a"b')
        # large files: whole buffers written, dots, then the summary
        for name in ("large.bin", "large-noclen.bin"):
            run('HTTPRECV "%s/%s"' % (url, name), "301200 bytes received in ")
            with open(os.path.join(d, name), "rb") as f:
                check(f.read() == bytes(range(251)) * 1200, name + " contents")
        os.mkdir(os.path.join(d, "sub"))
        run('HTTPRECV "%s/prog.bas", "sub/"' % url, "")
        check(os.path.exists(os.path.join(d, "sub", "prog.bas")), "HTTPRECV into a directory")
        with open(os.path.join(d, "data.bin"), "wb") as f:
            f.write(bytes(range(256)) * 10)
        run('HTTPSEND "%s/up/data.bin", "data.bin": PRINT HTTPSTS' % url, "201")
        check(STORE.get("/up/data.bin") == bytes(range(256)) * 10, "HTTPSEND data")
        check(STORE.get("/up/data.bin:host") == url[7:].encode(), "Host header")
        run('HTTPPUT "%s/kv/a", "value 1"' % url, "")
        check(STORE.get("/kv/a") == b"value 1", "HTTPPUT data")
        run('PRINT HTTPGET$("%s/kv/a")' % url, "value 1")
        run('PRINT HTTPPOST$("%s/form", "a=1&b=" + URLENC$("x y/z"))' % url,
            "application/x-www-form-urlencoded|a=1&b=x%20y%2Fz")
        run('PRINT URLDEC$("a%20b+c%2"); "|"', "a b c%2|")
        run('PRINT HTTPGET$("%s/q?" + URLENC$("caf" + CHR$(130)))' % url, "caf%82")

        # errors
        run('PRINT HTTPGET$("%s/none")' % url, "File not found")
        run('PRINT HTTPSTS', "404")
        run('PRINT HTTPGET$("%s/secret")' % url, "Permission Denied")
        run('PRINT HTTPGET$("%s/big")' % url, "String too long")
        run('HTTPRECV "%s/none", "keep.txt"' % url, "File not found")
        check(not os.path.exists(os.path.join(d, "keep.txt")), "file created on 404")
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        closed = s.getsockname()[1]
        s.close()
        run('PRINT HTTPGET$("http://127.0.0.1:%d/")' % closed, "Device unavailable")
        run('PRINT HTTPGET$("ftp://host/x")', "Bad file name")
        run('HTTPSEND "%s/x", "missing.bin"' % url, "File not found")
        # a missing comma is told before anything is transferred
        n = len(STORE)
        run('HTTPRECV "%s/hello.txt" "x/"' % url, "Syntax error")
        check(not os.path.exists(os.path.join(d, "hello.txt")), "HTTPRECV ran before the syntax error")
        run('HTTPPUT "%s/kv/b" "v"' % url, "Syntax error")
        check(len(STORE) == n, "HTTPPUT ran before the syntax error")

        # LISTEN with a password: a wrong one, then the right one
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        lport = s.getsockname()[1]
        s.close()
        run('LISTEN %d, "secret"' % lport, "")
        run("LISTEN", "Listening on port %d" % lport)
        c = Client(lport)
        c.wait(b"Password: ")
        c.send(b"nope\r\n")
        c.wait(b"Password: ", 5)
        c.send(b"secret\r\n")
        c.wait(b"Ok")
        t.wait(b"Session from 127.0.0.1")
        c.send(b"PRINT 6*7\r\n")
        c.wait(b" 42 ")
        c.send(b"LISTEN 1\r\n")
        c.wait(b"Device in use")
        # an interactive shell would be on the local terminal
        c.send(b"SHELL\r\n")
        c.wait(b"Illegal function call")
        # SYSTEM ends the session, the local console stays
        c.send(b"SYSTEM\r\n")
        t.wait(b"Session closed")
        t.wait(b"Ok")
        c.s.close()
        run("PRINT 7*6", "42")
        # a client leaving ends its session too; the program survives
        run("NEW", "")
        t.send(b"10 A = 5\r")
        run("RUN", "")
        c = Client(lport)
        c.wait(b"Password: ")
        c.send(b"secret\r\n")
        c.wait(b"Ok")
        c.send(b"PRINT A + 1: LIST\r\n")
        c.wait(b" 6 ")
        c.wait(b"10 A = 5")
        c.s.close()
        t.wait(b"Session closed")
        t.wait(b"Ok")
        run("LISTEN OFF: LISTEN", "Not listening")
        t.send(b"SYSTEM\r")
        os.waitpid(t.pid, 0)

        # -l is the only listener
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        lport = s.getsockname()[1]
        s.close()
        srv_p = subprocess.Popen([EBASIC, "-d", d, "-l", str(lport)],
                                 stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        c = Client(lport)
        c.wait(b"Ok")
        c.send(b"LISTEN 1\r\n")
        c.wait(b"Device in use")
        c.send(b"LISTEN OFF\r\n")
        c.wait(b"Illegal function call")
        c.send(b"SYSTEM\r\n")
        check(srv_p.wait(5) == 0, "SYSTEM with -l")
    finally:
        shutil.rmtree(d)
        srv.shutdown()
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except RuntimeError as e:
        print("pty_net:", e)
        sys.exit(1)

#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Runs the screen editor against a UTF-8 terminal: the character set must
be detected, CP437 glyphs shown as UTF-8 one column each, and UTF-8 typed
characters stored as CP437."""
import codecs
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pty_screen as ps   # noqa: E402

ps.EBASIC = sys.argv[1] if len(sys.argv) > 1 else "./ebasic"


class UTerm(ps.Term):
    def __init__(self):
        super().__init__()
        self.dec = codecs.getincrementaldecoder("utf-8")()

    def pump(self, timeout):
        r, _, _ = ps.select.select([self.fd], [], [], timeout)
        if r:
            try:
                data = os.read(self.fd, 65536)
            except OSError:
                return False
            self.scr.feed(self.dec.decode(data))
        return bool(r)

    def send(self, s):
        os.write(self.fd, s.encode("utf-8"))
        ps.time.sleep(0.05)
        while self.pump(0.1):
            pass


def main():
    t = UTerm()
    t.wait("Ok")
    t.send("CHARSET\r")
    t.wait("UTF8")
    # glyphs of the control codes, box drawing, one column each
    t.send("PRINT CHR$(3); CHR$(201); STRING$(3, 205); CHR$(187); \"|\"; POS(0)\r")
    t.wait("♥╔═══╗| 8")
    # UTF-8 typed characters are CP437 inside, and survive editing
    t.send("10 A$ = \"café ♣\": PRINT A$; ASC(MID$(A$, 4, 1)); LEN(A$)\rLIST\r")
    r = t.row_of("10 A$")
    t.goto(r, 15)
    t.send(ps.INS + "è" + ps.INS + "\r\x15RUN\r")
    t.wait("caf\u00e9 \u2663\u00e8 130  7")
    # a typed heart is a character for INPUT$, not ^C
    t.send("\x15K$ = INPUT$(1): PRINT ASC(K$)\r")
    ps.time.sleep(0.2)
    t.send("\u2665")
    t.wait(" 3")
    t.send("SYSTEM\r")
    os.waitpid(t.pid, 0)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except AssertionError as e:
        print("pty_utf8:", e)
        sys.exit(1)

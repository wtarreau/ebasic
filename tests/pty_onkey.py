#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""ON KEY(n) GOSUB from a terminal: function keys (both xterm and Linux
console sequences), arrows, a character of KEY 15-20; the trapped keys
not seen by INKEY$ while the others are, KEY(n) STOP holding one and
OFF letting it through, and nothing trapped at the prompt."""
import os
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pty_xmodem as X  # noqa: E402  (its pseudo-terminal driver)

X.EBASIC = sys.argv[1] if len(sys.argv) > 1 else "./ebasic"


def main():
    t = X.Line(tempfile.mkdtemp())
    t.wait(b"Ok")

    def key(k, expect):
        t.send(k)
        t.wait(expect.encode())

    prog = [
        "10 ON KEY(1) GOSUB 1000: KEY(1) ON",
        "20 ON KEY(11) GOSUB 1100: KEY(11) ON",
        '30 KEY 15, "q": ON KEY(15) GOSUB 1200: KEY(15) ON',
        "40 ON KEY(2) GOSUB 1300: KEY(2) ON",
        '50 PRINT "re"; "ady"',
        '60 K$ = INKEY$: IF K$ = "x" THEN PRINT "inkey x"',
        '70 IF K$ = "s" THEN KEY(2) STOP: PRINT "stopped"',
        '80 IF K$ = "o" THEN KEY(2) ON: PRINT "on again"',
        '90 IF K$ = "f" THEN KEY(1) OFF: PRINT "f1 off"',
        '100 IF K$ = "L" THEN PRINT "inkey L"',
        "110 IF Q = 0 THEN 60",
        '120 PRINT "do"; "ne"; F; U; F2',
        "130 END",
        '1000 F = F + 1: PRINT "f1 trapped"; F: RETURN',
        '1100 U = U + 1: PRINT "up trapped"; U: RETURN',
        '1200 Q = 1: PRINT "q trapped": RETURN',
        '1300 F2 = F2 + 1: PRINT "f2 trapped"; F2: RETURN',
    ]
    for line in prog:
        t.send(line.encode() + b"\r")
    t.send(b"RUN\r")
    t.wait(b"ready")
    key(b"\x1bOP", "f1 trapped 1")
    key(b"\x1b[[A", "f1 trapped 2")           # Linux console F1
    key(b"\x1b[A", "up trapped 1")
    key(b"x", "inkey x")
    key(b"\x1b[12~", "f2 trapped 1")          # xterm F2
    key(b"s", "stopped")
    t.send(b"\x1bOQ")                         # held while stopped
    time.sleep(0.3)
    key(b"o", "f2 trapped 2")
    key(b"f", "f1 off")
    key(b"\x1bOP", "inkey L")                 # F1 types its text again
    key(b"q", "q trapped")
    t.wait(b"done 2  1  2")
    t.wait(b"Ok")
    # at the prompt the keys edit: F1's text typed, no handler
    t.send(b"KEY 1, \"PRINT 6*7\"+CHR$(13)\r")
    t.wait(b"Ok")
    key(b"\x1bOP", "42")
    print("pty_onkey: OK")


if __name__ == "__main__":
    main()

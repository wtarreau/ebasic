#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Drives ebasic through a pseudo-terminal with a small VT100 emulator to
test the full-screen editor: editing listed lines, insert mode, wrapped
lines, EDIT, AUTO, INPUT, ^C."""
import os
import pty
import select
import sys
import tempfile
import time

EBASIC = sys.argv[1] if len(sys.argv) > 1 else "./ebasic"
UP, DOWN, RIGHT, LEFT = "\x1b[A", "\x1b[B", "\x1b[C", "\x1b[D"
HOME, END, INS, DEL = "\x1b[H", "\x1b[F", "\x1b[2~", "\x1b[3~"
ROWS, COLS = 24, 80


class Screen:
    """The subset of VT100 used by ebasic"""

    def __init__(self, fd, rows=ROWS):
        self.fd = fd
        self.R = rows
        self.rows = [[" "] * COLS for _ in range(self.R)]
        self.x = self.y = 0
        self.top, self.bot = 0, self.R - 1
        self.wrap = False      # pending wrap after the last column
        self.esc = None

    def scroll(self):
        del self.rows[self.top]
        self.rows.insert(self.bot, [" "] * COLS)

    def feed(self, data):
        for ch in data:
            if self.esc is not None:
                self.esc += ch
                if self.esc == "[" or (self.esc.startswith("[") and not ch.isalpha() and ch not in "@~"):
                    continue
                self.csi(self.esc)
                self.esc = None
            elif ch == "\x1b":
                self.esc = ""
            elif ch == "\r":
                self.x = 0
                self.wrap = False
            elif ch == "\n":
                self.wrap = False
                if self.y == self.bot:
                    self.scroll()
                elif self.y < self.R - 1:
                    self.y += 1
            elif ch == "\b":
                self.x = max(0, self.x - 1)
                self.wrap = False
            elif ch >= " ":
                if self.wrap:
                    self.x = 0
                    self.wrap = False
                    if self.y == self.bot:
                        self.scroll()
                    else:
                        self.y += 1
                self.rows[self.y][self.x] = ch
                if self.x == COLS - 1:
                    self.wrap = True
                else:
                    self.x += 1

    def csi(self, s):
        if not s.startswith("["):
            return
        final, args = s[-1], s[1:-1]
        nums = [int(a) if a.isdigit() else 0 for a in args.split(";")] if args else []
        self.wrap = False
        if final == "H":
            r = nums[0] if nums and nums[0] else 1
            c = nums[1] if len(nums) > 1 and nums[1] else 1
            self.y, self.x = min(r, self.R) - 1, min(c, COLS) - 1
        elif final == "J" and nums == [2]:
            self.rows = [[" "] * COLS for _ in range(self.R)]
        elif final == "J":
            for c in range(self.x, COLS):
                self.rows[self.y][c] = " "
            for r in range(self.y + 1, self.R):
                self.rows[r] = [" "] * COLS
        elif final == "K":
            for c in range(self.x, COLS):
                self.rows[self.y][c] = " "
        elif final == "L":
            del self.rows[self.bot]
            self.rows.insert(self.y, [" "] * COLS)
        elif final == "r":
            self.top = (nums[0] if nums else 1) - 1
            self.bot = (nums[1] if len(nums) > 1 else self.R) - 1
            self.x = self.y = 0
        elif final == "n" and nums == [6]:
            os.write(self.fd, ("\x1b[%d;%dR" % (min(self.y + 1, self.R), min(self.x + 1, COLS))).encode())

    def text(self):
        return ["".join(r).rstrip() for r in self.rows]

    def dump(self):
        return "\n".join("%2d|%s" % (i, l) for i, l in enumerate(self.text())) + \
            "\ncursor at row %d col %d" % (self.y, self.x)


class Term:
    def __init__(self, rows=ROWS, before=()):
        self.dir = tempfile.mkdtemp()
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execv(EBASIC, [EBASIC, "-d", self.dir])
        self.scr = Screen(self.fd, rows)
        # what the shell left on the terminal before ebasic
        for r, text in enumerate(before):
            self.scr.rows[r][:len(text)] = list(text)

    def pump(self, timeout):
        r, _, _ = select.select([self.fd], [], [], timeout)
        if r:
            try:
                data = os.read(self.fd, 65536)
            except OSError:
                return False
            self.scr.feed(data.decode("latin-1"))   # single-byte terminal
        return bool(r)

    def send(self, s):
        for part in s.split("\x1b")[:1] + ["\x1b" + p for p in s.split("\x1b")[1:]]:
            if part:
                os.write(self.fd, part.encode("latin-1"))
                time.sleep(0.02)
                while self.pump(0.02):
                    pass
        while self.pump(0.1):
            pass

    def wait(self, text, timeout=3.0):
        end = time.time() + timeout
        while not any(text in l for l in self.scr.text()):
            if time.time() > end:
                raise AssertionError("expected %r on screen:\n%s" % (text, self.scr.dump()))
            self.pump(0.05)

    def row_of(self, text):
        rows = self.scr.text()
        for i in range(len(rows) - 1, -1, -1):
            if rows[i].startswith(text):
                return i
        raise AssertionError("no row starting with %r:\n%s" % (text, self.scr.dump()))

    def goto(self, row, col):
        """moves the cursor with the arrows"""
        keys = ""
        dy, dx = row - self.scr.y, col - self.scr.x
        keys += (DOWN if dy > 0 else UP) * abs(dy)
        keys += (RIGHT if dx > 0 else LEFT) * abs(dx)
        self.send(keys)
        assert (self.scr.y, self.scr.x) == (row, col), self.scr.dump()

    def listing(self):
        """program lines from a fresh LIST"""
        self.send("\x0c")   # ^L redraws, must not change anything
        self.send("\x15CLS\r")    # ^U clears what the cursor is on
        self.send("LIST\r")
        self.wait("Ok")
        rows = self.scr.text()
        rows = rows[rows.index("LIST") + 1:]
        lines, cur = [], ""
        for l in rows[:rows.index("Ok")]:
            cur += l
            if len(l) < COLS:
                lines.append(cur)
                cur = ""
        return lines


def check(cond, t, msg):
    if not cond:
        raise AssertionError(msg + "\n" + t.scr.dump())


def main():
    t = Term()
    t.wait("Ok")
    t.send("10 PRINT 1\r20 PRINT 2\r30 PRINT 3\r")
    t.send("LIST\r")
    t.wait("30 PRINT 3")

    # overwrite a listed line, Enter, then edit the next one
    r = t.row_of("10 PRINT 1")
    t.goto(r, 9)
    t.send("5\r")
    check(t.scr.y == r + 1 and t.scr.x == 0, t, "cursor after Enter")
    t.send(END + " + 1\r")
    check(t.listing() == ["10 PRINT 5", "20 PRINT 2 + 1", "30 PRINT 3"], t, "overwrite")

    # insert mode, delete, backspace, home
    r = t.row_of("30 PRINT 3")
    t.goto(r, 9)
    t.send(INS + "2*" + INS + DEL + "4" + HOME + RIGHT * 3 + "\x7f" + "\r")
    check(t.listing() == ["10 PRINT 5", "20 PRINT 2 + 1", "30 PRINT 2*4"], t, "insert/delete")

    # the line number can be changed to copy a line
    r = t.row_of("10 PRINT 5")
    t.goto(r, 0)
    t.send("4\r")
    check(t.listing() == ["10 PRINT 5", "20 PRINT 2 + 1", "30 PRINT 2*4", "40 PRINT 5"], t, "copy")

    # Esc clears the line, ^E the end of it
    r = t.row_of("40 PRINT 5")
    t.goto(r, 3)
    t.send("\x1b")
    time.sleep(0.1)
    t.send("40 PRINT 66" + LEFT * 2 + "\x05" + '"x"\r')
    check(t.listing()[-1] == '40 PRINT "x"', t, "esc/^E")

    # a line longer than the screen wraps and is edited as one
    long = "50 PRINT \"" + "a" * 90 + "\""
    t.send(long + "\r")
    lst = t.listing()
    check(lst[-1] == long, t, "long line: %r" % lst[-1])
    r = t.row_of("50 PRINT")
    t.goto(r + 1, 5)
    t.send("b\r")
    lst = t.listing()
    check(lst[-1] == long[:85] + "b" + long[86:], t, "edit wrapped line: %r" % lst[-1])

    # inserting at the end of a full row adds a continuation row
    t.send("CLS\r60 REM " + "c" * 72)
    t.send(LEFT + INS + "dd" + INS + "\r")
    lst = t.listing()
    check(lst[-1] == "60 REM " + "c" * 71 + "ddc", t, "insert wraps: %r" % lst[-1])

    # RUN, then EDIT and Enter
    t.send("\x15CLS\rRUN\r")
    t.wait("Ok")
    check(t.scr.text()[2:6] == [" 5", " 3", " 8", "x"], t, "run")
    t.send("\x15EDIT 20\r")
    r = t.row_of("20 PRINT 2 + 1")
    check(t.scr.y == r and t.scr.x == 0, t, "EDIT cursor")
    t.send(END + "0\r")
    check(t.listing()[1] == "20 PRINT 2 + 10", t, "EDIT")

    # AUTO
    t.send("\x15CLS\rAUTO 100, 5\r")
    t.wait("100")
    t.send("PRINT 100\r")
    t.wait("105")
    t.send("PRINT 105\r")
    t.wait("110")
    t.send("\x03")
    lst = t.listing()
    check(lst[-2:] == ["100 PRINT 100", "105 PRINT 105"], t, "AUTO")

    # INPUT takes what follows the prompt
    t.send("\x15CLS\rINPUT \"Name\"; N$: PRINT \"<\"; N$; \">\"\r")
    t.wait("Name?")
    t.send("joe\r")
    t.wait("<joe>")
    t.send("LINE INPUT A$: PRINT LEN(A$)\r")
    t.send("  spaces  \r")
    t.wait(" 8")

    # ^C stops a running program, CONT resumes it
    t.send("NEW\rCLS\r10 I = I + 1: GOTO 10\rRUN\r")
    time.sleep(0.3)
    t.send("\x03")
    t.wait("Break in 10")
    t.send("PRINT I > 0\r")
    t.wait("-1")

    # ^C also stops INPUT$, and the cursor hidden by a program comes back
    t.send("\x15CLS\rPRINT CHR$(27); \"[?25l\";: K$ = INPUT$(1)\r")
    time.sleep(0.2)
    t.send("\x03")
    t.wait("Break")
    t.wait("Ok")

    # ^C stops a program reading keys with INKEY$ all the time (the
    # program used to get it as a key before the check between statements)
    t.send("\x15CLS\r10 K$ = INKEY$: GOTO 10\rRUN\r")
    time.sleep(0.3)
    t.send("\x03")
    t.wait("Break in 10")
    t.wait("Ok")

    # function keys type their text: F2 is RUN and Enter (xterm's ESC O Q)
    t.send("\x15CLS\rNEW\r10 PRINT \"ran\"\r")
    t.send("\x1bOQ")
    t.wait("ran")
    # a key set to CHR$(3) stops a program reading INKEY$, as ^C does
    t.send("\x15CLS\rKEY 1, CHR$(3)\r10 K$ = INKEY$: GOTO 10\rRUN\r")
    time.sleep(0.3)
    t.send("\x1bOP")
    t.wait("Break in 10")
    # without text, INKEY$ returns CHR$(0) and the scan code (F5 is 63),
    # and Esc alone is still CHR$(27)
    t.send("\x15CLS\rNEW\rKEY 5, \"\"\r")
    t.send("10 K$ = INKEY$: IF K$ = \"\" THEN 10\r")
    t.send("20 PRINT ASC(K$); LEN(K$); ASC(MID$(K$, LEN(K$)))\r30 GOTO 10\rRUN\r")
    time.sleep(0.3)
    t.send("\x1b[15~")
    t.wait(" 0  2  63")
    t.send("\x1b")
    t.wait(" 27  1  27")
    t.send("\x03")
    t.wait("Break")
    t.wait("Ok")
    t.send("\x15CLS\rNEW\rKEY 1, \"LIST \": KEY 5, \"CONT\" + CHR$(13)\r")

    # a syntax error shows the line for editing
    t.send("\x15CLS\r10 PRINT 1 +\rRUN\r")
    t.wait("Syntax error in 10")
    r = t.row_of("10 PRINT 1 +")
    check(t.scr.y == r and t.scr.x == 0, t, "syntax error edit")
    t.send(END + " 1\r\x15RUN\r")
    t.wait(" 2")

    # scrolling keeps the shadow screen in sync
    t.send("\x15CLS\rFOR I = 1 TO 40: PRINT I: NEXT\r")
    t.wait("Ok")
    r = t.row_of(" 30")
    t.goto(r, 0)
    t.send("PRINT 7*6\r")
    t.wait(" 42")

    # BAUDRATE shows and changes the terminal's speed
    t.send("\x15CLS\rBAUDRATE 9600\rBAUDRATE\rBAUDRATE 1234\r")
    t.wait("Illegal function call")
    rows = t.scr.text()
    check(rows[2:4] == ["Ok", "BAUDRATE"] and rows[4] == "9600", t, "BAUDRATE")

    # SHELL output goes to the screen copy: a printed line can be entered
    t.send("\x15CLS\rSHELL \"echo 'PRINT 6*7'; printf '\\303\\251t\\303\\251\\n'\"\r")
    t.wait("Ok")
    check(t.scr.text()[3] == "\u00e9t\u00e9", t, "ISO-8859-1 output")
    r = t.row_of("PRINT 6*7")
    t.goto(r, 0)
    t.send("\r")
    t.wait(" 42")
    # ISO-8859-1 characters can be typed and survive editing
    t.send("\x15CLS\r70 PRINT \"caf\u00e9\"\rLIST 70\r")
    r = t.row_of("70 PRINT")
    t.goto(r, 14)
    t.send(INS + "s" + INS + "\r\x15RUN 70\r")
    t.wait("caf\u00e9s")

    # ^C kills a command
    t.send("\x15CLS\rSHELL \"sleep 5\"\r")
    start = time.time()
    time.sleep(0.2)
    t.send("\x03")
    t.wait("Break")
    check(time.time() - start < 2, t, "^C during SHELL")
    # SHELL alone: interactive shell on the terminal, then a clear screen
    t.send("\x15SHELL\r")
    time.sleep(0.3)
    t.send("exit\r")
    t.wait("Ok")
    check(t.scr.text()[0] == "Ok", t, "screen cleared after the shell")
    t.send("PRINT 5*\x7f*9\r")
    t.wait(" 45")

    t.send("SYSTEM\r")
    os.waitpid(t.pid, 0)

    # a terminal taller than BAS_ROWS (30) with the shell's lines on top:
    # the last 30 rows are used, the whole terminal is cleared
    t = Term(36, ["$ ebasic", "shell output"])
    t.wait("Ok")
    check(not any("shell" in l for l in t.scr.text()), t, "tall: top cleared")
    t.scr.rows[0][:5] = list("stale")
    t.send("CLS\r")
    t.wait("Ok")
    check(t.scr.text()[0] == "", t, "tall: CLS clears the top")
    # then shrunk to 5 rows: ^L measures it again and uses all of them
    t.scr.rows = t.scr.rows[-5:]
    t.scr.R = 5
    t.scr.top, t.scr.bot = 0, 4
    t.scr.y = min(t.scr.y, 4)
    t.send("\x0c")
    t.send("PRINT 6*7\r")
    t.wait(" 42")
    check(t.scr.text()[0] == "PRINT 6*7" and t.scr.text()[1] == " 42", t, "short: ^L adapts")
    t.send("SYSTEM\r")
    os.waitpid(t.pid, 0)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except AssertionError as e:
        print("pty_screen:", e)
        sys.exit(1)

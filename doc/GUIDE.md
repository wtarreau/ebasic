# ebasic user guide

This guide explains how to use ebasic and its BASIC language, whatever
the machine it runs on: a microcontroller board reached through a serial
terminal, a board with its own display, or a Unix computer. Part I
introduces the concepts, part II is a reference of every keyword in
alphabetical order. Lines like these are typed by you:

```text
PRINT 2 + 2
```

and the machine answers below. ebasic follows Microsoft's GW-BASIC
(BASICA on the IBM PC), so most books and listings of that time apply.

## Part I - Using ebasic

### 1. The prompt and the two modes

When ebasic starts, it clears the screen and shows how much memory is
free for your program, then "Ok":

```text
ebasic 0.1
32501 Bytes free
Ok
```

"Ok" means that ebasic waits for you. What you type is handled in one of
two ways when you press Enter:

  - a line starting with a number is stored in the program, in the order
    of the numbers, replacing any line which had the same number. It is
    not executed.

        10 PRINT "Hello"

  - anything else is executed at once: this is the direct mode, handy as
    a calculator or to try a statement.

        PRINT 3 * 7
         21
        Ok

The program is run with RUN, and shown with LIST:

```text
10 FOR I = 1 TO 3
20 PRINT "Hello"; I
30 NEXT
RUN
Hello 1
Hello 2
Hello 3
Ok
```

Several statements may share a line, separated by ':'.

```text
10 A = 5: B = 7: PRINT A * B
```

Line numbers go from 0 to 65529. Numbering by tens leaves room to insert
lines later (15 goes between 10 and 20); RENUM renumbers everything when
there is no room left. A line holds up to 255 characters. Typing a number
alone deletes that line, DELETE removes ranges of lines.

Keywords may be typed in lower or upper case: "print" is the same as
"PRINT", and LIST shows them in upper case. They must be separated from
names by spaces or punctuation: "FOR I=1 TO 9" needs its spaces.

### 2. Editing on the screen

ebasic has a full screen editor, as GW-BASIC had: what you see on the
screen can be changed and entered again. To modify line 20, LIST it,
move the cursor up onto it with the arrow keys, change it and press
Enter anywhere on the line: the new version replaces the old one. Change
its number to copy it to another line. Enter takes the whole line under
the cursor, even when it continues on the next rows of the screen.

| Key | Effect |
| --- | --- |
| arrows | move the cursor anywhere on the screen |
| Home / End | start / end of the line |
| Ins | toggles insert mode (characters are overwritten otherwise) |
| Del, Backspace | delete the character under / before the cursor |
| Esc | clears the line |
| Tab | moves to the next multiple of 8 columns |
| Ctrl-L | redraws the screen (e.g. after resizing the window) |
| Ctrl-C | cancels the line, stops a running program |
| Enter | takes the line under the cursor |

With terminals whose keys do not work, Ctrl-A (start), Ctrl-E (clear to
the end), Ctrl-B / Ctrl-F (left, right), Ctrl-D (delete), Ctrl-U (clear)
do the same.

Other helpers:

```text
EDIT 30         shows line 30 with the cursor on it
AUTO            proposes line numbers 10, 20, 30... while typing a
                new program; Ctrl-C or Enter on an empty line stops
```

When a program stops on a syntax error, the faulty line is shown ready to
be corrected.

### 3. Running and stopping programs

RUN starts the program from its first line (or RUN 100 from line 100)
after erasing all the variables. The program runs until its last line,
END or STOP, or until an error occurs. Ctrl-C interrupts it, as STOP
does:

```text
Break in 120
Ok
```

The variables are kept: they can be printed or changed in direct mode,
then CONT continues where the program stopped (after STOP or Ctrl-C, not
after END). CONT is no longer possible
once a line of the program has been modified, which also erases the
variables.

TRON shows the number of each line as it is executed, in brackets, and
TROFF stops this; together with STOP and PRINT in direct mode, they are
the usual way to find out what a program really does.

### 4. What is in memory, and saving it

The program and its variables only live in memory: they disappear when
the machine is reset or switched off, or when ebasic is left. Save your
work regularly with SAVE:

```text
SAVE "game"
```

The file is called "game.bas": ".bas" is added to names without a dot.
It holds the program as text, as LIST shows it, so it can also be read
or edited on a computer. Later, or after a restart:

```text
LOAD "game"     replaces the program in memory by the file
RUN "game"      the same, then runs it
FILES           lists the files ("FILES "*.bas"" with a pattern)
KILL "old.bas"  deletes a file
TYPE "notes.txt"  shows a text file
COPY "a.bas", "SD:"   copies a file, here to the SD card
NAME "a.bas" AS "b.bas"   renames one
MERGE "part"    adds the lines of a file to the program in memory
```

What happens to the memory:

| Action | Program | Variables, open files |
| --- | --- | --- |
| NEW | erased | erased, closed |
| LOAD, RUN "file" | replaced | erased, closed |
| RUN | kept | erased, closed |
| CLEAR | kept | erased, closed |
| editing a line | changed | erased (CONT impossible) |
| MERGE | lines added | erased |
| reset, power off | lost | lost |

At startup the memory is empty. On boards, a program saved under the
name "autorun" is loaded and run at once, which makes a board start
directly into your program. On a computer, a program file given on the
command line is run.

File names and storage depend on the machine. Boards keep files in their
internal flash memory; those with an SD card reach it through names
starting with "SD:", as with the drives of the old computers:

```text
SAVE "SD:games/poker"
FILES "SD:"
```

The ESP32 also has a RAM disk, "RAM:", for temporary files which need
not wear the flash out: up to 16 files without directories, lost at
restart, kept in PSRAM when the board has some (MEM shows their size).

Some systems accept directories separated by '/'. CHDIR changes the
current directory, from which the names without device are taken and
which FILES lists; on boards, "FLASH:" names the internal flash, where
they start:

```text
CHDIR "SD:examples"     then RUN "maze" runs SD:examples/maze.bas
CHDIR ".."              one level up, "/" to the top of the device
CHDIR "FLASH:"          back to the internal flash
CHDIR                   shows the current directory
MKDIR "SD:new"          creates a directory, RMDIR removes it
```

Programs are stored in
the PC's character set (code page 437, see 6.), like GW-BASIC's files.
Adding ",U" converts from and to UTF-8, for files written with a modern
editor: LOAD "notes",U and SAVE "notes",U.

HELP lists every keyword the machine knows, including the commands its
port adds (see 12.).

### 5. Numbers, strings and variables

There are three kinds of values:

| Type | Suffix | Example | Range |
| --- | --- | --- | --- |
| integer | % | N% = 42 | -2147483648 to 2147483647 |
| floating point | ! or # | X = 3.14 | about 7 digits, 1E-38 to 1E38 |
| string | $ | A$ = "hi" | 0 to 255 characters |

A variable is created when first used, with the value 0 or "". Its name
starts with a letter, followed by letters, digits or dots (the first 40
characters count). The suffix gives its type, so A, A% and A$ are three
different variables. Names without suffix are floating point, unless a
DEFINT, DEFSTR... statement says otherwise for their first letter.

Constants:

```text
12   -5   3.14   .5   1.5E-3 (0.0015)   &HFF (hex, 255)   &O17 (octal)
"text"
```

Some machines are built with double precision floating point (about 16
digits); "#" is accepted either way.

Arrays hold several values under one name, numbered from 0:

```text
DIM SCORE(10), BOARD%(7, 7), NAMES$(20)
SCORE(3) = 12: BOARD%(0, 7) = 1
```

An array used without DIM gets 11 elements per dimension (0 to 10). Up to
8 dimensions are allowed. ERASE deletes an array.

Operators, from the highest to the lowest priority:

| Operator | Effect |
| --- | --- |
| `^` | power: `2 ^ 10` is `1024` |
| `-` | negation |
| `* /` | multiplication, division |
| `\` | integer division: `7 \ 2` is `3` |
| `MOD` | remainder: `7 MOD 3` is `1` |
| `+ -` | addition, subtraction; `+` also joins strings |
| `= <> < > <= >=` | comparisons: `-1` when true, `0` when false |
| `NOT, AND, OR, XOR, EQV, IMP` | logic, bit by bit on integers |

Parentheses change the order: (1 + 2) * 3 is 9. Comparisons give numbers,
which IF considers true when they are not 0, so "IF A > 0 AND B > 0" works
as expected. Strings compare in alphabetical (character code) order.

Integer calculations which overflow continue in floating point; floating
point overflow and division by zero stop the program with an error.

### 6. Text, screen and colors

PRINT shows values. A ';' between them prints them next to each other, a
',' moves to the next zone of 14 columns, and a ';' or ',' at the end
keeps the cursor on the line. Numbers are printed with a leading space
(or minus sign) and a trailing space.

```text
PRINT "A"; 1; "B", "C"
A 1 B         C
```

TAB(n) moves to column n, SPC(n) prints n spaces, PRINT USING formats
numbers ("###.##"). CLS clears the screen, LOCATE row, column moves the
cursor (from 1, 1 at the top left), CSRLIN and POS(0) tell where it is.

COLOR foreground, background chooses colors among the 16 of the PC:

| # | Color | # | Color |
| --- | --- | --- | --- |
| 0 | black | 8 | gray |
| 1 | blue | 9 | light blue |
| 2 | green | 10 | light green |
| 3 | cyan | 11 | light cyan |
| 4 | red | 12 | light red |
| 5 | magenta | 13 | light magenta |
| 6 | brown | 14 | yellow |
| 7 | white | 15 | bright white |

Adding 16 to the foreground makes it blink (on terminals which can). COLOR
alone restores the normal colors.

```text
COLOR 14, 1: PRINT " Yellow on blue ": COLOR
```

Characters are those of the IBM PC (code page 437): letters, accented
letters, lines and corners to draw frames (CHR$(201) to CHR$(206)...),
blocks (CHR$(219)), card suits CHR$(3) to CHR$(6), arrows and more. Each
takes one column. The terminal does not need to be a PC: ebasic
translates for UTF-8 terminals (most current ones) and ISO-8859-1 ones,
which it recognizes at startup; CHARSET shows or changes this.

The screen size is that of the terminal, up to 80 columns and 25 rows on
most systems.

### 7. Keyboard input

INPUT asks for values, showing a '?' or your prompt:

```text
10 INPUT "Your name"; N$
20 INPUT "Width, height"; W, H
30 PRINT "Hello "; N$; ", area"; W * H
```

Several values are typed separated by commas. LINE INPUT reads a whole
line into a string, commas included. Both wait for Enter.

For games, INKEY$ returns the key pressed without waiting, or "" when
none was; INPUT$(1) waits for one key without showing it. The arrow keys
give two characters, CHR$(0) followed by "H" (up), "P" (down), "K" (left)
or "M" (right), as on the PC. On boards, the buttons give the same keys.

```text
10 K$ = INKEY$: IF K$ = "" THEN 10
20 IF K$ = CHR$(0) + "H" THEN PRINT "up!"
30 IF K$ <> "q" THEN 10
```

Keys typed while a program runs are kept (up to 16) for the next INKEY$,
INPUT$ or INPUT.

The function keys F1 to F10 type commands, as in GW-BASIC: F1 types
"LIST ", F2 "RUN" and Enter, F3 LOAD", F4 SAVE", F5 CONT, F6 FILES, F7
TRON, F8 TROFF, F9 "KEY " and F10 SCREEN 0,0,0. KEY changes them, with
CHR$(13) for Enter, and KEY LIST shows them:

```text
KEY 4, "LOAD " + CHR$(34) + "SD:"
KEY 5, "LIST 100-200" + CHR$(13)
```

A key set to CHR$(3) acts as Ctrl-C. A program can read a function key
with INKEY$: it gets the key's text, or with KEY n, "" CHR$(0) followed
by ";" (F1) to "D" (F10). On the ODROID-GO, the MENU, VOLUME, SELECT and
START buttons are F1 to F4, set to Ctrl-C, backspace, Esc and BTKEYB
(see section 12).

### 8. Control flow

```text
GOTO 100                  continues at line 100
IF X > 10 THEN PRINT "big" ELSE PRINT "small"
IF A$ = "y" THEN 200      (THEN with a line number: GOTO)
FOR I = 1 TO 10 STEP 2 ... NEXT I
WHILE X < 100: X = X * 2: WEND
GOSUB 1000 ... RETURN     calls a subroutine and comes back
ON N GOTO 100, 200, 300   jumps to the Nth line
END, STOP                 end the program
```

Events call a subroutine when they happen, between two statements, as
in GW-BASIC: ON TIMER(s) GOSUB n every s seconds, ON KEY(k) GOSUB n
for a key, ON PIN(p) GOSUB n when a pin changes, ON HTTPD(port) GOSUB
n for each web request (see section 10). TIMER ON enables the timer,
TIMER STOP holds its events until TIMER ON, TIMER OFF ignores them
(KEY(k), PIN(p) and HTTPD ON, STOP, OFF the same). An event does not
interrupt its own subroutine, which ends with RETURN, and SLEEP ends
early for one. Unlike GW-BASIC, timer, pin and web events also happen
at the prompt once the program ended, so that a program may set them
up and END while the machine goes on serving; RUN, CLEAR, NEW and
editing the program stop them.

```text
10 ON TIMER(60) GOSUB 1000: TIMER ON
20 END
1000 PRINT "one more minute": RETURN
```

KEY 1 to 10 are the function keys F1 to F10, 11 to 14 the arrows up,
left, right and down, and 15 to 20 the characters chosen with KEY n,
c$. A trapped key is not seen by INKEY$ nor INPUT, and only while a
program runs: at the prompt the keys keep editing. On the ODROID-GO,
the cross is the arrows and MENU, VOLUME, SELECT, START are F1 to F4:

```text
10 ON KEY(11) GOSUB 1000: KEY(11) ON
20 KEY 15, " ": ON KEY(15) GOSUB 2000: KEY(15) ON
30 GOTO 30
1000 PRINT "up": RETURN
2000 PRINT "fire": RETURN
```

ON PIN(p [, edge]) GOSUB n watches a pin of a microcontroller for a
falling (edge 0), rising (1) or any (2, the default) change, caught by
an interrupt so that a short press is not missed; the changes during
the subroutine are dropped, a button's bounces with them. GOSUB 0
stops watching. Up to 8 pins, where the machine has interrupts:

```text
10 PINMODE 0, UP: ON PIN(0, 0) GOSUB 1000: PIN(0) ON
20 END
1000 PRINT "pressed": RETURN
```

FOR, WHILE and GOSUB may be nested about 20 deep together. DEF FN defines
your own functions in one line:

```text
10 DEF FNAREA(R) = 3.14159 * R ^ 2
20 PRINT FNAREA(2)
```

### 9. Data in the program

DATA lines hold values that READ takes one after the other; RESTORE
starts again from the first DATA line or a given one.

```text
10 FOR I = 1 TO 3: READ NAME$, AGE: PRINT NAME$; AGE: NEXT
20 DATA Ann, 31, Bob, 25, "Smith, J.", 40
```

### 10. Files

Programs may write and read text files, up to 4 at a time, each with a
number:

```text
10 OPEN "scores.txt" FOR OUTPUT AS #1
20 PRINT #1, "Ann"; 120
30 WRITE #1, "Bob", 95
40 CLOSE #1
50 OPEN "scores.txt" FOR INPUT AS #1
60 WHILE NOT EOF(1): LINE INPUT #1, L$: PRINT L$: WEND
70 CLOSE
```

FOR APPEND adds to the end of an existing file. WRITE # separates the
values with commas and puts strings in quotes, so that INPUT # can read
them back separately.

Files go to and from a computer with XMODEM or YMODEM on the serial
line, the one of the terminal (or the board's serial line when the text
is on a display). XRECV waits up to a minute for the computer to send a
file, with either; XSEND "name" sends one with XMODEM, YSEND "name" with
YMODEM. Then LOAD it as usual. YMODEM also gives the file's name and
exact size, so that XRECV alone, or with a directory such as "SD:" or
"games/", keeps the computer's name. With lrzsz on the computer,
picocom runs them with Ctrl-A Ctrl-S (send) and Ctrl-A Ctrl-R (receive):

```text
picocom -b 115200 --send-cmd "sb -vv" --receive-cmd "rb -vv" \
        /dev/ttyUSB0
```

```text
XRECV "SD:"             then Ctrl-A Ctrl-S and the file name
YSEND "scores.txt"      then Ctrl-A Ctrl-R
```

With XMODEM (sx and rx), XRECV needs a file name. XMODEM pads the end of
files with Ctrl-Z characters (26), which XRECV removes: a file really
ending with them loses them, which YMODEM avoids.

On a network (the Unix version, and the ESP32 once WIFI CONNECT has
joined one), files and strings also travel over HTTP, to and from a web
server. Any computer can serve a directory for a quick exchange, e.g.
with "python3 -m http.server 8000" (it only answers GET):

```text
HTTPRECV "http://192.168.1.10:8000/maze.bas", "SD:"
HTTPSEND "http://192.168.1.10:8000/scores.txt", "scores.txt"
T$ = HTTPGET$("http://192.168.1.10/temp?room=" + URLENC$(R$))
```

HTTPRECV keeps the URL's name when given none or a directory; HTTPSEND
needs a server accepting PUT. Only plain "http://" works, no HTTPS.
LISTEN 23 lets a telnet client take the console from another computer:
"telnet 192.168.1.20 23" there, then type as here; it gives it back on
leaving or with SYSTEM. Add a password: LISTEN 23, "secret".

ON HTTPD(port) GOSUB n makes a web server of a program. For each
request, line n is called with the connection open as the first free
file number (#1 when no file is open; ON HTTPD(80, #3) chooses it), and
what it prints there is the page, RETURN ending it. HTTPPATH$ is the
path asked for ("/temp"), HTTPQUERY$ what followed "?" ("room=1"),
still URL-encoded (see URLDEC$). Before printing, HTTPD 404 changes the
status, HTTPD 200, "text/html" the type (plain text by default). One
request is served at a time, the others waiting for RETURN; a browser
asking for several pages in a row is answered within milliseconds.

```text
10 ON HTTPD(80) GOSUB 1000: HTTPD ON
20 END
1000 IF HTTPPATH$ <> "/" THEN HTTPD 404: PRINT #1, "none": RETURN
1010 PRINT #1, "up for"; INT(TIMER); "seconds": RETURN
```

Many web services answer in JSON. JSONDEC$ picks a value out of it,
from a string or, for answers longer than 255 characters, from a file
named after "@":

```text
HTTPRECV "http://host/api/time", "t.json"
PRINT JSONDEC$("@t.json", "zone.name")
```

TYPE "t.json" shows the whole answer, to see which keys it has. On the
ESP32, such answers are better kept on the RAM disk, e.g. "RAM:t.json",
than written to the flash at each request.

A few public services answering over plain HTTP (they may change):

```text
' the time, in milliseconds since 1970
T$ = HTTPGET$("http://public-api.siyukatu.com/time.json")
PRINT JSONDEC$(T$, "time")
```

```text
' where the network connects from: city, time zone, coordinates
HTTPRECV "http://ip-api.com/json/", "ip.json"
C$ = JSONDEC$("@ip.json", "city")
PRINT C$; " "; JSONDEC$("@ip.json", "timezone")
LA$ = JSONDEC$("@ip.json", "lat"): LO$ = JSONDEC$("@ip.json", "lon")
PRINT LA$; " "; LO$
```

```text
' then the weather there, from these coordinates
U$ = "http://api.open-meteo.com/v1/forecast?latitude=" + LA$
U$ = U$ + "&longitude=" + LO$ + "&current=temperature_2m"
HTTPRECV U$, "w.json"
T$ = JSONDEC$("@w.json", "current.temperature_2m")
PRINT T$; JSONDEC$("@w.json", "current_units.temperature_2m")
```

### 11. Errors

A mistake stops the program with a message and the line number:

```text
Syntax error in 20
Division by zero in 140
```

Each error has a number (see ERROR in part II). A program can handle
errors itself: ON ERROR GOTO n sends it to line n when one happens, where
ERR is the error number and ERL its line; RESUME continues the program.

```text
10 ON ERROR GOTO 100
20 INPUT "Number"; N: PRINT 1 / N: END
100 PRINT "Not zero, please!": RESUME 20
```

### 12. Graphics, and what depends on the machine

Machines with a display, and ebasic on a computer, can draw: PSET for
points, LINE for lines and boxes, CIRCLE, PAINT to fill an area, DRAW
for shapes described by a string, and POINT to read a pixel's color.
Positions are in pixels, from (0, 0) at the top left; the size depends
on the display (often 320 x 240). Colors are 0 to 15 as for COLOR, and
on many machines up to 255, PALETTE choosing what each one looks like.

```text
10 SCREEN 1: CLS
20 LINE (20, 20)-(140, 100), 4, BF
30 CIRCLE (200, 120), 50, 14: PAINT (200, 120), 14
40 DRAW "BM10,200 C10 R50 U30 L50 D30"
```

On a computer, the picture is saved as an image file when ebasic exits
(option "-o picture.png"), which makes ebasic a little drawing language.
Without graphics, these keywords report "Illegal function call" or do
not exist.

Each machine may also have its own commands, for example PIN to switch a
pin of a microcontroller on and off, or SHELL to run a command of the
computer; HELP lists them with the others, and the documentation of
the machine describes them. BAUDRATE changes the speed of a serial terminal,
PEEK and POKE read and write the memory where the machine allows it.

The microcontroller boards (ESP32, ESP8266, Wio Terminal) share a set
of statements for their pins and the usual small devices; the README of
each board tells which pins are free:

```text
PIN n, v / PIN(n)           drive pin n to 0 or 1, or read it
PINMODE n, m                IN, OUT, OD (open drain), UP, DOWN, FLOAT
PULSE(n, lvl [, ms])        length in us of the next pulse at lvl
COUNT(n, ms [, edge])       edges seen during ms (RISE, FALL, ANY)
ADC(n)                      millivolts on an analog pin
DHT(n [, T|H [, type]])     temperature or humidity of a DHT22/DHT11
PWM n, freq [, duty]        a square wave (a servo, a dimmed LED)
I2C sda, scl [, khz]        the I2C bus, then I2CSCAN, I2CWRITE,
                            I2CREAD$(addr, n [, reg$])
RTC [UPDATE]                the clock read from a DS1307/DS3231
                            module, or written to it
WS2812 n, c [, c]...        the colors of a chain of WS2812
                            (NeoPixel) LEDs, &HRRGGBB each
CLCD "I2C", 16, 2           a character LCD (HD44780), then
                            CLCD x, y, text$ writes on it
```

```text
10 PINMODE 0, UP: PINMODE 2, OUT
20 PIN 2, 1 - PIN(0)             ' the LED follows the button
30 WS2812 4, &HFF0000, &H00FF00, &H0000FF, STRING$(21, 0)
40 GOTO 20
```

WS2812 takes one number &HRRGGBB per LED, the first LED first, or a
string of 3 bytes (red, green, blue) per LED: STRING$(30, 0) turns 10
LEDs off, which is handy to clear the end of a strip. Up to 300 LEDs.
ON PIN (see "Control flow") calls a subroutine when a pin changes.

On machines with a display and a serial port, the text goes to one of
them, the keys being accepted from both. It starts on the serial
terminal if one is connected, else on the display. CONSOLE "LCD" moves
it to the display and CONSOLE "SERIAL" back to the terminal, without
clearing either, so that a program can write on the display, with
LOCATE to choose where, while the terminal stays for typing:

```text
10 CONSOLE "LCD": CLS
20 LOCATE 15, 15: PRINT "Hello"
30 CONSOLE "SERIAL"
```

CONSOLE alone sends the text to where the last key came from: typed
on the terminal, to the terminal; on the buttons or a keyboard of the
machine, to the display. During a telnet session (LISTEN), the client
types too, wherever the text is: CONSOLE typed there brings the text
back to it, as does CONSOLE "NET" from elsewhere.

CONSOLE returns 1 while the text is on the display. When coming back
to a screen, the text continues where it was; on a screen used for the
first time, it starts on the last row. BRIGHTNESS n sets the display's
backlight from 0 (off) to 100.

With Bluetooth set up (port/esp32/README), a Bluetooth keyboard can type
instead of the terminal: put it in pairing mode and type BTKEYB (on the
ODROID-GO, press START, which is F4 and types it, as the line under the
banner says), then the number shown on the keyboard if asked. It
reconnects by itself later. BTKEYB DROP forgets it. BTKEYB UNLOAD
stops Bluetooth until the next RESET, which leaves more memory to
Wi-Fi (MEM shows the system's memory).

On the ESP32, WIFI CONNECT "network", "key" joins a Wi-Fi network (an
open one needs no key) and remembers it: WIFI CONNECT alone joins it
again, for instance at the start of an "autorun" program. WIFI shows
where it is, WIFI$ returns the address (or ""), WIFI SCAN lists the
networks around and WIFI OFF leaves. Then LISTEN and the HTTP
statements work (see "Files"). Once joined, the clock is set from a
time server (NTP), for DATE$ and TIME$: NTP shows the server and
whether the clock is set, NTP UPDATE asks it again and waits for the
answer, NTP "server" uses another server and NTP OFF none.

### 13. Limits

| Item | Limit |
| --- | --- |
| program, variables and strings | the "Bytes free" at startup |
| line numbers | 0 to 65529 |
| line length | 255 characters |
| string length | 255 characters |
| name length | 40 significant characters |
| array dimensions | 8 |
| FOR / WHILE / GOSUB nesting | about 20 together |
| open files | 4 |
| integer range | -2147483648 to 2147483647 |
| floating point | 7 digits, up to about 1E38 |

FRE(0) tells how much memory remains. On microcontrollers, keeping long
strings and large arrays modest leaves room for the program.

### 14. For GW-BASIC users

Most GW-BASIC programs run unchanged. The main differences: integers are
32-bit; there is no sound, no random access files (FIELD, GET, PUT), no
CHAIN, COMMON, OPTION BASE, WIDTH, nor ON COM, ON PEN, ON STRIG traps
(ON TIMER, ON KEY and ON PIN exist, ON TIMER also runs at the
prompt); the graphics have a single screen mode,
without VIEW, WINDOW, nor GET and PUT of images; programs are always
saved as text; keywords must be separated from names. TIMER does not
wrap at midnight, SLEEP accepts fractions of seconds. See [README](../README.md) for
the complete list.

## Part II - Keyword reference

**Notation:** `[ ]` encloses optional items, `|` separates alternatives, and `...` means that more items may follow. `n` is a number, `s$` a string, and `v` a variable.

- **Statement** keywords are used alone or after `IF ... THEN`.
- **Function** keywords are used in expressions.
- **Port** keywords only exist on some machines; the entry names the machine. `HELP` lists the keywords available on the current machine. See each machine's README for pin and device details.

Examples show what is typed, then what is printed.

### A

**`ABS(x)`** — *function*

Absolute value of x.

```basic
PRINT ABS(-3.5)
3.5
```

**`ADC(pin)`** — *port function*

Millivolts on an analog pin (ESP32, ESP8266, Wio); which pins have an ADC, and the range, depend on the board (its README). On the ESP32 with Wi-Fi on, only GPIO32 to 39.

```basic
PRINT ADC(34)
1650
```

**`AND`** — *operator*

True (-1) when both sides are true; on integers, bitwise AND.

```basic
IF A > 0 AND A < 10 THEN PRINT "digit"
PRINT 12 AND 10
8
```

**`APPEND`**

See OPEN.

**`AS`**

See OPEN and NAME.

**`ASC(s$)`** — *function*

Code of the first character of s$ ("Illegal function call" if s$ is empty). The reverse of CHR$.

```basic
PRINT ASC("A")
65
```

**`ATN(x)`** — *function*

Arc tangent of x, in radians.

```basic
PRINT ATN(1) * 4
3.141593
```

**`AUTO [start][, step]`** — *statement*

Proposes line numbers, from start (10) by step (10), while typing a program. A "*" after the number warns that the line exists: Enter on the empty rest keeps it. Ctrl-C or an empty new line stops.

```basic
AUTO 100, 5
```

### B

**`BAUDRATE [speed]`** — *statement*

Shows or changes the speed of the serial terminal, in bauds. Change the speed of your terminal to match right after.

```basic
BAUDRATE
115200
BAUDRATE 9600
```

**`BEEP`** — *statement*

Rings the terminal's bell.

```basic
IF ERR THEN BEEP
```

**`BRIGHTNESS n`** — *port statement, function*

Backlight of the display, from 0 (off) to 100 (ESP32 with a display, Wio); BRIGHTNESS returns the level. The Wio's backlight is only on or off.

```basic
BRIGHTNESS 30
```

**`BTKEYB [DROP | UNLOAD]`** — *port statement, function*

Bluetooth keyboard (ESP32 built with it, see its README): BTKEYB pairs with the nearest keyboard in pairing mode, which then reconnects by itself; BTKEYB DROP forgets it; BTKEYB UNLOAD stops Bluetooth until RESET, leaving its memory to Wi-Fi. BTKEYB returns -1 while a keyboard is connected.

```basic
BTKEYB
```

### C

**`CDBL(x)`** — *function*

x as a floating point number (double precision when the machine has it).

```basic
PRINT CDBL(5) / 3
```

**`CHARSET ["UTF8" | "LATIN1" | "CP437"]`** — *statement*

Shows or sets the character set of the terminal, normally detected at startup.

```basic
CHARSET
UTF8
CHARSET "LATIN1"
```

**`CHDIR ["directory"]`** — *statement*

Changes the current directory, also to another device ("SD:", "FLASH:", "RAM:"). The names without device are then taken from it, and FILES lists it; ".." goes up, a name starting with '/' starts from the top of the device. CHDIR alone shows it ("/" for the top on a machine without devices). "Path not found" when it does not exist.

```basic
CHDIR "SD:games": FILES
CHDIR
```

**`CHR$(n)`** — *function*

The character of code n (0 to 255). The reverse of ASC.

```basic
PRINT CHR$(65); CHR$(3)        A followed by a heart
PRINT CHR$(7)                  rings the bell
```

**`CINT(x)`** — *function*

x rounded to the nearest integer (halves away from zero).

```basic
PRINT CINT(2.5); CINT(-2.7)
3 -3
```

**`CIRCLE [STEP](x, y), r [, [color] [, [start] [, [end] [, aspect]]]]`** — *graphics statement*

Draws a circle of radius r centered on (x, y). start and end, in radians counterclockwise from the right, draw an arc; a negative angle also draws the radius to the center. aspect (height / width) draws an ellipse.

```basic
CIRCLE (160, 120), 50, 14
CIRCLE (160, 120), 50, 12, 0, 3.14159         upper half
CIRCLE (160, 120), 50, 10, , , .5             flat ellipse
```

**`CLCD bus$, cols, rows [, ...] | x, y, text$ | word ...`** — *port statement*

Drives a character LCD of the HD44780 kind: 1, 2 or 4 lines of 8 to 40 characters, 80 at most (ESP32, ESP8266, Wio). It is set up once:

```basic
CLCD "I2C", cols, rows [, addr [, map$]]
    a PCF8574 "I2C backpack" (address &H27 by default, &H3F for a PCF8574A),
    on the bus opened by I2C first
CLCD "GPIO", cols, rows, rs, e, d4, d5, d6, d7
    wired in 4 bits, R/W to the ground
CLCD "595", cols, rows, data, clock [, latch [, map$]]
    through a 74HC595 shift register; without latch, the 2-wire wiring where
    E is data AND Q7 (a diode and a resistor)
```

then:

```basic
CLCD x, y, text$          writes text$ at column x of line y (from 0),
                          cut at the end of the line
CLCD CLS                  clears it
CLCD CURSOR x, y [, m]    the cursor there: 0 hidden, 1 underline
                          (the default), 2 blinking block
CLCD LIGHT on             the backlight on (not 0) or off (backpacks)
CLCD CHAR n, r0, ..., r7  the glyph of CHR$(n), n from 0 to 7:
                          8 rows of 5 pixels, 16 the leftmost
CLCD OFF                  forgets it; CLCD alone shows how it is set
```

map$ tells which bit of the PCF8574 or 74HC595 goes to RS, R/W, E, the backlight, D4, D5, D6 and D7, "-" for none: "01234567" for the usual backpacks, "1-276543" for a 74HC595 with latch (Adafruit's), "2--13456" for the 2-wire one. The degree sign of CHR$(248) is shown as the LCD's. A 16x1 display is often wired as 8x2: set it up as 8 columns and 2 lines, the right half being line 1.

```basic
I2C 21, 22: CLCD "I2C", 16, 2
CLCD 0, 0, "Temp " + STR$(T) + CHR$(248) + "C"
```

**`CLEAR`** — *statement*

Erases all variables and arrays and closes the files. The program is kept. GW-BASIC's arguments are accepted and ignored.

```basic
CLEAR
```

**`CLOSE [[#]n [, [#]n]...]`** — *statement*

Closes the given files, or all of them.

```basic
CLOSE #1
CLOSE
```

**`CLS`** — *statement*

Clears the screen (and the graphics) with the background color, the cursor goes to the top left.

```basic
COLOR 15, 1: CLS
```

**`COLOR [foreground] [, background]`** — *statement*

Sets the colors of the text which follows (0 to 15, see 6.; +16 blinks), and the default colors of the graphics. Alone, restores the normal colors.

```basic
COLOR 14: PRINT "yellow"
COLOR 0, 7: PRINT " reversed ": COLOR
```

**`CONSOLE ["LCD" | "SERIAL" | "NET"]`** — *port statement, function*

Where the text goes on a machine with a display and a terminal (ESP32 with a display, Wio, Unix with -L): "LCD" the display, "SERIAL" the terminal, "NET" the telnet client of LISTEN; alone, where the last key came from. CONSOLE returns 1 while the text is on the display. See "Graphics, and what depends on the machine".

```basic
CONSOLE "LCD": LOCATE 1, 1: PRINT "Hello": CONSOLE "SERIAL"
```

**`CONT`** — *statement*

Continues a program stopped by STOP or Ctrl-C, unless it was modified since or ended ("Can't continue").

```basic
CONT
```

**`COPY "source", "destination"`** — *statement*

Copies a file, also from a device to another. When the destination is a device or a directory ("SD:", "RAM:", "games/"), the copy keeps the source's name. An existing destination is replaced; copying a file onto itself is "File already exists". ^C stops, leaving no partial copy.

```basic
COPY "game.bas", "SD:backup/"
COPY "RAM:ebasic.fw", "SD:odroid/firmware/"
```

**`COS(x)`** — *function*

Cosine of x (radians).

```basic
PRINT COS(0)
1
```

**`COUNT(pin, ms [, edge])`** — *port function*

Edges seen on a pin during ms milliseconds (ESP32, ESP8266, Wio): RISE (the default), FALL or ANY, as a word or a string. The frequency in Hz is the count times 1000 / ms.

```basic
PRINT COUNT(5, 1000)
50
```

**`CSNG(x)`** — *function*

x as a single precision floating point number.

```basic
PRINT CSNG(1) / 3
.3333333
```

**`CSRLIN`** — *function*

Row of the cursor, from 1 at the top.

```basic
R = CSRLIN: LOCATE R, 40: PRINT "|"
```

### D

- **`DATE$`** — *function*
- **`DATE$ = date$`** — *statement*

Today's date as "MM-DD-YYYY", as in GW-BASIC, in local time (UTC on boards until ENVIRON "TZ=..." sets their zone). A board counts from 01-01-1970 at startup until its clock is set by the network (WIFI CONNECT, then NTP), by RTC, or by assigning DATE$ and TIME$. DATE$ = "MM-DD-YYYY" (or MM-DD-YY, or with '/') changes the date; years 00 to 79 are 2000 to 2079. On a computer it only changes ebasic's clock. See TIME$.

```basic
PRINT "Today is "; DATE$
DATE$ = "12-25-2026"
```

**`DATA item [, item]...`** — *statement*

Values for READ: numbers, or strings (quotes are needed when they contain commas, colons or leading spaces). Never executed.

```basic
DATA 3, 1.5, Hello, "Smith, John"
```

**`DEF FNname[(param [, param]...)] = expression`** — *statement*

Defines a function of one line, used as FNname(...). The parameters are local to it. Only in a program.

```basic
10 DEF FNMAX(A, B) = -(A > B) * A - (A <= B) * B
20 PRINT FNMAX(3, 8)
8
```

**`DEFDBL, DEFINT, DEFSNG, DEFSTR letter[-letter] [, ...]`** — *statement*

Variables without suffix whose name starts with these letters become double, integer, single or string.

```basic
DEFINT I-N: DEFSTR S
I = 7.6: S = "text": PRINT I; S
8 text
```

**`DELETE [first] [- [last]]`** — *statement*

Deletes lines of the program.

```basic
DELETE 100              line 100
DELETE 200-300          lines 200 to 300
DELETE -50              lines up to 50
```

**`DHT(pin [, what [, type]])`** — *port function*

Temperature in degrees C (what = T, the default) or relative humidity in % (H) from a DHT22 (type 22, the default) or DHT11 (11) sensor on a pin (ESP32, ESP8266, Wio). Two readings within 2 s give the same measure; "Device Timeout" when no sensor answers.

```basic
PRINT DHT(4); "C"; DHT(4, H); "%"
```

**`DIM v(size [, size]...) [, ...]`** — *statement*

Creates arrays with elements 0 to size in each dimension (up to 8 dimensions).

```basic
DIM A(100), GRID%(9, 9), N$(20)
```

**`DRAW s$`** — *graphics statement*

Draws from the last point following the commands of s$:

```basic
U, D, L, R [n]   up, down, left, right by n pixels (1)
E, F, G, H [n]   diagonals: up-right, down-right, down-left,
                 up-left
M x,y            to the point (x, y); M+x,-y moves relatively
B (prefix)       moves without drawing: BM100,50
N (prefix)       draws and comes back: NU10
C n              color n
S n              scale: lengths are multiplied by n / 4
A n              rotation by n * 90 degrees (0 to 3)
TA n             rotation by n degrees
P c,b            paints with color c up to border color b
DRAW "BM50,50 C14 R40 D40 L40 U40"         a square
DRAW "BM160,120 TA45 C12 U30"               a slanted line
```

### E

**`EDIT n`** — *statement*

Shows line n with the cursor on it, ready to be changed.

```basic
EDIT 120
```

**`ELSE`**

See IF.

**`END`** — *statement*

Ends the program. Optional on the last line.

```basic
999 END
```

- **`ENVIRON "name=value"`** — *statement*
- **`ENVIRON$(name$)`** — *function*

ENVIRON sets a variable of the environment, as in GW-BASIC ("name=" removes it); ENVIRON$ returns one, "" when not set. TZ gives the time zone of DATE$ and TIME$ as a POSIX rule: the zone's name, its offset WEST of UTC (so -1 is one hour east), then the name of the summer time and when it starts and ends (month, week, day, and the hour if not 2:00). On a board, put it in the "autorun" program (the ESP32 also has a default zone in its configuration). Not on nolibc builds, which only read the environment.

```basic
ENVIRON "TZ=CET-1CEST,M3.5.0,M10.5.0/3"     ' central Europe
ENVIRON "TZ=GMT0BST,M3.5.0/1,M10.5.0"       ' UK
ENVIRON "TZ=EST5EDT,M3.2.0,M11.1.0"         ' US east coast
PRINT ENVIRON$("TZ")
```

**`EOF(n)`** — *function*

True (-1) when file #n has no more data to read.

```basic
WHILE NOT EOF(1): LINE INPUT #1, L$: PRINT L$: WEND
```

**`EQV`** — *operator*

True when both sides are equally true or false (bitwise).

```basic
PRINT (1 = 1) EQV (2 = 2)
-1
```

**`ERASE array [, array]...`** — *statement*

Deletes arrays, which may then be dimensioned again.

```basic
ERASE A, N$: DIM A(500)
```

**`ERL`** — *function*

In an error handler (ON ERROR GOTO), the line number of the error. See also ERR.

```basic
100 PRINT "error"; ERR; "at line"; ERL: RESUME NEXT
```

**`ERR`** — *function*

In an error handler (ON ERROR GOTO), the error number. See also ERL.

```basic
100 PRINT "error"; ERR; "at line"; ERL: RESUME NEXT
```

**`ERROR n`** — *statement*

Raises error n, as if it had happened. Common numbers: 2 Syntax error, 5 Illegal function call, 6 Overflow, 7 Out of memory, 9 Subscript out of range, 11 Division by zero, 13 Type mismatch, 24 Device Timeout, 53 File not found, 62 Input past end, 68 Device unavailable, 70 Permission Denied, 80 Device in use.

```basic
IF N < 0 THEN ERROR 5
```

**`EXP(x)`** — *function*

e (2.718282) raised to the power x.

```basic
PRINT EXP(1)
2.718282
```

### F

**`FILES ["pattern" | "dir"]`** — *statement*

Lists the files, with '*' (any characters) and '?' (one character) in the pattern. Directories end with '/'.

```basic
FILES
FILES "*.bas"
FILES "SD:"
```

**`FIX(x)`** — *function*

x without its fractional part (towards zero).

```basic
PRINT FIX(-2.7)
-2
```

**`FN`**

See DEF FN.

**`FOR v = start TO end [STEP increment] ... NEXT [v]`** — *statement*

Repeats the statements up to NEXT with v going from start to end (increment 1 by default, may be negative or fractional). The body is skipped when start is already past end.

```basic
FOR I = 1 TO 5: PRINT I;: NEXT
1  2  3  4  5
FOR X = 10 TO 0 STEP -2.5: PRINT X;: NEXT
```

**`FRE(x)`** — *function*

Bytes of free memory. FRE("") first compacts the strings.

```basic
PRINT FRE(0)
```

### G

**`GOSUB n`** — *statement*

Calls the subroutine at line n, which ends with RETURN.

```basic
10 GOSUB 100: PRINT "back": END
100 PRINT "in the subroutine": RETURN
```

**`GOTO n`** — *statement*

Continues at line n.

```basic
50 GOTO 10
```

### H

**`HELP`** — *statement*

Lists all the keywords, and the commands of the machine.

```basic
HELP
```

**`HEX$(n)`** — *function*

n written in hexadecimal.

```basic
PRINT HEX$(255)
FF
```

- **`HTTPD ON | OFF | STOP`** — *statement*
- **`HTTPD status [, type$]`**

Enables the requests of ON HTTPD, ignores them, or holds them until HTTPD ON (they wait meanwhile). In the subroutine, before it prints, HTTPD status [, type$] sets the answer's status (200) and type ("text/plain; charset=utf-8").

```basic
HTTPD 200, "application/json"
```

**`HTTPGET$(url$)`** — *function*

The page at url$ (GET), up to 255 characters ("String too long" beyond). Only "http://host[:port]/path" URLs are allowed.

```basic
PRINT HTTPGET$("http://192.168.1.10/hello.txt")
```

Some public services answer in plain text, e.g. the current time in milliseconds since 1970. Its 13 digits are more than a number keeps (7): work on the string, e.g. LEFT$(T$, 10) for the seconds.

```basic
PRINT HTTPGET$("http://public-api.siyukatu.com/time.txt")
1795895036058
```

**`HTTPPATH$`** — *function*

In the subroutine of ON HTTPD, the path of the request, decoded: "/a b" for "http://board/a%20b?x=1".

```basic
IF HTTPPATH$ = "/temp" THEN GOSUB 2000
```

**`HTTPPOST$(url$, data$)`** — *function*

Sends data$ as a form (POST, application/x-www-form-urlencoded) and returns the answer, as HTTPGET$ does. Build data$ with URLENC$.

```basic
R$ = HTTPPOST$("http://host/log", "t=" + URLENC$(STR$(T)))
```

**`HTTPPUT url$, data$`** — *statement*

Stores data$ at url$ on the server (PUT).

```basic
HTTPPUT "http://host/kv/score", STR$(S)
```

**`HTTPQUERY$`** — *function*

In the subroutine of ON HTTPD, what followed "?" in the request, as sent: "x=1" for "http://board/a%20b?x=1". See URLDEC$.

```basic
Q$ = HTTPQUERY$
```

**`HTTPRECV url$ [, "file" | "directory/" | "SD:"]`** — *statement*

Downloads url$ into a file (GET). Without a name, or with a directory, the last part of the URL's path is the name. The file is only created once the server answered.

```basic
HTTPRECV "http://192.168.1.10:8000/maze.bas", "SD:"
```

**`HTTPSEND url$, "file"`** — *statement*

Uploads a file to url$ (PUT); the server must accept PUT.

```basic
HTTPSEND "http://host/up/scores.txt", "scores.txt"
```

**`HTTPSTS`** — *function*

The HTTP status of the last request made by HTTPRECV, HTTPSEND, HTTPPUT, HTTPGET$ or HTTPPOST$: 200 when it worked, 404 when the server has no such file, 0 when no answer came. A status other than 2xx is also an error: 404 "File not found", 401 and 403 "Permission Denied", others "Device I/O Error". No connection gives "Device unavailable", 10 seconds without data "Device Timeout".

```basic
HTTPPUT "http://host/kv/a", "1": PRINT HTTPSTS
201
```

### I

- **`I2C sda, scl [, khz]`** — *port statement*
- **`I2C OFF`**

Opens the I2C bus on two pins, at 100 kHz by default (ESP32, ESP8266, Wio), for I2CSCAN, I2CWRITE, I2CREAD$ and RTC; I2C OFF frees the pins, I2C alone shows the bus.

```basic
I2C 21, 22
```

**`I2CREAD$(address, n [, data$])`** — *port function*

Writes data$ (usually a register number, CHR$(r)) to the I2C device at address if given, then reads n bytes (1 to 255) from it. A device which does not answer gives "Device I/O Error". See I2C.

```basic
T$ = I2CREAD$(&H48, 2, CHR$(0)): PRINT ASC(T$)
```

**`I2CSCAN`** — *port statement*

Lists the addresses of the I2C devices which answer, in hex. See I2C.

```basic
I2CSCAN
&H3C &H68
```

**`I2CWRITE address, data$`** — *port statement*

Writes the bytes of data$ to the I2C device at address. See I2C.

```basic
I2CWRITE &H3C, CHR$(0) + CHR$(&HAF)
```

- **`IF condition THEN statements | n [ELSE statements | n]`** — *statement*
- **`IF condition GOTO n [ELSE ...]`**

Executes what follows THEN when the condition is true (not 0), what follows ELSE otherwise. A line number alone means GOTO. Everything up to the end of the line belongs to the IF.

```basic
IF A < 0 THEN PRINT "negative": A = -A
IF K$ = "y" THEN 100 ELSE 200
```

**`IMP`** — *operator*

Logical implication: false only when the left side is true and the right side false (bitwise).

```basic
PRINT 0 IMP 0
-1
```

**`INKEY$`** — *function*

The key pressed, without waiting, or "" if none. Arrows give CHR$(0) followed by "H", "P", "K" or "M". A function key gives its text (see KEY), or CHR$(0) followed by ";" (F1) to "D" (F10) if it has none.

```basic
10 K$ = INKEY$: IF K$ = "" THEN 10
20 PRINT "you pressed "; K$
```

**`INPUT [;] ["prompt" ; | ,] v [, v]...`** — *statement*

Waits for values typed and Enter. The prompt is followed by "? " when followed by ';', by nothing with ','. Several values are separated by commas; strings may be in quotes.

```basic
INPUT "Age"; A
INPUT "Point (x,y): ", X, Y
```

**`INPUT #n, v [, v]...`** — *statement*

Reads values from file #n, separated by commas or line ends.

```basic
INPUT #1, NAME$, SCORE
```

**`INPUT$(n [, [#]f])`** — *function*

Waits for n characters typed (not shown), or reads them from file f.

```basic
K$ = INPUT$(1)
H$ = INPUT$(10, #1)
```

**`INSTR([start,] s$, t$)`** — *function*

Position of t$ in s$ (from character start), 0 if absent.

```basic
PRINT INSTR("HELLO", "L")
3
PRINT INSTR(4, "HELLO", "L")
4
```

**`INT(x)`** — *function*

Largest integer not above x.

```basic
PRINT INT(2.7); INT(-2.5)
2 -3
```

### J

**`JSONDEC$(doc$, path$)`** — *function*

The value at path$ in the JSON text doc$, or in a file when doc$ is "@" followed by its name (for texts longer than a string). path$ names the keys from the top, separated with ".", and the elements of arrays with [n] counted from 0; "" is the whole text. A string comes back without its quotes and escapes (UTF-8 and \u converted, '?' for characters outside of the charset), a number, true, false and null as their text, an object or an array as its JSON text (without blanks, its strings as received), which JSONDEC$ can read again. A missing key gives "". A value longer than 255 characters is "String too long".

```basic
A$ = JSONDEC$("@w.json", "list[0].main.temp")
PRINT JSONDEC$("[3, 4]", "[1]")
4
```

**`JSONENC$(s$)`** — *function*

s$ as a JSON string: within quotes, with \" \\ \n \r \t, and the other characters out of ASCII as \uXXXX, ready to be sent:

```basic
Q$ = CHR$(34)
D$ = "{" + Q$ + "name" + Q$ + ":" + JSONENC$(N$) + "}"
```

### K

- **`KEY n, s$`** — *statement*
- **`KEY LIST`**

Sets the text typed by function key n (1 to 10, up to 15 characters), CHR$(13) standing for Enter; for n from 15 to 20, the character trapped as KEY(n) by ON KEY. KEY LIST shows F1 to F10 as KEY statements. The defaults are those of GW-BASIC (F1 "LIST ", F2 "RUN" and Enter...), but F6 types FILES; the ODROID-GO's buttons set their own (port/esp32/README). KEY ON and KEY OFF are accepted and do nothing: the line of the keys at the bottom of the screen is not shown.

```basic
KEY 2, "RUN" + CHR$(13)
KEY 1, CHR$(3)         F1 now stops the program, as Ctrl-C
```

**`KEY(n) ON | OFF | STOP`** — *statement*

As TIMER ON, OFF and STOP for the events of ON KEY.

```basic
KEY(11) STOP
```

**`KILL "file"`** — *statement*

Deletes a file (".bas" is not added).

```basic
KILL "old.bas"
```

### L

**`LEFT$(s$, n)`** — *function*

The first n characters of s$.

```basic
PRINT LEFT$("HELLO", 2)
HE
```

**`LEN(s$)`** — *function*

Number of characters of s$.

```basic
PRINT LEN("HELLO")
5
```

**`LET v = expression`** — *statement*

Assignment; LET may be omitted.

```basic
LET A = 5
B$ = "x" + STR$(A)
```

**`LINE [[STEP](x1, y1)] - [STEP](x2, y2) [, [color] [, B | BF]]`** — *graphics statement*

Draws a line, or a box (B), or a filled box (BF). Without the first point, starts from the last point drawn. STEP on the second point makes it relative to the first one.

```basic
LINE (0, 0)-(319, 239), 15
LINE (10, 10)-STEP(50, 30), 4, BF
LINE -(100, 100)
```

- **`LINE INPUT [;] ["prompt";] v$`** — *statement*
- **`LINE INPUT #n, v$`**

Reads a whole line, commas and quotes included, from the keyboard or from file #n.

```basic
LINE INPUT "Sentence: "; S$
LINE INPUT #1, L$
```

**`LIST [first] [- [last]]`** — *statement*

Shows the program, or some of its lines.

```basic
LIST
LIST 100-200
LIST 500-
```

- **`LISTEN [port [, password$]]`** — *statement*
- **`LISTEN OFF`**

Waits for telnet clients on a TCP port: while the console waits in direct mode, the first one takes it over (after giving the password if one is set), and gives it back when it leaves or types SYSTEM. The program and the variables stay. LISTEN alone shows the port, LISTEN OFF stops. Only one port at a time ("Device in use").

```basic
LISTEN 23, "secret"
```

**`LOAD "file" [, R] [, U]`** — *statement*

Replaces the program in memory by a file (".bas" is added to names without a dot). R runs it, U converts it from UTF-8.

```basic
LOAD "poker"
LOAD "SD:tools/sort", R
```

**`LOCATE [row] [, column]`** — *statement*

Moves the cursor (1, 1 is the top left). A missing value is kept.

```basic
LOCATE 12, 30: PRINT "middle"
LOCATE , 1
```

**`LOF(n)`** — *function*

Size of file #n, in bytes.

```basic
PRINT LOF(1)
```

**`LOG(x)`** — *function*

Natural logarithm of x (x > 0).

```basic
PRINT LOG(100) / LOG(10)
2
```

### M

**`MEM`** — *port statement*

Shows the system's memory left on the ESP32 (FRE shows BASIC's): the heap, its largest block and its lowest point since startup, then the RAM usable for DMA, and the PSRAM.

```basic
MEM
```

**`MERGE "file" [, U]`** — *statement*

Adds the lines of a file to the program; lines with the same number are replaced.

```basic
MERGE "subs"
```

**`MID$(s$, start [, n])`** — *function*

n characters of s$ (or all the rest) from position start (1 is the first).

```basic
PRINT MID$("HELLO", 2, 3)
ELL
```

**`MID$(v$, start [, n]) = s$`** — *statement*

Replaces characters of v$ from position start by those of s$, without changing its length.

```basic
A$ = "HELLO": MID$(A$, 2, 2) = "EY": PRINT A$
HEYLO
```

**`MILLIS`** — *port function*

Milliseconds since ebasic started (Unix).

```basic
T = MILLIS: GOSUB 1000: PRINT MILLIS - T; "ms"
```

**`MKDIR "directory"`** — *statement*

Creates a directory, where the device has them (not the RAM disk, nor the ESP8266's flash). "Path/File access error" if the name exists, "Path not found" if what should hold it does not.

```basic
MKDIR "SD:games"
```

**`MOD`** — *operator*

Remainder of the division of integers.

```basic
PRINT 17 MOD 5
2
```

### N

**`NAME "old" AS "new"`** — *statement*

Renames a file.

```basic
NAME "test.bas" AS "game.bas"
```

**`NEW`** — *statement*

Erases the program and the variables.

```basic
NEW
```

**`NEXT [v [, v]...]`** — *statement*

End of a FOR loop. NEXT J, I ends two loops.

```basic
FOR I = 1 TO 3: FOR J = 1 TO 3: PRINT I * J;: NEXT J, I
```

**`NOT`** — *operator*

Logical negation (bitwise on integers: NOT 0 is -1).

```basic
IF NOT EOF(1) THEN INPUT #1, A
```

**`NTP [UPDATE | OFF | server$]`** — *port statement*

The time server which sets the clock for DATE$ and TIME$ once WIFI CONNECT joined a network (ESP32, Wio; pool.ntp.org by default). NTP alone shows the server and whether the clock is set; NTP UPDATE asks the time again and waits for it (15 s at most, "Device Timeout" else; "Device unavailable" without network); NTP server$ uses another server; NTP OFF none.

```basic
NTP "time.google.com": NTP UPDATE: PRINT TIME$
```

### O

**`OCT$(n)`** — *function*

n written in octal.

```basic
PRINT OCT$(8)
10
```

**`ON ERROR GOTO n`** — *statement*

From now on, an error jumps to line n instead of stopping the program; ON ERROR GOTO 0 restores the normal behavior. See RESUME.

```basic
10 ON ERROR GOTO 900
```

**`ON HTTPD(port [, #n]) GOSUB line`** — *statement*

Listens for HTTP requests on port: once HTTPD ON, each one calls line, the connection open as file #n (default: the first free one). PRINT #n writes the page, RETURN sends it; GOSUB 0 stops listening. See section 10.

```basic
ON HTTPD(80) GOSUB 1000: HTTPD ON
```

**`ON KEY(n) GOSUB line`** — *statement*

Once KEY(n) ON, calls line when key n is typed while a program runs: 1 to 10 F1 to F10, 11 to 14 the arrows up, left, right, down, 15 to 20 the characters set with KEY n, c$. See section 8.

```basic
ON KEY(1) GOSUB 900: KEY(1) ON
```

**`ON PIN(pin [, edge]) GOSUB line`** — *statement*

Once PIN(pin) ON, calls line when the pin falls (edge 0), rises (1) or changes (2, the default), up to 8 pins on the machines with interrupts; GOSUB 0 forgets the pin. See section 8.

```basic
ON PIN(0, 0) GOSUB 700: PIN(0) ON
```

**`ON x GOTO | GOSUB n1 [, n2]...`** — *statement*

Jumps to (or calls) the first line when x is 1, the second when x is 2...; goes on with the next statement when there is no such line.

```basic
ON CHOICE GOSUB 100, 200, 300
```

**`ON TIMER(seconds) GOSUB line`** — *statement*

Once TIMER ON, calls line every seconds (0.01 to 86400). See section 8.

```basic
ON TIMER(10) GOSUB 500: TIMER ON
```

- **`OPEN "file" FOR INPUT | OUTPUT | APPEND AS [#]n`** — *statement*
- **`OPEN "I" | "O" | "A", [#]n, "file"`**

Opens a text file as number n (1 to 4): to read it, to write a new one, or to add to its end.

```basic
OPEN "log.txt" FOR APPEND AS #2
OPEN "I", #1, "data.txt"
```

**`OR`** — *operator*

True when one side is true; bitwise OR on integers.

```basic
IF K$ = "q" OR K$ = "Q" THEN END
```

**`OUTPUT`**

See OPEN.

### P

**`PAINT [STEP](x, y) [, [color] [, border]]`** — *graphics statement*

Fills the area around (x, y) up to pixels of the border color (by default, the fill color).

```basic
CIRCLE (100, 100), 40, 15: PAINT (100, 100), 4, 15
```

**`PALETTE [n, &HRRGGBB]`** — *graphics statement*

Changes what color n looks like, given as red, green and blue intensities (00 to FF each). Alone, restores all the colors.

```basic
PALETTE 100, &HFF8000
orange
PALETTE
```

**`PEEK(address)`** — *function*

The byte at an address of the memory, where the machine allows it.

```basic
PRINT PEEK(1000)
```

- **`PIN pin, v`** — *port statement, function*
- **`PIN(pin)`**

PIN pin, v drives a pin high (v not 0) or low; PIN(pin) reads its level (ESP32, ESP8266, Wio; on Unix 32 simulated pins). The pins the board uses itself (flash, console, display...) are refused. See also PINMODE and ON PIN.

```basic
PIN 2, 1: PRINT PIN(0)
```

**`PIN(pin) ON | OFF | STOP`** — *statement*

As TIMER ON, OFF and STOP for the events of ON PIN.

**`PINMODE pin, mode`** — *port statement*

Sets a pin as IN, OUT, OD (open drain), or its pull resistor UP, DOWN or FLOAT; the mode is a word or a string (ESP32, ESP8266, Wio).

```basic
PINMODE 0, UP: PINMODE 2, OUT
```

**`POINT(x, y)`** — *function*

Color of the pixel at (x, y), -1 outside the screen.

```basic
IF POINT(X, Y) = 0 THEN PSET (X, Y), 14
```

**`POKE address, byte`** — *statement*

Writes a byte in the memory, where the machine allows it.

```basic
POKE 1000, 255
```

**`POS(x)`** — *function*

Column of the cursor, from 1; x is not used.

```basic
PRINT "abc"; POS(0)
```

**`PRESET [STEP](x, y) [, color]`** — *graphics statement*

Like PSET, in the background color by default.

```basic
PRESET (10, 10)
```

- **`PRINT [items] [; | ,]`** — *statement*
- **`? [items]`**

Prints values; ';' joins them, ',' goes to the next 14-column zone, TAB(n) to column n, SPC(n) prints spaces. A final ';' or ',' stays on the line. '?' is short for PRINT.

```basic
PRINT "Total:"; T, "Mean:"; T / N
? "No new line ";
```

- **`PRINT #n, [items]`** — *statement*
- **`PRINT #n, USING format$; items`**

Prints into file #n.

```basic
PRINT #1, "Score"; S
```

**`PRINT USING format$; items`** — *statement*

Prints numbers and strings according to format$:

```basic
#       a digit             .     the decimal point
,       thousands separator +     sign (first or last)
-       trailing minus      **    fills with '*'
$$      floating '$'        ^^^^  exponent notation
!       first character     &     the whole string
\  \    as many characters as the width between the '\'
_       prints the next character as it is
```

Numbers too wide for the field are printed with a leading '%'.

```basic
PRINT USING "###.##"; 3.14159
3.14
PRINT USING "$$###.##"; 12.5
$12.50
PRINT USING "Name: \    \!"; "Johnson"; "X"
```

**`PSET [STEP](x, y) [, color]`** — *graphics statement*

Draws a point, in the color of COLOR by default. STEP is relative to the last point.

```basic
PSET (160, 120), 14
PSET STEP(1, 0)
```

**`PULSE(pin, level [, ms])`** — *port function*

Length in microseconds of the next pulse at level (0 or 1) on a pin, like Arduino's pulseIn() (ESP32, ESP8266, Wio): a pulse already there is skipped. 0 when none ended within ms (1000 by default).

```basic
PIN 5, 1: PIN 5, 0: D = PULSE(18, 1) / 58: PRINT D; "cm"
```

**`PWM pin, freq [, duty]`** — *port statement*

A square wave of freq Hz on a pin, high during duty % of the period (50 by default, with decimals); PWM pin, 0 stops it (ESP32, ESP8266, Wio). 7.5 % at 50 Hz is a servo's middle (1.5 ms). The pins and frequencies allowed depend on the board (its README).

```basic
PWM 13, 50, 7.5
```

### R

**`RANDOMIZE [seed]`** — *statement*

Starts a new series of random numbers; without seed, from the clock, so that each run differs. The same seed gives the same series.

```basic
RANDOMIZE
RANDOMIZE 42
```

**`READ v [, v]...`** — *statement*

Takes the next values of the DATA lines ("Out of DATA" at the end).

```basic
READ N$, AGE
```

- **`REM text`** — *statement*
- **`' text`**

A remark, ignored up to the end of the line.

```basic
10 REM *** main loop ***
20 X = 0  ' reset
```

**`RENUM [new] [, [old] [, step]]`** — *statement*

Renumbers the program from line old (0) on as new (10), by step (10), updating the line numbers in GOTO, GOSUB, THEN, ELSE, RESTORE, RESUME and RUN.

```basic
RENUM
RENUM 1000, 500, 5
```

**`RESET`** — *port statement*

Restarts the board (ESP32, ESP8266, Wio).

```basic
RESET
```

**`RESTORE [n]`** — *statement*

Next READ takes the first DATA of the program, or of line n.

```basic
RESTORE 200
```

**`RESUME [0 | NEXT | n]`** — *statement*

Ends an error handler: retries the statement which failed (RESUME or RESUME 0), goes on after it (NEXT), or continues at line n.

```basic
900 PRINT "Bad value": RESUME NEXT
```

**`RETURN [n]`** — *statement*

Ends a subroutine: back after the GOSUB, or to line n.

```basic
1090 RETURN
```

**`RIGHT$(s$, n)`** — *function*

The last n characters of s$.

```basic
PRINT RIGHT$("HELLO", 3)
LLO
```

**`RMDIR "directory"`** — *statement*

Removes an empty directory. "Path/File access error" if it holds files or the current directory (CHDIR), "Path not found" if it does not exist.

```basic
RMDIR "SD:old"
```

**`RND [(x)]`** — *function*

A random number from 0 to just below 1. RND(0) repeats the last one, a negative x starts a series given by x.

```basic
D = INT(RND * 6) + 1           a die
```

**`RTC [UPDATE]`** — *port statement*

RTC sets the board's clock from a DS1307 or DS3231 clock module on the I2C bus (see I2C), for DATE$ and TIME$ without a network; RTC UPDATE writes the board's clock to the module, once set by NTP or DATE$ and TIME$ (ESP32, ESP8266, Wio). "Device unavailable" when the module's time was never set or was lost. The module keeps UTC.

```basic
I2C 4, 5: RTC: PRINT DATE$; " "; TIME$
```

**`RUN [n | "file"]`** — *statement*

Runs the program from the start (or line n) after erasing the variables, or loads a file and runs it.

```basic
RUN
RUN "clock"
```

### S

**`SAVE "file" [, U]`** — *statement*

Saves the program as text (".bas" is added to names without a dot). U writes it in UTF-8 for modern editors.

```basic
SAVE "mygame"
SAVE "SD:backup/mygame"
```

**`SCREEN [mode]`** — *graphics statement*

Clears the screen. The mode is accepted for GW-BASIC programs and ignored: there is one screen mode.

```basic
SCREEN 1
```

**`SGN(x)`** — *function*

-1, 0 or 1 when x is negative, zero or positive.

```basic
PRINT SGN(-7)
-1
```

**`SHELL ["command"] | SHELL("command")`** — *port statement, function*

Runs a command line and prints its output: /bin/sh on a computer (^C stops it), esp32shell on an ESP32 built with it. SHELL alone starts an interactive shell, "exit" coming back to ebasic: on the computer's terminal, or on the board's console, whichever it is (serial, display, telnet client of LISTEN). The function returns the exit status (0 when it went well). On a board, one shell is kept: its variables and directory stay from one SHELL to the next; FLASH: is its "/", SD: "/sd" and RAM: "/ram".

```basic
SHELL "ls -l"
IF SHELL("ping 10.0.0.1") THEN PRINT "unreachable"
```

**`SHELL$("command")`** — *port function*

The output of a command line as SHELL runs it, without the final newlines; 255 characters at most.

```basic
IP$ = SHELL$("wifi")
```

**`SIN(x)`** — *function*

Sine of x (radians).

```basic
PRINT SIN(3.14159 / 2)
1
```

**`SLEEP [seconds]`** — *statement*

Waits, fractions of seconds allowed; without argument, waits for a key. Ctrl-C interrupts, and so does an event (ON TIMER...), its subroutine running right after.

```basic
SLEEP 0.5
PRINT "Press a key": SLEEP
```

**`SPACE$(n)`** — *function*

A string of n spaces.

```basic
PRINT "[" + SPACE$(3) + "]"
[   ]
```

**`SPC(n)`** — *PRINT function*

Prints n spaces.

```basic
PRINT "A"; SPC(5); "B"
```

**`SQR(x)`** — *function*

Square root of x (x >= 0).

```basic
PRINT SQR(2)
1.414214
```

**`STEP`**

See FOR, and the graphics statements (relative coordinates).

**`STOP`** — *statement*

Stops the program with "Break in n"; CONT continues.

```basic
150 IF X > 100 THEN STOP
```

**`STR$(x)`** — *function*

x written as PRINT would, with a leading space if positive.

```basic
PRINT "[" + STR$(42) + "]"
[ 42]
```

**`STRING$(n, code | s$)`** — *function*

n times the same character.

```basic
PRINT STRING$(10, "-")
----------
PRINT STRING$(5, 219)
```

**`SWAP v1, v2`** — *statement*

Exchanges the values of two variables of the same type.

```basic
SWAP A, B
```

**`SYSTEM`** — *statement*

Leaves ebasic on a computer; on a board, goes back to the prompt.

```basic
SYSTEM
```

### T

**`TAB(n)`** — *PRINT function*

Moves to column n (next line if already past it).

```basic
PRINT "Name"; TAB(20); "Score"
```

**`TAN(x)`** — *function*

Tangent of x (radians).

```basic
PRINT TAN(ATN(1))
1
```

**`THEN`**

See IF.

- **`TIME$`** — *function*
- **`TIME$ = time$`** — *statement*

The time as "HH:MM:SS", 24-hour, in local time (UTC on boards without TZ, see ENVIRON). TIME$ = "HH[:MM[:SS]]" changes it. See DATE$.

```basic
IF LEFT$(TIME$, 5) = "07:30" THEN GOSUB 500
TIME$ = "18:30"
```

**`TIMER`** — *function*

Seconds elapsed, with fractions: since midnight on computers, since startup on boards. Useful to measure durations.

```basic
T = TIMER: GOSUB 1000: PRINT TIMER - T; "seconds"
```

**`TIMER ON | OFF | STOP`** — *statement*

Enables the events of ON TIMER, ignores them, or holds them until TIMER ON (one then runs if any happened).

```basic
TIMER OFF
```

**`TO`**

See FOR.

**`TROFF, TRON`** — *statement*

Stops / starts tracing: the number of each line executed is printed in brackets.

```basic
TRON: RUN
```

**`TYPE "file"`** — *statement*

Shows a text file: its UTF-8 characters converted to the charset, other control characters than tabs and line ends as '.'. ^C stops. Handy to see what a downloaded file holds, e.g. the keys of a JSON answer to pick with JSONDEC$.

```basic
TYPE "w.json"
```

### U

**`URLDEC$(s$)`** — *function*

Decodes %XX codes, and "+" as a space, as found in URLs and forms.

```basic
PRINT URLDEC$("a%20b+c")
a b c
```

**`URLENC$(s$)`** — *function*

Encodes s$ for a URL or a form: letters, digits and - _ . ~ are kept, other characters become %XX (their code in hexadecimal).

```basic
PRINT URLENC$("x y/z")
x%20y%2Fz
```

**`USING`**

See PRINT USING.

### V

**`VAL(s$)`** — *function*

The number at the start of s$, 0 if there is none.

```basic
PRINT VAL("12.5 kg") * 2
25
```

**`VERSION, VERSION$`** — *statement, function*

VERSION shows the interpreter's version, as in the banner; VERSION$ returns it as a string.

```basic
VERSION
ebasic 0.1-35-a1b2c3d
```

### W

**`WEND, WHILE condition ... WEND`** — *statement*

Repeats the statements up to WEND as long as the condition is true.

```basic
WHILE X < 1000: X = X * 2 + 1: WEND
```

**`WIFI [CONNECT [ssid$ [, key$]] | OFF | SCAN]`** — *port statement*

The Wi-Fi network (ESP32, Wio): WIFI CONNECT joins a network (no key for an open one) and remembers it, WIFI CONNECT alone joins the remembered one again; WIFI shows the network, the address and the board's MAC address (also when off, to tell the board on the network; on the Wio once Wi-Fi started), WIFI SCAN lists the networks around, WIFI OFF leaves. Then LISTEN, the HTTP keywords and NTP work. The comma between the name and the key is needed.

```basic
WIFI CONNECT "home", "secret key"
```

**`WIFI$`** — *port function*

The address on the Wi-Fi network as "a.b.c.d", "" when not connected (ESP32, Wio).

```basic
IF WIFI$ = "" THEN WIFI CONNECT
```

- **`WRITE [items]`** — *statement*
- **`WRITE #n, items`**

Like PRINT, but separating the values with commas and putting the strings in quotes, so that INPUT # reads them back.

```basic
WRITE 1, "a, b", 2.5
1,"a, b",2.5
WRITE #1, NAME$, SCORE
```

**`WS2812 pin, color [, color]...`** — *port statement*

Sets the colors of a chain of WS2812 (NeoPixel, SK6812) RGB LEDs on a pin, the first LED first (ESP32, ESP8266, Wio). Each color is a number &HRRGGBB for one LED, or a string of 3 bytes (red, green, blue) per LED, so STRING$(30, 0) turns 10 LEDs off. Up to 300 LEDs. The LEDs keep their colors until the next WS2812.

```basic
WS2812 4, &HFF0000, &H00FF00, &H0000FF
WS2812 4, STRING$(90, 0)
```

### X

**`XOR`** — *operator*

True when exactly one side is true; bitwise exclusive OR.

```basic
PRINT 12 XOR 10
6
```

- **`XRECV ["file" | "directory/" | "SD:"]`** — *statement*
- **`XSEND "file"`**
- **`YSEND "file"`**

Receive a file from the serial line with XMODEM or YMODEM, or send one with XMODEM (XSEND) or YMODEM (YSEND): CRC or checksum, 128 or 1024-byte blocks. Without a file name, XRECV uses the one sent by YMODEM, in the directory given if any. Ctrl-C on the terminal cancels before the transfer starts, and Ctrl-C on the device's own keys (MENU on the ODROID-GO) at any time; a failed transfer gives "Device I/O Error". Names are used as they are (".bas" is not added). See "Files".

```basic
XRECV "SD:new.bas"
XRECV "SD:"
YSEND "data.txt"
```

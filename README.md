# ebasic

**A small GW-BASIC-like interpreter for small systems.**

[Quick start](#building-and-testing-unix-port) · [User guide](doc/GUIDE.txt) · [Examples](examples/) · [Ports](#embedded-ports) · [License](LICENSE)

|||
|---|---|
| ![](assets/basic-dht.jpg) | ![](assets/basic-kbd.jpg) |

ebasic brings back the BASICA/GW-BASIC experience, with optional
graphics but without sound, to 32-bit microcontrollers (ESP8266/ESP32,
Cortex-M, RP2040, RISC-V) and to any Unix: connect a VT100 terminal over
a serial line or telnet, type lines with numbers to write a program, RUN
it, LIST it, move the cursor up onto any listed line, change it and press
Enter to store it again.

    ebasic 0.1
    32501 Bytes free
    Ok
    10 FOR I = 1 TO 3
    20 PRINT "Hello"; I
    30 NEXT
    RUN
    Hello 1
    Hello 2
    Hello 3
    Ok

The core is portable C99 built as a single compilation unit, depends only
on a thin port layer (console stream, flat file system, clock), and uses
the size tricks of the old Microsoft interpreters: keywords crunched into
one-byte tokens, a single memory arena for the program, variables and
strings with a compacting garbage collector, and its own number
formatting and math functions so that neither printf nor the libm are
needed. The whole interpreter with the screen editor is about 24 kB of
code on Cortex-M3 (see doc/PORTING.txt).

## Building and testing (Unix port)

    make            # builds ./ebasic
    make test       # test programs, direct mode sessions and pty tests
                    # of the screen editor, the telnet console and
                    # HTTP (with Python's http.server)
    make size       # code size of the core for 32-bit targets
    make nolibc     # builds ./ebasic-nolibc, a static binary using nolibc
    make test-nolibc

The nolibc build uses "NOLIBC_INC" (default: "../nolibc/sysroot/include")
and kernel UAPI headers found in "UAPI_INC" (by default, a directory of
symlinks to the distribution's headers is created).

    ebasic [-d dir] [-m size] [-g WxH] [-o file.png] [program]
    ebasic [-d dir] [-m size] -l port     # serve the console over telnet

"-d dir" selects the directory holding the files (default: the current
one; paths may use its subdirectories but not leave it), "-m size" the
memory for the program, variables and strings (default 32767 bytes, at
most 65535). A program given on the command line is loaded and run before
entering the direct mode. "-g" and "-o" set the size of the graphics
screen and the PNG file it is saved to on exit (see Graphics). With
"-l", the console is that of telnet clients, one at a time (as LISTEN
does, see Network); the program is kept across connections, SYSTEM
quits. The Unix port resolves host names, except the nolibc build which
only takes numeric addresses and "localhost".

## The screen editor

On an interactive terminal the whole screen can be edited, as with
GW-BASIC. Enter takes the logical line under the cursor, which may span
several rows when it is longer than the screen width, whatever the place
of the cursor on it. A line starting with a number is stored in the
program (or deleted if nothing follows the number), anything else is
executed. After Enter the cursor moves to the next row, so that several
listed lines can be modified in a row. Changing the number of a listed
line copies it.

| Key | Effect |
| --- | --- |
| Arrows, `^B`, `^F` | Move the cursor anywhere. |
| Home, `^A` | Start of the logical line. |
| End | After the last character of the logical line. |
| Ins | Toggle insert mode (overwrite by default). |
| Del, `^D` | Delete the character under the cursor. |
| Backspace | Delete the character on the left. |
| Esc, `^U` | Clear the logical line. |
| `^E`, `^K` | Clear the end of the logical line. |
| Tab | Move to the next multiple of 8 columns. |
| `^L` | Redraw the screen. |
| `^C` | Cancel the line, stop a running program, or leave AUTO. |
| Enter | Take the logical line under the cursor. |

Esc must not be immediately followed by another key, since terminals send
escape sequences for function keys; ^U does the same without delay.

"EDIT n" shows line n with the cursor on it. "AUTO [n][,inc]" proposes the
line numbers (10 by 10 by default): "*" after the number means that the
line exists, Enter on an empty line then keeps it, and stops AUTO
otherwise. When a program stops on a syntax error, the faulty line is
shown ready to be edited. INPUT and AUTO only take what is typed after
their prompt, unless the cursor was moved to another line.

The terminal size is queried at startup (80x25 at most by default) and
the scrolling region is limited to it, so larger windows work too. The
screen is redrawn from the interpreter's copy with ^L, for example after
the window was resized. Programs may print their own escape sequences,
which are passed to the terminal without disturbing the editor. On
non-interactive input (pipes, files), lines are simply read one by one
without echo.

### Character set

As in GW-BASIC, every character is one byte of the PC's code page 437:
accented letters, box drawing (CHR$(201) is a corner), blocks (CHR$(219)),
Greek and math symbols, and the glyphs of the control codes, such as the
card suits CHR$(3) to CHR$(6), smileys and arrows. Only the codes the
console acts on (7 bell, 8 backspace, 9 tab, 10 and 13 new line, 12 clear
screen, 27 escape) are not characters. Each character takes exactly one
column, so the screen editor always knows what the terminal shows.

The terminal does not need to be a PC: the console translates to and from
its character set, detected at startup (before the screen is cleared):

| Set | Terminal | Effect |
| --- | --- | --- |
| `UTF8` | Most current terminals | Show all CP437 characters and type them through UTF-8. |
| `LATIN1` | ISO-8859-1 terminals | Show accented letters and box lines as `-`, `\|`, `+`; use `?` for the others. |
| `CP437` | PC-like terminals (SyncTERM, PuTTY in CP437, or the Linux console with its PC font) | Send bytes as they are. |

CHARSET shows or changes it. Characters which have no CP437 equivalent,
typed or printed by a SHELL command, become CHR$(255), shown as '?'.

## Commands

    RUN [n | "file"]      clears the variables and runs from the start or
                          line n, or loads and runs a file
    LIST [a][-[b]]        lists the program or a range of lines
    NEW                   erases the program
    CONT                  continues after STOP or ^C
    CLEAR                 clears the variables and closes the files
    LOAD "f"[,R][,U]      loads a program (",R" runs it)
    SAVE "f"[,U]          saves the program as text
    MERGE "f"[,U]         adds the lines of a file to the program
    FILES ["pattern"]     lists the files ('*' and '?' wildcards) and
                          directories (shown with a trailing '/'); FILES
                          "dir" lists a directory, FILES "dir/*.bas" too
    KILL "f"              deletes a file
    TYPE "f"              shows a text file (UTF-8 converted)
    CHDIR ["dir"]         changes the current directory, also to another
                          device ("SD:", "FLASH:"); alone, shows it
    MKDIR "d", RMDIR "d"  creates, removes (if empty) a directory
    VERSION, VERSION$     shows, returns the version of the interpreter
    ENVIRON "n=v", ENVIRON$(n)  sets, returns a variable of the
                          environment; TZ is the zone of DATE$ and TIME$
    COPY "f", "g"         copies a file, also across devices; into a
                          device or directory ("SD:", "dir/") by name
    NAME "old" AS "new"   renames a file
    XRECV ["f"|"dir/"]    receives a file with XMODEM or YMODEM on the
                          serial line, without a name: YMODEM's own
    XSEND "f", YSEND "f"  sends a file with XMODEM, or YMODEM (name and
                          size included); see doc/GUIDE.txt, "Files"
    LISTEN port[,"pw"]    the console goes to the next telnet client;
                          LISTEN alone shows it, LISTEN OFF stops (Network)
    ON HTTPD(port[,#n]) GOSUB l  calls l for each HTTP request (Network)
    HTTPD ON|OFF|STOP     its requests served, ignored, held; in the
                          handler HTTPD status[,type$] before printing
    HTTPRECV url$[,"f"]   downloads a file (default name: the URL's)
    HTTPSEND url$, "f"    uploads a file (PUT)
    DELETE [a][-[b]]      deletes a range of lines
    RENUM [n][,[o][,i]]   renumbers from line o (default 0) on as n, n+i...
                          (default 10, 10), updating GOTO, GOSUB, THEN,
                          ELSE, RESTORE, RESUME and RUN references
    AUTO [n][,i]          proposes line numbers
    EDIT n                shows a line for editing
    TRON, TROFF           traces line numbers while running
    SYSTEM                leaves the interpreter (returns to the port)
    HELP                  lists the statements, functions, other keywords
                          and the port's extensions
    BAUDRATE [speed]      shows or changes the speed of a serial console
                          (Illegal function call if the port cannot)
    CHARSET ["set"]       shows or changes the terminal's character set:
                          "UTF8", "LATIN1" or "CP437" (see below)

Programs are stored in CP437, like GW-BASIC's, so that old programs load
as they are. ",U" converts from or to UTF-8 instead, for files edited
with today's editors (RUN "f",U too); there is no guessing, since a CP437
file may look like UTF-8. LOAD, SAVE, MERGE and RUN add ".bas" to names
without a '.'. Names may
include directories separated by '/' when the port supports them, e.g.
LOAD "examples/clock". Ports with several devices name them with a
prefix, e.g. "SD:" for the SD card on ESP32 (FILES "SD:*.bas"), and
"RAM:" for its RAM disk (temporary files, kept in PSRAM).

## Language

### Variables and types

Names start with a letter followed by letters, digits and dots, 40
significant characters. A suffix gives the type: "%" for integers (32-bit
here), "!" or "#" for floating point (single precision, or double if
built with BAS_DOUBLE), "$" for strings (up to 255 characters). Without
suffix the type is single, unless changed with DEFINT, DEFSNG, DEFDBL or
DEFSTR for ranges of first letters ("DEFINT I-N"). A, A% and A$ are
different variables. Arrays are created by DIM or with 11 elements per
dimension at their first use; indexes start at 0, up to 8 dimensions.
Unset variables are 0 or "".

Keywords are only recognized as whole words: "FOR I=1 TO 9" needs its
spaces, but TOTAL or NAME$ are valid names.

Constants: 12, -5, 3.14, 1.5E-3, 2D10, &HFF, &O17, "text". Integers up to
2147483647 without '.' nor exponent are integer constants.

Operators by decreasing priority: ^, unary -, * /, \ (integer division),
MOD, + -, relational = <> < > <= >= (true is -1, false 0), NOT, AND, OR,
XOR, EQV, IMP. The logical operators work bitwise on integers. "+" also
concatenates strings. Integer operations which overflow continue in
floating point.

### Statements

    LET v = expr, v = expr
    PRINT, ?              ";" and "," (14-column zones), TAB(n), SPC(n),
                          PRINT USING fmt$; items
    INPUT [;]["prompt"{;|,}] vars     ("," after the prompt: no "?")
    LINE INPUT [;]["prompt";] v$
    IF cond THEN stmts|n [ELSE stmts|n], IF cond GOTO n
    GOTO n, GOSUB n, RETURN [n], ON x GOTO|GOSUB n1, n2...
    FOR v = a TO b [STEP s] ... NEXT [v[, v...]]
    WHILE cond ... WEND
    DIM a(n[, m...]), ERASE a
    DATA, READ, RESTORE [n]
    DEF FNname[(params)] = expr
    DEFINT, DEFSNG, DEFDBL, DEFSTR letter[-letter], ...
    SWAP a, b
    MID$(v$, start[, len]) = s$
    RANDOMIZE [seed]      without seed, from the clock
    ON ERROR GOTO n, RESUME [0 | NEXT | n], ERROR n
    ON TIMER(s) GOSUB n, TIMER ON|OFF|STOP  every s seconds, also at the
                          prompt; SLEEP ends for it
    ON KEY(k) GOSUB n, KEY(k) ON|OFF|STOP  F1-F10 (1-10), arrows up, left,
                          right, down (11-14), KEY 15-20, c$ (a character)
    ON PIN(p[,edge]) GOSUB n, PIN(p) ON|OFF|STOP  edge 0 fall, 1 rise, 2
                          both (default), by interrupt; on the boards
    END, STOP, REM, '
    CLS, LOCATE [row][, col], COLOR [fg][, bg] (alone: default), BEEP
    KEY n, s$, KEY LIST   function keys (GW-BASIC defaults, F6 is FILES)
    SLEEP [seconds]       fractions allowed; waits for a key without argument
    POKE addr, byte
    OPEN, CLOSE, PRINT #, WRITE #, INPUT #, LINE INPUT # (see Files)

PRINT USING supports the GW-BASIC fields: "#" digits, "." decimal point,
"," thousands separators, leading "+", trailing "+" or "-", "**" leading
asterisks, "$$" floating dollar, "**$", "^^^^" exponent, "!" first
character, "&" whole string, "\  \" fixed width string, and "_" to print
the next character literally. Numbers too large for their field are
preceded by "%".

COLOR uses the CGA color numbers (0 black, 1 blue, 2 green, 3 cyan, 4 red,
5 magenta, 6 brown, 7 white, 8-15 bright, +16 blinking) translated into
ANSI sequences.

### Functions

    numeric     ABS INT FIX SGN SQR SIN COS TAN ATN EXP LOG RND CINT CSNG
                CDBL
    strings     LEN ASC VAL LEFT$ RIGHT$ MID$ CHR$ STR$ HEX$ OCT$ SPACE$
                STRING$(n, c|s$) INSTR([start,] s$, t$)
    input       INKEY$ (arrows give CHR$(0) + "H", "P", "K" or "M" as on
                PC, function keys without text CHR$(0) + ";" to "D"),
                INPUT$(n[, #f])
    system      TIMER (seconds since midnight when started, UTC on Unix;
                it does not wrap), FRE(x) (free bytes, FRE("")
                compacts the strings first), POS(x), CSRLIN, PEEK(addr),
                ERR, ERL, EOF(f), LOF(f), DATE$ ("MM-DD-YYYY"), TIME$
                ("HH:MM:SS"): local time, from 01-01-1970 at startup
                on a board whose clock is not set yet; DATE$ = d$ and
                TIME$ = t$ set it (only ebasic's clock on Unix)
    network     HTTPGET$(url$), HTTPPOST$(url$, data$), HTTPSTS (status of
                the last request), URLENC$(s$), URLDEC$(s$), JSONDEC$(doc$,
                path$), JSONENC$(s$); see Network

RND or RND(x) returns a number in [0, 1); x < 0 reseeds, x = 0 repeats the
last one.

### Graphics

Builds with BAS_GRAPHICS (the Unix port, ports with a display) draw in a
graphics screen of one mode, its size given by the port, with the GW-BASIC
statements:

    PSET [STEP](x,y)[,c]  PRESET draws in the background color
    LINE [[STEP](x1,y1)]-[STEP](x2,y2)[,[c][,B|BF]]
                          a line, a box (B) or a filled box (BF), from the
                          last point when the first one is omitted; a STEP
                          of the second point is relative to the first
    CIRCLE [STEP](x,y),r[,[c][,[start][,[end][,aspect]]]]
                          arcs from start to end (radians, a negative
                          angle also draws the radius), ellipses with an
                          aspect (height / width)
    PAINT [STEP](x,y)[,[c][,border]]
                          fills up to the border color (default: c)
    DRAW s$               U D L R E F G H [n] (up, down... and diagonals),
                          M x,y (M+x,-y relative), prefixes B (move
                          without drawing) and N (come back), C n color,
                          S n scale in quarters of pixels, A n rotation by
                          n * 90 degrees, TA n by n degrees, P c,b paint
    PALETTE [n, &HRRGGBB] changes a color, alone restores them all
    SCREEN [...]          clears the screen, the arguments are ignored
    POINT(x,y)            color of a pixel, -1 outside the screen

The colors are 0 to 15 (16-color builds, BAS_GFX_BPP=4) or 0 to 255:
0-15 are the CGA colors of COLOR, 16-79 the 64 colors of 4 levels of red,
green and blue (16 + 16 * r + 4 * g + b, with r, g, b from 0 to 3), the
others are black until PALETTE defines them. The default colors are those
of the last COLOR (white on black at first), CLS also clears the graphics
screen, and points outside of it are not drawn. y grows downwards and
angles go counterclockwise from the right, as in GW-BASIC.

![](assets/sunset.png)

On Unix, "-g WxH" sets the size (320x240 by default) and "-o file.png"
saves the screen when ebasic exits, so that a program can describe a
picture:

    ebasic -o sunset.png examples/sunset.bas </dev/null

Boards with a display use it as their screen: the text is drawn on the
graphics with an 8x8 font (40x30 characters on 320x240) while the keys
come from the serial line or the board's buttons ("-L" shows it on
Unix, in the PNG file).

Two games in examples/ use the 320x240 screen with the arrow keys:
hedgehog.bas (bring hedgehogs home across roads and a railway) and
maze.bas (a mouse eats seeds in a hedge maze, chased by cats), for the
boards with a display. On Unix the screen is only saved at exit, so
they cannot really be played there, but they run (Ctrl-C or Esc stops
them) and the last picture is saved:

    ebasic -L -g 320x240 -o maze.png examples/maze.bas

|||
|---|---|
| ![](assets/game-maze.jpg) | ![](assets/game-hedgehog.jpg) |

## Files

    OPEN "data.txt" FOR OUTPUT AS #1        ' or: OPEN "O", #1, "data.txt"
    PRINT #1, "name"; 42
    WRITE #1, "a, b", 3.5                    ' "a, b",3.5
    CLOSE #1
    OPEN "data.txt" FOR APPEND AS #1         ' INPUT, OUTPUT, APPEND
    OPEN "data.txt" FOR INPUT AS #2
    LINE INPUT #2, L$
    INPUT #2, A$, N                          ' fields end at "," or a
                                             ' new line, quotes allowed
    WHILE NOT EOF(2): LINE INPUT #2, L$: PRINT L$: WEND
    PRINT LOF(2): CLOSE

Up to 4 files may be open at once (BAS_FILES).

## Network

Builds with BAS_NET (the Unix port, the ESP32 with Wi-Fi) speak HTTP/1.0
to web servers, in plain text (no HTTPS) and without following
redirections, and serve the console over telnet:

    HTTPRECV "http://host:8000/games/maze.bas", "SD:"   ' GET into a file
    HTTPSEND "http://host:8000/up/scores.txt", "scores.txt"  ' PUT
    T$ = HTTPGET$("http://host/temp?id=" + URLENC$(ID$))
    R$ = HTTPPOST$("http://host/form", "name=" + URLENC$(N$))
    HTTPPUT "http://host/kv/score", STR$(S)
    PRINT HTTPSTS                                ' 200, 404...
    PRINT JSONDEC$("@t.json", "main.temp")       ' a value in a JSON file
    LISTEN 23, "secret"                          ' then telnet to port 23
    ON HTTPD(80) GOSUB 1000: HTTPD ON            ' a web server, see below

HTTPRECV writes to the name given, or under the URL's own name (in the
directory given, if any). Strings are limited to 255 bytes, longer
replies give "String too long". A status other than 2xx is an error:
404 gives "File not found", 401 and 403 "Permission Denied", others
"Device I/O Error"; no connection gives "Device unavailable", 10 s
without data "Device Timeout"; ^C stops waiting.

LISTEN accepts telnet clients on a TCP port: while the console waits in
direct mode, the next client takes it over (after the password, if
given), the local console shows "Session from ..." and gets it back when
the client leaves or types SYSTEM. There is one listener: another LISTEN
gives "Device in use". Anybody reaching the port can use the machine
(and its files): keep it on a trusted network, with a password.

ON HTTPD(port [, #n]) GOSUB line serves HTTP: once HTTPD ON, each GET
or HEAD calls line, between statements while a program runs and at the
prompt once it ended, with the connection open as file #n (default: the
first free one). HTTPPATH$ and HTTPQUERY$ give the request, PRINT #n
writes the page, HTTPD status [, type$] changes the answer before the
first byte, RETURN sends it (HTTP/1.0, no Content-Length: the page ends
with the connection). One request at a time, the others waiting; the
network is looked at every 10 ms, at once after a RETURN.

    10 ON HTTPD(80) GOSUB 1000: HTTPD ON
    20 END
    1000 HTTPD 200, "application/json"
    1010 Q$ = CHR$(34): PRINT #1, "{"; Q$; "t"; Q$; ":"; T; "}": RETURN

## Port extensions

Ports may add statements and functions, for example to drive GPIOs (see
doc/PORTING.txt). The Unix port provides, as an example:

    PIN n, v        sets the simulated pin n (0-31) to v, an edge for
                    ON PIN
    PIN(n)          reads it back
    MILLIS          milliseconds since start
    SHELL "cmd"     runs a shell command; its output (and errors) is
                    printed like the program's, so it can be edited on
                    the screen and reaches telnet clients; ^C kills it
    SHELL           starts an interactive shell on the local terminal
                    (not over telnet), the screen is cleared after
    SHELL("cmd")    the exit status of the command
    SHELL$("cmd")   its output (255 bytes at most)

The ESP32 port has the same SHELL with esp32shell built in, when its
repository is next to this one (port/esp32/README).

On Unix, PEEK and POKE work on a simulated 64 kB memory, and BAUDRATE
changes the speed of the terminal ebasic runs on (useful on a serial
port, e.g. ebasic </dev/ttyUSB0 >/dev/ttyUSB0).

The ESP32 and ESP8266 ports (port/esp32/, port/esp8266/, see their
README) provide PIN, PINMODE, PULSE, COUNT, DHT (temperature and
humidity sensors), ADC, WS2812 (LED chains) and CLCD (character
LCDs) on the GPIOs, and
RESET; the ESP32 adds PWM
and the I2C bus (I2C, I2CSCAN, I2CWRITE, I2CREAD$), which the Wio
Terminal port (port/wio/) has too. The ESP32
port can use an ILI9341 display as its screen, such as the ODROID-GO's,
whose buttons then act as keys, as can a Bluetooth keyboard paired
with BTKEYB; CONSOLE moves the text between the display, the serial
terminal and a telnet client of LISTEN (all of them type), BRIGHTNESS
sets the backlight. WIFI CONNECT joins a Wi-Fi
network on the ESP32, for LISTEN and the HTTP statements (Network).

## Embedded ports

### ESP32

port/esp32/ is an ESP-IDF 5.x project for the ESP32, ESP32-S2/S3 and
ESP32-C3/C6, with the console on UART0 or on the USB Serial/JTAG port,
the files in the internal flash (LittleFS) and on an SD card (FAT, names
starting with "SD:"):

    cd port/esp32
    idf.py set-target esp32
    idf.py build flash monitor

Flashing also stores the example programs on the board. Espressif's QEMU
runs the ESP32 and ESP32-C3 builds without a board ("idf.py qemu
monitor").

### ESP8266

port/esp8266/ builds the same sources with ESP8266_RTOS_SDK v3.4 for
ESP8266 boards such as the Wemos D1 mini: console on UART0, files in
SPIFFS, no SD card yet (see its README).

### Wio Terminal

port/wio/ is the Wio Terminal port, built with arduino-cli: the LCD is
the screen, the 5-way switch and the buttons act as keys, files are on
its QSPI flash and on a microSD card ("SD:"), with PIN and RESET as on
the ESP32 (see its README).

### ESP setup

HOWTO-ESP.txt explains step by step how to install both SDKs, build,
flash the boards (ESP32 DevKit, ESP32-CAM, ODROID-GO, Wemos D1 mini) and
run the ESP32 builds in QEMU.

## Differences from GW-BASIC

  - Graphics only in builds with BAS_GRAPHICS, in a single screen mode
    (no VIEW, WINDOW, PMAP, GET/PUT of images, PAINT tiling, nor X and
    "=var;" in DRAW). No sound, light pen, joystick, function keys,
    communication ports nor printer: PLAY, SOUND, LPRINT, ON COM, ON
    PEN, ON STRIG... do not exist. ON TIMER and ON KEY exist (ON KEY
    with arrows 11-14 and KEY 15-20 as characters, no shift states);
    ON TIMER also runs at the prompt; ON PIN and ON HTTPD are ebasic's.
  - No random access files (FIELD, GET, PUT, MKI$/CVI...), no CHAIN,
    COMMON, OPTION BASE, WIDTH, VARPTR, DEF SEG, USR, CALL, BLOAD, BSAVE,
    INP, OUT, WAIT. Ports can add what makes sense on their
    hardware as extensions. Boards get the time from the network
    (NTP) or an RTC module, or DATE$ and TIME$ assigned.
  - Integers are 32-bit. Integer constants and operations overflow into
    floating point instead of raising "Overflow".
  - Double precision only exists when built with BAS_DOUBLE, which then
    applies to all floating point numbers; "#" is accepted otherwise.
  - Keywords must be separated from names, which may contain keywords.
  - Programs are always saved as text.
  - TIMER does not wrap at midnight, RANDOMIZE without argument seeds
    from the clock, SLEEP accepts fractions of seconds.
  - Trailing spaces of the lines taken from the screen are dropped.

Error messages are those of GW-BASIC ("Syntax error in 20"), and ERR
returns the same error numbers.

## Examples

The examples/ directory contains a few programs, among which some games
in the spirit of the 80s, in color, for an 80x24 terminal:

    LOAD "examples/blackjack"   ' H, S, D; the dealer stands on 17
    LOAD "examples/poker"       ' video poker, Jacks or Better
    LOAD "examples/slots"       ' a three-reel slot machine
    LOAD "examples/snake"       ' arrows or W A S D

They use the PC's characters (card suits, shaded card backs, frames), so
they look best with the UTF8 or CP437 character sets. The others are
mandel (ASCII Mandelbrot set), sieve, hanoi, guess and clock.

## Related projects

- [espux](https://github.com/wtarreau/espux) — hardware and system layer shared by ebasic and other embedded projects.
- [esh](https://github.com/wtarreau/esh) — a small Bourne-like shell for embedded systems.
- [nolibc](https://github.com/wtarreau/nolibc) — a libc replacement used by ebasic's static, no-libc Unix builds.

## Layout

    include/basic.h       public API (interpreter, extensions)
    include/bas_port.h    what a port must provide
    include/bas_config.h  configuration
    core/                 the core: one compilation unit, basic.c
                          includes every file of it
    port/unix/            Unix port: console stream, TCP, files,
                          example extensions
    port/esp32/           ESP-IDF port: UART and USB consoles, LittleFS
                          and SD card, GPIOs
    port/esp8266/         ESP8266_RTOS_SDK project using port/esp32's
                          sources, with SPIFFS
    glue/                 optional units of one file each: lcdcon.c (the
                          console drawn on the framebuffer) + lcdkeys.c,
                          hw_espux.c/net_espux.c (statements over espux);
                          their headers are in include/
    port/wio/             Wio Terminal port (arduino-cli)
    tests/                *.bas programs, *.in direct mode sessions,
                          expected *.out, *.py pseudo-terminal tests
                          (screen editor, telnet)
    examples/             a few programs

## Documentation

- [User guide](doc/GUIDE.txt) — using ebasic and its language, with a reference of every keyword.
- [Porting guide](doc/PORTING.txt) — bringing ebasic to a new system and adding commands.
- [Design notes](doc/DESIGN.txt) — interpreter internals.
- [ESP setup](doc/HOWTO-ESP.txt) — installing the SDKs, building, flashing boards, and running QEMU.
- Port-specific guides: [ESP32](port/esp32/README), [ESP8266](port/esp8266/README), and [Wio Terminal](port/wio/README).

## License

ebasic is distributed under the [MIT license](LICENSE). The CP437
text mode used by the LCD console comes from [espux](https://github.com/wtarreau/espux)'s portable library;
its PC 8x8/16 fonts are generated from Linux console fonts (public
domain) and are distributed under the same terms. ESP8266_RTOS_SDK's
spiffsgen.py, copied in port/esp8266/, keeps its Apache 2.0 license.

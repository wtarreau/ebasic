# SPDX-License-Identifier: MIT
# Runs "ebasic -L", which draws the text on the graphics screen like the
# LCD console of the boards, types a session on its input, then reads the
# characters back from the PNG by matching the font's glyphs, and compares
# the screen with the expected one. "python3 lcd.py ebasic -v" prints it.
import os, re, struct, subprocess, sys, tempfile, zlib

top = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
eb = sys.argv[1]

def fail(msg):
    print('lcd:', msg)
    sys.exit(1)

# espux's font, next to this repository unless ESPUX tells
espux = os.environ.get('ESPUX', os.path.join(top, '..', 'espux'))
font = [int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})',
        open(os.path.join(espux, 'lib/font8x8.c')).read().split('{', 1)[1])]
glyphs = {}
for c in list(range(255, -1, -1)) + [32]:   # lowest code wins, but space
    glyphs[tuple(font[c * 8:c * 8 + 8])] = c

def read_png(path):
    data = open(path, 'rb').read()
    pos, chunks = 8, {}
    while pos < len(data):
        n, = struct.unpack('>I', data[pos:pos + 4])
        chunks[data[pos + 4:pos + 8]] = chunks.get(data[pos + 4:pos + 8], b'') + data[pos + 8:pos + 8 + n]
        pos += 12 + n
    w, h = struct.unpack('>II', chunks[b'IHDR'][:8])
    raw = zlib.decompress(chunks[b'IDAT'])
    return w, h, lambda x, y: raw[y * (w + 1) + 1 + x]

def screen(path):
    """text of the screen, and the (fg, bg) colors of each cell"""
    w, h, px = read_png(path)
    lines, colors = [], []
    for row in range(h // 8):
        text, cols = '', []
        for col in range(w // 8):
            cell = [[px(col * 8 + x, row * 8 + y) for x in range(8)] for y in range(8)]
            found = None
            for bg in sorted({v for r in cell for v in r}):
                fg = {v for r in cell for v in r if v != bg}
                if len(fg) > 1:
                    continue
                fg = fg.pop() if fg else None
                rows = tuple(sum(128 >> x for x in range(8) if r[x] != bg) for r in cell)
                if rows in glyphs and (found is None or bg == 0):
                    found = (glyphs[rows], fg, bg)
            if found is None:
                text += '?'
                cols.append(None)
            else:
                c = found[0]
                text += chr(c) if 32 <= c < 127 else '<%02x>' % c
                cols.append(found[1:])
        lines.append(text.rstrip())
        colors.append(cols)
    while lines and not lines[-1]:
        lines.pop()
    return lines, colors

def run(keys, geom='320x200'):
    with tempfile.TemporaryDirectory() as d:
        png = os.path.join(d, 's.png')
        subprocess.run([eb, '-d', d, '-L', '-g', geom, '-o', png], input=keys,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20)
        return screen(png)

if '-i' in sys.argv:
    print('\n'.join(run(sys.stdin.buffer.read())[0]))
    sys.exit(0)

def check(name, lines, expected):
    if lines != expected:
        fail('%s: screen differs:\n%s' % (name, '\n'.join(lines)))

# the screen is read after the exit, whose new line scrolled it up by one

# editing a listed line in place, colors, CP437 glyphs
right = b'\x1b[C'
lines, colors = run(b'10 PRINT "abc"\r'
                    b'20 COLOR 14, 1: PRINT "yellow";: COLOR: PRINT CHR$(201); CHR$(3); CHR$(224)\r'
                    b'LIST\r' + b'\x1b[A' * 4 + right * 11 + b'X\r' +
                    b'\x1b[B' * 3 + b'RUN\r')
check('editing', lines, [
    '32501 Bytes free',
    'Ok',
    '10 PRINT "abc"',
    '20 COLOR 14, 1: PRINT "yellow";: COLOR:',
    'PRINT CHR$(201); CHR$(3); CHR$(224)',
    'LIST',
    '10 PRINT "aXc"',
    '20 COLOR 14, 1: PRINT "yellow";: COLOR:',
    'PRINT CHR$(201); CHR$(3); CHR$(224)',
    'Ok',
    'RUN',
    'aXc',
    'yellow<c9><03><e0>',
    'Ok'])
if colors[12][0] != (14, 1) or colors[12][6] != (7, 0):
    fail('bad colors %r %r' % (colors[12][0], colors[12][6]))

# scrolling, wrapping, LOCATE
lines, colors = run(b'FOR I = 1 TO 30: PRINT I: NEXT\r'
                    b'PRINT STRING$(45, "=")\r'
                    b'LOCATE 3, 25: PRINT "here"; CSRLIN; POS(0)\r')
check('scrolling', lines, [
    ' 15',
    ' 16                     here 3  32',
    'Ok'] + [' %d' % i for i in range(18, 31)] + [
    'Ok',
    'PRINT STRING$(45, "=")',
    '=' * 40,
    '=' * 5,
    'Ok',
    'LOCATE 3, 25: PRINT "here"; CSRLIN; POS(',
    '0)'])

# CONSOLE moves the text to the input stream (here not a terminal, so
# lines end with \n there) and back, the LCD keeping what it showed
lines, colors = run(b'PRINT "one"\rCONSOLE "SERIAL"\r'
                    b'PRINT "two"; CONSOLE\nCONSOLE "lcd"\n'
                    b'PRINT "three"; CONSOLE\r')
check('console', lines, [
    '32501 Bytes free',
    'Ok',
    'PRINT "one"',
    'one',
    'Ok',
    'CONSOLE "SERIAL"',
    'Ok',
    'PRINT "three"; CONSOLE',
    'three 1',
    'Ok'])

# ^C typed on the key stream stops a running program
lines, colors = run(b'10 GOTO 10\rRUN\r\x03PRINT "after"\r')
check('break', lines, [
    '32501 Bytes free',
    'Ok',
    '10 GOTO 10',
    'RUN',
    'Break',
    'Ok',
    'PRINT "after"',
    'after',
    'Ok'])

# CLS then drawing in a program: the clear sequence, sent to the LCD
# console, must not land after the drawing and erase it
lines, colors = run(b'10 CLS: LINE (0, 0)-(63, 31), 4, BF\rRUN\r')
if colors[1][2] is None or colors[1][2][1] != 4:
    fail('drawing after CLS erased: %r' % (colors[1][2],))

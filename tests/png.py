# SPDX-License-Identifier: MIT
# Draws with "ebasic -g WxH -o file.png", decodes the PNG (zlib, indexed
# 8-bit) and checks its size, palette and pixels.
import os, subprocess, sys, tempfile, zlib, struct

eb = sys.argv[1]
prog = b'''10 COLOR 15, 1: CLS
20 LINE (2, 2)-(9, 5), 4, BF
30 PSET (0, 9), 79: PALETTE 79, &H102030
40 CIRCLE (20, 10), 5, 14
'''
with tempfile.TemporaryDirectory() as d:
    bas = os.path.join(d, 't.bas')
    png = os.path.join(d, 't.png')
    open(bas, 'wb').write(prog)
    r = subprocess.run([eb, '-g', '33x17', '-o', png, bas], stdin=subprocess.DEVNULL,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    data = open(png, 'rb').read()

def fail(msg):
    print('png:', msg)
    sys.exit(1)

if data[:8] != b'\x89PNG\r\n\x1a\n':
    fail('bad signature')
pos, chunks = 8, {}
while pos < len(data):
    n, = struct.unpack('>I', data[pos:pos + 4])
    t = data[pos + 4:pos + 8]
    body = data[pos + 8:pos + 8 + n]
    crc, = struct.unpack('>I', data[pos + 8 + n:pos + 12 + n])
    if zlib.crc32(t + body) != crc:
        fail('bad CRC in ' + t.decode())
    chunks[t] = chunks.get(t, b'') + body
    pos += 12 + n
w, h, depth, ctype = struct.unpack('>IIBB', chunks[b'IHDR'][:10])
if (w, h, depth, ctype) != (33, 17, 8, 3):
    fail('bad header %r' % ((w, h, depth, ctype),))
pal = chunks[b'PLTE']
rgb = lambda i: pal[i * 3:i * 3 + 3].hex()
if rgb(1) != '0000aa' or rgb(4) != 'aa0000' or rgb(14) != 'ffff55' or rgb(16 + 63) != '102030':
    fail('bad palette ' + rgb(1) + rgb(4) + rgb(14) + rgb(79))
raw = zlib.decompress(chunks[b'IDAT'])
if len(raw) != (w + 1) * h:
    fail('bad data size')
px = lambda x, y: raw[y * (w + 1) + 1 + x]
if any(raw[y * (w + 1)] for y in range(h)):
    fail('bad filter')
checks = [(0, 0, 1), (2, 2, 4), (9, 5, 4), (10, 5, 1), (0, 9, 79),
          (25, 10, 14), (15, 10, 14), (20, 5, 14), (20, 10, 1)]
for x, y, c in checks:
    if px(x, y) != c:
        fail('pixel %d,%d is %d, not %d' % (x, y, px(x, y), c))

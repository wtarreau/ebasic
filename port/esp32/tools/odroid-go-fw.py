#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Packs ebasic as a .fw file for the ODROID-GO launcher, which installs
it from the SD card (odroid/firmware/) instead of "idf.py flash" replacing
the launcher. Run from port/esp32 after "idf.py build" with the ODROID-GO
preset:

    tools/odroid-go-fw.py [--app-kb N] [--files-kb N] [--files DIR]

The launcher creates the partitions listed in the file: one for the
application, and a "storage" one for the files, here holding a LittleFS
image of the examples. Output: build/ebasic.fw.

The .fw format is the one of the launcher's mkfw tool: a header, a 40-byte
description, an 86x48 RGB565 tile shown in the launcher's menu, then for
each partition its type, subtype, label, length and data, and a CRC-32 of
all that.
"""
import argparse, os, re, struct, subprocess, sys, tempfile, zlib

HEADER = b"ODROIDGO_FIRMWARE_V00_01"
TILE_W, TILE_H = 86, 48
BLOCK = 4096


def fail(msg):
    sys.exit("odroid-go-fw: " + msg)


def sdkconfig(name, default=None):
    try:
        text = open("sdkconfig").read()
    except OSError:
        fail("sdkconfig: missing, run \"idf.py build\" first")
    m = re.search(r"^CONFIG_%s=(.*)$" % name, text, re.M)
    return m.group(1).strip('"') if m else default


def font16():
    """espux's 8x16 font, 16 bytes per character (ESPUX, or next to ebasic)"""
    espux = os.environ.get("ESPUX", os.path.join("..", "..", "..", "espux"))
    src = open(os.path.join(espux, "lib", "font8x16.c")).read().split("{", 1)[1]
    return [int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", src)]


def version():
    """the version the build was made with (see tools/version.sh)"""
    try:
        m = re.search(r'"(.*)"', open(os.path.join("build", "esp-idf", "main", "bas_version.h")).read())
        return m.group(1)
    except (OSError, AttributeError):
        return "unknown"


def tile():
    """a sunset (as examples/sunset.bas) with "ebasic" over it"""
    def rgb(r, g, b):
        return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
    px = []
    for y in range(TILE_H):
        if y < 32:          # sky, dark blue to orange
            t = y / 31
            row = [rgb(int(20 + 220 * t), int(10 + 110 * t), int(120 - 90 * t))] * TILE_W
        else:               # sea
            row = [rgb(40, 30, 100 + (y - 32) * 3)] * TILE_W
        px.append(row)
    for y in range(18, 32):  # the sun, half set
        for x in range(TILE_W):
            if (x - 43) ** 2 + (y - 32) ** 2 <= 13 ** 2:
                px[y][x] = rgb(255, 230, 60)
    font = font16()
    x0, y0 = (TILE_W - 6 * 8) // 2, 2
    for n, ch in enumerate("ebasic"):
        for y in range(16):
            bits = font[ord(ch) * 16 + y]
            for x in range(8):
                if bits & 0x80 >> x:
                    px[y0 + y + 1][x0 + n * 8 + x + 1] = rgb(0, 0, 0)
                    px[y0 + y][x0 + n * 8 + x] = rgb(255, 255, 255)
    return b"".join(struct.pack("<%dH" % TILE_W, *row) for row in px)


def littlefs_image(src, size):
    """a LittleFS image of the directory <src>, made by the littlefs-python
    of the build (as for "idf.py flash"), cut after its last used block:
    the launcher only writes the data given, and LittleFS ignores what is
    left in the blocks it does not use
    """
    py = os.path.join("build", "littlefs_py_venv", "bin", "python")
    if not os.access(py, os.X_OK):
        fail("%s: missing, run \"idf.py build\" first" % py)
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "storage.bin")
        subprocess.run([py, "-m", "littlefs", "create", src, out,
                        "--fs-size=%d" % size, "--block-size=%d" % BLOCK,
                        "--name-max=%s" % sdkconfig("LITTLEFS_OBJ_NAME_LEN", "64")],
                       check=True, stdout=subprocess.DEVNULL)
        img = open(out, "rb").read()
    n = len(img) // BLOCK
    while n > 2 and img[(n - 1) * BLOCK:n * BLOCK] == b"\xff" * BLOCK:
        n -= 1
    return img[:n * BLOCK]


def part(ptype, subtype, length, label, data):
    entry = struct.pack("<BBBB16sII", ptype, subtype, 0, 0, label.encode(), 0, length)
    return entry + struct.pack("<I", len(data)) + data


def main():
    ap = argparse.ArgumentParser(description="packs build/ebasic.fw for the ODROID-GO launcher")
    ap.add_argument("--app-kb", type=int, default=2048, help="application partition (2048)")
    ap.add_argument("--files-kb", type=int, default=12288, help="file system partition (12288)")
    ap.add_argument("--files", default=os.path.join("..", "..", "examples"),
                    help="directory copied in the file system (the examples)")
    args = ap.parse_args()

    if args.app_kb % 64 or args.files_kb % 64:
        fail("partition sizes must be multiples of 64 kB")
    if 1024 + args.app_kb + args.files_kb > 16384:
        fail("the partitions do not fit in the 15 MB left by the launcher")
    if sdkconfig("UX_BOARD_ODROID_GO") != "y":
        print("odroid-go-fw: warning: sdkconfig is not for the ODROID-GO preset", file=sys.stderr)
    if sdkconfig("PARTITION_TABLE_MD5", "n") == "y":
        fail("the launcher's partition table has no MD5 checksum, so ebasic would not\n"
             "find its files: turn off \"Partition Table / Generate an MD5 checksum\" in\n"
             "\"idf.py menuconfig\" (CONFIG_PARTITION_TABLE_MD5=n), then \"idf.py build\"")
    if sdkconfig("SPIRAM", "n") != "y":
        print("odroid-go-fw: warning: PSRAM is off: Wi-Fi will not fit next to Bluetooth and\n"
              "the framebuffer; enable \"Component config / ESP PSRAM / Support for external\n"
              "PSRAM\" with \"SPI RAM access method\" set to heap_caps_malloc only",
              file=sys.stderr)
    if sdkconfig("ESPTOOLPY_FLASHSIZE") != "16MB":
        fail("the files partition lies beyond 4 MB, which ESP-IDF only reads when the\n"
             "application says the flash has 16 MB: choose \"Serial flasher config / Flash\n"
             "size / 16 MB\" in \"idf.py menuconfig\", then \"idf.py build\"")
    app = open(os.path.join("build", "ebasic.bin"), "rb").read()
    if len(app) > args.app_kb * 1024:
        fail("build/ebasic.bin (%d bytes) does not fit in --app-kb %d" % (len(app), args.app_kb))
    files = littlefs_image(args.files, args.files_kb * 1024)

    # the launcher shows the description: the version of this build
    desc = "ebasic " + version()
    fw = HEADER + desc.encode()[:39].ljust(40, b"\0") + tile()
    fw += part(0, 16, args.app_kb * 1024, "ebasic", app)              # app, ota_0
    fw += part(1, 0x83, args.files_kb * 1024, "storage", files)       # data, littlefs
    fw += struct.pack("<I", zlib.crc32(fw))
    open(os.path.join("build", "ebasic.fw"), "wb").write(fw)
    print("build/ebasic.fw (%d kB): copy it to the SD card, in odroid/firmware/"
          % (len(fw) // 1024))


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Compares the GPU frame images of two benchmark runs, or of a run and a stored reference set.

The game writes VIEWDIAG_<n>.BMP at the frames named by SPAWN.INI [Benchmark] ShotFrames (see
docs/GPU_BENCH.md). This tool pairs the images of two folders by name and prints, for each pair, the
share of pixels that differ, the mean and largest channel difference, the PSNR, and the box around
the differing pixels. A pair passes when it stays within the thresholds. It reads 24-bit and 32-bit
BMP files and needs only the standard library.

  py -I compare_shots.py <folder A> <folder B> [--pixels 0.0] [--mean 0.5] [--tolerance 0]
  py -I compare_shots.py <folder> --reference <reference folder>
  py -I compare_shots.py <folder> --store <reference folder>
  py -I compare_shots.py --selftest

--tolerance is the channel difference a pixel may have before it counts as different. --pixels is the
largest share of differing pixels (percent) a passing pair may have, --mean the largest mean channel
difference over all channels, counting differences within --tolerance; without --mean there is no mean
limit. The defaults (tolerance and pixels zero) demand identical images. Exit 0: every pair passed. Exit 1: a pair
failed, an image is missing from one side or has another size. Exit 2: usage error.
"""

import math
import os
import shutil
import struct
import sys
import tempfile


def read_bmp(path):
    """Returns (width, height, rows) where each row is a bytes object of width * 3 RGB values."""
    with open(path, "rb") as handle:
        data = handle.read()
    if data[:2] != b"BM":
        raise ValueError("%s: not a BMP file" % path)
    offset = struct.unpack_from("<I", data, 10)[0]
    header_size = struct.unpack_from("<I", data, 14)[0]
    if header_size < 40:
        raise ValueError("%s: unsupported BMP header" % path)
    width, height, planes, bits, compression = struct.unpack_from("<iiHHI", data, 18)
    if compression not in (0, 3) or bits not in (24, 32):
        raise ValueError("%s: only uncompressed 24 and 32 bit BMP files are read" % path)
    top_down = height < 0
    height = abs(height)
    bytes_per_pixel = bits // 8
    pitch = (width * bytes_per_pixel + 3) & ~3
    rows = []
    for y in range(height):
        start = offset + y * pitch
        raw = data[start:start + width * bytes_per_pixel]
        if len(raw) != width * bytes_per_pixel:
            raise ValueError("%s: truncated" % path)
        rgb = bytearray(width * 3)
        rgb[0::3] = raw[2::bytes_per_pixel]
        rgb[1::3] = raw[1::bytes_per_pixel]
        rgb[2::3] = raw[0::bytes_per_pixel]
        rows.append(bytes(rgb))
    if not top_down:
        rows.reverse()
    return width, height, rows


def write_bmp(path, width, height, rows):
    """Writes top-down 24-bit rows of RGB bytes; used by the self-test."""
    pitch = (width * 3 + 3) & ~3
    body = bytearray()
    for row in rows:
        line = bytearray(pitch)
        line[0:width * 3:3] = row[2::3]
        line[1:width * 3:3] = row[1::3]
        line[2:width * 3:3] = row[0::3]
        body += line
    header = struct.pack("<2sIHHIIiiHHIIiiII", b"BM", 54 + len(body), 0, 0, 54, 40, width, -height, 1, 24, 0, len(body), 0, 0, 0, 0)
    with open(path, "wb") as handle:
        handle.write(header + bytes(body))


def compare_images(a, b, tolerance=0):
    """Compares two images from read_bmp. Returns a dict, or None when the sizes differ."""
    if a[0] != b[0] or a[1] != b[1]:
        return None
    width, height = a[0], a[1]
    differing = 0
    total = 0
    biggest = 0
    squares = 0
    min_x, min_y, max_x, max_y = width, height, -1, -1
    for y in range(height):
        row_a, row_b = a[2][y], b[2][y]
        if row_a == row_b:
            continue
        for x in range(width):
            i = x * 3
            d0 = abs(row_a[i] - row_b[i])
            d1 = abs(row_a[i + 1] - row_b[i + 1])
            d2 = abs(row_a[i + 2] - row_b[i + 2])
            if d0 or d1 or d2:
                total += d0 + d1 + d2
                squares += d0 * d0 + d1 * d1 + d2 * d2
                peak = max(d0, d1, d2)
                biggest = max(biggest, peak)
                if peak > tolerance:
                    differing += 1
                    min_x, max_x = min(min_x, x), max(max_x, x)
                    min_y, max_y = min(min_y, y), max(max_y, y)
    samples = width * height * 3
    mse = squares / samples if samples else 0.0
    return {
        "pixels": 100.0 * differing / (width * height) if width * height else 0.0,
        "mean": total / samples if samples else 0.0,
        "max": biggest,
        "psnr": float("inf") if mse == 0 else 10.0 * math.log10(255.0 * 255.0 / mse),
        "box": (min_x, min_y, max_x, max_y) if differing else None,
    }


def list_images(folder):
    return sorted(name for name in os.listdir(folder) if name.upper().endswith(".BMP"))


def compare_folders(folder_a, folder_b, tolerance, max_pixels, max_mean, out):
    """Prints a report; returns the number of failing, missing or mismatched images."""
    names_a, names_b = list_images(folder_a), list_images(folder_b)
    failures = 0
    out("A: %s (%d images)" % (folder_a, len(names_a)))
    out("B: %s (%d images)" % (folder_b, len(names_b)))
    for name in sorted(set(names_a) | set(names_b)):
        if name not in names_a or name not in names_b:
            out("%-20s MISSING from %s" % (name, "A" if name not in names_a else "B"))
            failures += 1
            continue
        result = compare_images(read_bmp(os.path.join(folder_a, name)), read_bmp(os.path.join(folder_b, name)), tolerance)
        if result is None:
            out("%-20s SIZE DIFFERS" % name)
            failures += 1
            continue
        ok = result["pixels"] <= max_pixels and (max_mean is None or result["mean"] <= max_mean)
        failures += 0 if ok else 1
        psnr = "inf" if result["psnr"] == float("inf") else "%.1f" % result["psnr"]
        box = "" if result["box"] is None else " box=%d,%d..%d,%d" % result["box"]
        out("%-20s %s differing=%.4f%% mean=%.4f max=%d psnr=%s%s" % (name, "ok  " if ok else "FAIL", result["pixels"], result["mean"], result["max"], psnr, box))
    out("RESULT: %s" % ("every image within the thresholds" if failures == 0 else "%d image(s) differ" % failures))
    return failures


def selftest():
    folder = tempfile.mkdtemp(prefix="gpubench_")
    try:
        a, b = os.path.join(folder, "a"), os.path.join(folder, "b")
        os.mkdir(a)
        os.mkdir(b)
        width, height = 7, 5
        base = [bytes((x * 9 + y) % 256 for x in range(width * 3)) for y in range(height)]
        write_bmp(os.path.join(a, "VIEWDIAG_0.BMP"), width, height, base)
        write_bmp(os.path.join(b, "VIEWDIAG_0.BMP"), width, height, base)
        changed = [bytearray(r) for r in base]
        changed[2][3 * 3] ^= 0x40
        changed[3][4 * 3 + 1] ^= 0x01
        write_bmp(os.path.join(a, "VIEWDIAG_1.BMP"), width, height, base)
        write_bmp(os.path.join(b, "VIEWDIAG_1.BMP"), width, height, [bytes(r) for r in changed])
        write_bmp(os.path.join(a, "VIEWDIAG_2.BMP"), width, height, base)
        write_bmp(os.path.join(b, "VIEWDIAG_2.BMP"), width + 1, height, [r + b"\0\0\0" for r in base])
        write_bmp(os.path.join(a, "VIEWDIAG_3.BMP"), width, height, base)

        same = compare_images(read_bmp(os.path.join(a, "VIEWDIAG_0.BMP")), read_bmp(os.path.join(b, "VIEWDIAG_0.BMP")))
        assert same["pixels"] == 0 and same["max"] == 0 and same["psnr"] == float("inf"), same
        diff = compare_images(read_bmp(os.path.join(a, "VIEWDIAG_1.BMP")), read_bmp(os.path.join(b, "VIEWDIAG_1.BMP")))
        assert diff["max"] == 0x40 and abs(diff["pixels"] - 100.0 * 2 / 35) < 1e-9 and diff["box"] == (3, 2, 4, 3), diff
        loose = compare_images(read_bmp(os.path.join(a, "VIEWDIAG_1.BMP")), read_bmp(os.path.join(b, "VIEWDIAG_1.BMP")), tolerance=1)
        assert abs(loose["pixels"] - 100.0 / 35) < 1e-9, loose
        lines = []
        failures = compare_folders(a, b, 0, 0.0, 0.0, lines.append)
        text = "\n".join(lines)
        assert failures == 3, text
        assert "VIEWDIAG_2.BMP       SIZE DIFFERS" in text and "VIEWDIAG_3.BMP       MISSING from B" in text, text
        assert "VIEWDIAG_0.BMP       ok" in text and "VIEWDIAG_1.BMP       FAIL" in text, text
        lines = []
        assert compare_folders(a, b, 0, 10.0, 5.0, lines.append) == 2, lines
        lines = []
        assert compare_folders(a, b, 0x40, 0.0, None, lines.append) == 2, lines
    finally:
        shutil.rmtree(folder, ignore_errors=True)
    print("selftest ok")
    return 0


def main(argv):
    if "--selftest" in argv:
        return selftest()
    folders, options = [], {"--tolerance": "0", "--pixels": "0", "--mean": None, "--reference": None, "--store": None}
    index = 0
    while index < len(argv):
        arg = argv[index]
        if arg in options:
            if index + 1 >= len(argv):
                print("missing value for " + arg)
                return 2
            options[arg] = argv[index + 1]
            index += 2
        elif arg.startswith("--"):
            print("unknown option " + arg)
            return 2
        else:
            folders.append(arg)
            index += 1
    try:
        tolerance, max_pixels = int(options["--tolerance"]), float(options["--pixels"])
        max_mean = None if options["--mean"] is None else float(options["--mean"])
    except ValueError:
        print("--tolerance, --pixels and --mean take numbers")
        return 2
    if options["--store"] is not None and len(folders) == 1:
        os.makedirs(options["--store"], exist_ok=True)
        for name in list_images(folders[0]):
            shutil.copy2(os.path.join(folders[0], name), os.path.join(options["--store"], name))
        print("stored %d image(s) in %s" % (len(list_images(folders[0])), options["--store"]))
        return 0
    if options["--reference"] is not None and len(folders) == 1:
        folders.append(options["--reference"])
    if len(folders) != 2 or not all(os.path.isdir(f) for f in folders):
        print(__doc__)
        return 2
    return 1 if compare_folders(folders[0], folders[1], tolerance, max_pixels, max_mean, print) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

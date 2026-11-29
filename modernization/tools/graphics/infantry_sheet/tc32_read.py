"""Independent .TC32 reader and checker.

usage: py -I tc32_read.py <file.TC32> [<matching .SHP>] [--png <out.png> --frame <n>]

Written from Tc32File::Parse (OpenTS-src/code/tc32/tc32.cpp) and TcRegistry::OnShpRetrieved
(tc_registry.cpp); it shares no code with tc32_write.py. It applies every check the engine makes,
plus a few structural ones the engine does not need (4-byte alignment, overlap, shadow-half layout),
and can draw one frame with the light infantry's pink ramp.
"""
import struct
import sys
import zlib

HEADER = 64
REC = 32
PRESENT, SHADOW, ACCENT, EMISSIVE, PARTIAL, LEGACY = 1, 2, 4, 8, 16, 32


class Tc32Error(Exception):
    pass


def u16(d, o):
    return d[o] | (d[o + 1] << 8)


def s16(d, o):
    v = u16(d, o)
    return v - 65536 if v >= 32768 else v


def u32(d, o):
    return u16(d, o) | (u16(d, o + 2) << 16)


def crc32(b):
    table = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (0xEDB88320 ^ (c >> 1)) if c & 1 else c >> 1
        table.append(c)
    c = 0xFFFFFFFF
    for x in b:
        c = table[(c ^ x) & 0xFF] ^ (c >> 8)
    return c ^ 0xFFFFFFFF


def parse(d, full_crc=False):
    if len(d) < HEADER:
        raise Tc32Error("TC32 too small")
    if d[:4] != b"TC32":
        raise Tc32Error("bad magic")
    h = dict(version=u16(d, 4), header=u16(d, 6), flags=u32(d, 8), canvas_w=u16(d, 12), canvas_h=u16(d, 14),
             count=u16(d, 16), scale=d[18], shadow_index=d[19], src_crc=u32(d, 20),
             palette=d[24:40].split(b"\0")[0].decode("latin-1"), table=u32(d, 40), data=u32(d, 44),
             size=u32(d, 48), payload_crc=u32(d, 60))
    if h["version"] != 1:
        raise Tc32Error("unsupported version")
    if h["header"] != HEADER:
        raise Tc32Error("bad header size")
    if h["size"] != len(d):
        raise Tc32Error("file size mismatch (%d in header, %d on disk)" % (h["size"], len(d)))
    # zlib's crc32 is the same polynomial; the table version above is kept for small checks.
    got = (crc32(d[HEADER:]) if full_crc else zlib.crc32(d[HEADER:]) & 0xFFFFFFFF)
    if got != h["payload_crc"]:
        raise Tc32Error("payload CRC mismatch")
    if not 1 <= h["scale"] <= 4:
        raise Tc32Error("bad scale")
    n = h["count"]
    if h["table"] + n * REC > len(d) or h["data"] > len(d):
        raise Tc32Error("frame table out of range")
    frames = []
    spans = []
    for i in range(n):
        r = h["table"] + i * REC
        f = dict(x=s16(d, r), y=s16(d, r + 2), w=u16(d, r + 4), h=u16(d, r + 6), flags=u32(d, r + 8),
                 off=u32(d, r + 12), dsize=u32(d, r + 16), compression=d[r + 20], pivot_dx=s16(d, r + 22),
                 pivot_dy=s16(d, r + 24), legacy_flags=u16(d, r + 26), radar=tuple(d[r + 28:r + 31]))
        frames.append(f)
        if not f["flags"] & PRESENT:
            continue
        if f["compression"]:
            raise Tc32Error("frame %d: unsupported compression" % i)
        px = f["w"] * f["h"]
        want = px if f["flags"] & SHADOW else px * 4
        for bit in (ACCENT, EMISSIVE, LEGACY):
            if f["flags"] & bit:
                want += px
        if f["dsize"] != want:
            raise Tc32Error("frame %d: data size %d, planes need %d" % (i, f["dsize"], want))
        if f["off"] < h["data"] or f["off"] + f["dsize"] > len(d):
            raise Tc32Error("frame %d: data out of range" % i)
        p = f["off"]
        if f["flags"] & SHADOW:
            f["alpha"] = d[p:p + px]; p += px
        else:
            f["rgba"] = d[p:p + px * 4]; p += px * 4
        if f["flags"] & ACCENT:
            f["accent"] = d[p:p + px]; p += px
        if f["flags"] & EMISSIVE:
            f["emissive"] = d[p:p + px]; p += px
        if f["flags"] & LEGACY:
            f["legacy"] = d[p:p + px]; p += px
        if f["dsize"]:
            spans.append((f["off"], f["off"] + f["dsize"], i))
    return h, frames, spans


def check(path, shp_path=None):
    d = open(path, "rb").read()
    h, frames, spans = parse(d)
    notes = []
    spans.sort()
    for (a0, a1, i), (b0, b1, j) in zip(spans, spans[1:]):
        if b0 < a1:
            raise Tc32Error("frames %d and %d overlap" % (i, j))
    for f in frames:
        if f["flags"] & PRESENT and f["dsize"] and f["off"] % 4:
            raise Tc32Error("frame data not 4-byte aligned")
    n = h["count"]
    present = sum(1 for f in frames if f["flags"] & PRESENT)
    if h["flags"] & 4:  # FL_SHADOW_HALF
        for i, f in enumerate(frames):
            want_shadow = i >= n // 2
            if f["flags"] & PRESENT and bool(f["flags"] & SHADOW) != want_shadow:
                raise Tc32Error("frame %d: shadow flag does not match the shadow half" % i)
    S = h["scale"]
    out_of_canvas = 0
    acc_px = alpha_odd = 0
    for i, f in enumerate(frames):
        if not (f["flags"] & PRESENT) or not f["w"]:
            continue
        if f["x"] < 0 or f["y"] < 0 or f["x"] + f["w"] > h["canvas_w"] * S or f["y"] + f["h"] > h["canvas_h"] * S:
            out_of_canvas += 1
        if "rgba" in f:
            a = f["rgba"][3::4]
            alpha_odd += sum(1 for v in set(a) if v not in (0, 255))
        if "accent" in f:
            acc_px += sum(1 for v in f["accent"] if v)
    notes.append("frames present %d of %d, scale %d, canvas %dx%d, palette %s, flags %d" %
                 (present, n, S, h["canvas_w"], h["canvas_h"], h["palette"], h["flags"]))
    notes.append("frames reaching outside the canvas: %d; partial-alpha values: %d; accent texels: %d" %
                 (out_of_canvas, alpha_odd, acc_px))
    if shp_path:
        s = open(shp_path, "rb").read()
        sw, sh_, sc = u16(s, 2), u16(s, 4), u16(s, 6)
        if (sw, sh_, sc) != (h["canvas_w"], h["canvas_h"], n):
            raise Tc32Error("registry would reject: SHP is %dx%d with %d frames" % (sw, sh_, sc))
        crc = zlib.crc32(s) & 0xFFFFFFFF
        notes.append("matches %s canvas and frame count (registry check); source CRC %s" %
                     (shp_path.replace("\\", "/").split("/")[-1], "matches" if crc == h["src_crc"] else "differs"))
    return h, frames, notes


def render(h, f, ramp=None):
    """RGBA bytes of one body frame on the scaled canvas, accent mixed with the ramp (tc32.cpp RenderTc32Frame)."""
    from PIL import Image
    S = h["scale"]
    W, H = h["canvas_w"] * S, h["canvas_h"] * S
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    if not (f["flags"] & PRESENT) or (f["flags"] & SHADOW) or not f["w"]:
        return img
    if ramp is None:
        ramp = [(255 - 6 * k, max(0, 90 - 5 * k), max(0, 160 - 7 * k)) for k in range(16)]
    lut = []
    rr = [ramp[15 - k] for k in range(16)]  # rank 0 darkest = index 31
    for y in range(256):
        pos = y * 15
        i, fr = pos // 255, pos % 255
        lut.append(rr[15] if i >= 15 else tuple((rr[i][c] * (255 - fr) + rr[i + 1][c] * fr + 127) // 255 for c in range(3)))
    px = img.load()
    for yy in range(f["h"]):
        for xx in range(f["w"]):
            p = yy * f["w"] + xx
            r, g, b, a = f["rgba"][p * 4:p * 4 + 4]
            if not a:
                continue
            acc = f["accent"][p] if "accent" in f else 0
            if acc:
                Y = (299 * r + 587 * g + 114 * b) // 1000
                hc = lut[Y]
                r, g, b = ((v * (255 - acc) + hc[k] * acc + 127) // 255 for k, v in enumerate((r, g, b)))
            px[f["x"] + xx, f["y"] + yy] = (r, g, b, a)
    return img


if __name__ == "__main__":
    args = sys.argv[1:]
    if not args:
        raise SystemExit("usage: py -I tc32_read.py <file.TC32> [<matching .SHP>] [--png <out.png> --frame <n>]")
    png = frame = None
    if "--png" in args:
        k = args.index("--png"); png = args[k + 1]; del args[k:k + 2]
    if "--frame" in args:
        k = args.index("--frame"); frame = int(args[k + 1]); del args[k:k + 2]
    try:
        h, frames, notes = check(args[0], args[1] if len(args) > 1 else None)
    except Tc32Error as e:
        print("INVALID:", e)
        sys.exit(1)
    print("OK:", args[0])
    for n in notes:
        print("  " + n)
    if png:
        render(h, frames[frame or 0]).save(png)
        print("  drew frame %d to %s" % (frame or 0, png))

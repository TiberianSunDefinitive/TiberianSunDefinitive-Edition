"""Write .TC32 sidecars from true-colour frame PNGs, the way `tc32tool import` does.

usage: py -I tc32_write.py <frames root> <prefix> <in.SHP> <out folder>
  frames root holds frames/<prefix>_NNN.png (canvas size) and frames4x/<prefix>_NNN_4x.png (4x canvas).
  Writes <out>/<prefix>_1x.TC32, <out>/<prefix>_4x.TC32 and <out>/<prefix>_design_ramp.txt.

Python port of modernization/truecolor32/src/tc_import.cpp (ComputeAccentNorm, MakeShadow1x,
ImportTruecolour, DeriveDesignRamp) and Tc32File::Serialize (tc32.cpp). Slot i + N/2 is the shadow
of slot i; slots without a PNG stay non-present, so the engine draws the SHP frame there.
"""
import os
import struct
import sys
import zlib

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from infantry_lib import read_shp  # noqa: E402

FF_PRESENT, FF_SHADOW, FF_HAS_ACCENT, FF_HAS_EMISSIVE = 1, 2, 4, 8
FL_ANY_ACCENT, FL_ANY_EMISSIVE, FL_SHADOW_HALF = 1, 2, 4


def yof(c):
    c = c.astype(np.int64)
    return (299 * c[..., 0] + 587 * c[..., 1] + 114 * c[..., 2]) // 1000


def acc_px(c):
    r, g, b = (c[..., i].astype(int) for i in range(3))
    return (r > 115) & (r > g + 40) & (b > g + 20)


def visor_px(c):
    r, g, b = (c[..., i].astype(int) for i in range(3))
    return (g > r + 30) & (b > r + 30)


def flash_px(c):
    r, g, b = (c[..., i].astype(int) for i in range(3))
    return (r > 180) & (g > 100) & (b < 150) & (r > b + 80)


def frame_path(root, prefix, slot, scale):
    if scale == 1:
        return "%s/frames/%s_%03d.png" % (root, prefix, slot)
    return "%s/frames4x/%s_%03d_4x.png" % (root, prefix, slot)


def load(path):
    return np.array(Image.open(path).convert("RGBA"))


def accent_norm(root, prefix, nslots):
    lo, hi, n = 255, 0, 0
    for s in range(nslots):
        p = frame_path(root, prefix, s, 1)
        if not os.path.exists(p):
            continue
        im = load(p)
        m = (im[..., 3] > 0) & acc_px(im)
        if m.any():
            y = yof(im[m])
            lo, hi, n = min(lo, int(y.min())), max(hi, int(y.max())), n + int(m.sum())
    if not n:
        lo, hi = 0, 255
    return lo, hi


def norm_map(y, lo, hi):
    if hi <= lo:
        return np.full(y.shape, 128, np.int64)
    v = (y - lo) * 255
    v = np.where(v < 0, -((-v) // (hi - lo)), v // (hi - lo))  # C++ truncates toward zero
    return np.clip(v, 0, 255)


def make_shadow_1x(body):
    H, W = body.shape[:2]
    sh = np.zeros((H, W), bool)
    m = (body[..., 3] > 0) & ~flash_px(body)
    if not m.any():
        return sh
    foot = int(np.nonzero(m)[0].max())
    ys, xs = np.nonzero(m)
    h = foot - ys
    off = np.floor(0.4 * h + 0.5).astype(int)
    sx, sy = xs + off + 1, foot + off - 1
    ok = (sx >= 0) & (sy >= 0) & (sx < W) & (sy < H)
    sh[sy[ok], sx[ok]] = True
    return sh


def build(root, prefix, shp_path, S):
    raw = open(shp_path, "rb").read()
    crc = zlib.crc32(raw) & 0xFFFFFFFF
    W, H, shp = read_shp(raw)
    N = len(shp)
    half = N // 2
    lo, hi = accent_norm(root, prefix, half)
    frames = [dict(x=0, y=0, w=0, h=0, flags=0, legacy=shp[i]["flags"] & 0xFFFF,
                   radar=bytes(shp[i]["color"][:3]), data=b"") for i in range(N)]
    file_flags = FL_SHADOW_HALF
    stats = dict(body=0, shadow=0, body_px=0, accent_px=0, emissive_px=0)
    for slot in range(half):
        p1 = frame_path(root, prefix, slot, 1)
        if not os.path.exists(p1):
            continue
        im1 = load(p1)
        if im1.shape[:2] != (H, W):
            raise SystemExit(p1 + ": size does not match the SHP canvas")
        imS = im1 if S == 1 else load(frame_path(root, prefix, slot, S))
        if S != 1 and imS.shape[:2] != (H * S, W * S):
            raise SystemExit(frame_path(root, prefix, slot, S) + ": size is not canvas*%d" % S)
        f = frames[slot]
        f["flags"] = FF_PRESENT
        a = imS[..., 3] > 0
        if a.any():
            ys, xs = np.nonzero(a)
            x0, y0 = (xs.min() // S) * S, (ys.min() // S) * S
            x1, y1 = (xs.max() // S + 1) * S, (ys.max() // S + 1) * S
            sub = imS[y0:y1, x0:x1]
            op = sub[..., 3] > 0
            rgba = np.zeros(sub.shape, np.uint8)
            rgba[op, :3] = sub[op, :3]
            rgba[op, 3] = 255
            acc = op & acc_px(sub)
            g = norm_map(yof(sub), lo, hi).astype(np.uint8)
            for k in range(3):
                rgba[..., k][acc] = g[acc]
            emi = op & ~acc & (visor_px(sub) | flash_px(sub))
            data = rgba.tobytes()
            if acc.any():
                f["flags"] |= FF_HAS_ACCENT
                file_flags |= FL_ANY_ACCENT
                data += np.where(acc, 255, 0).astype(np.uint8).tobytes()
            if emi.any():
                f["flags"] |= FF_HAS_EMISSIVE
                file_flags |= FL_ANY_EMISSIVE
                data += np.where(emi, 255, 0).astype(np.uint8).tobytes()
            f.update(x=int(x0), y=int(y0), w=int(x1 - x0), h=int(y1 - y0), data=data)
            stats["body_px"] += int(op.sum())
            stats["accent_px"] += int(acc.sum())
            stats["emissive_px"] += int(emi.sum())
        stats["body"] += 1
        sh = make_shadow_1x(im1)
        g = frames[slot + half]
        g["flags"] = FF_PRESENT | FF_SHADOW
        if sh.any():
            ys, xs = np.nonzero(sh)
            sx0, sy0, sx1, sy1 = xs.min(), ys.min(), xs.max(), ys.max()
            blk = sh[sy0:sy1 + 1, sx0:sx1 + 1]
            big = np.repeat(np.repeat(blk, S, 0), S, 1)
            g.update(x=int(sx0 * S), y=int(sy0 * S), w=int(big.shape[1]), h=int(big.shape[0]),
                     data=np.where(big, 255, 0).astype(np.uint8).tobytes())
        stats["shadow"] += 1
    out = bytearray(64 + 32 * N)
    for i, f in enumerate(frames):
        while len(out) % 4:
            out.append(0)
        off = len(out)
        out += f["data"]
        rec = 64 + 32 * i
        struct.pack_into("<hhHHIII", out, rec, f["x"], f["y"], f["w"], f["h"], f["flags"], off, len(f["data"]))
        out[rec + 20] = 0
        struct.pack_into("<hhH", out, rec + 22, 0, 0, f["legacy"])
        out[rec + 28:rec + 31] = f["radar"]
    out[0:4] = b"TC32"
    struct.pack_into("<HHIHHHBBI", out, 4, 1, 64, file_flags, W, H, N, S, 1, crc)
    out[24:40] = b"UNITTEM.PAL".ljust(16, b"\0")
    struct.pack_into("<III", out, 40, 64, 64 + 32 * N, len(out))
    struct.pack_into("<I", out, 60, zlib.crc32(bytes(out[64:])) & 0xFFFFFFFF)
    return bytes(out), stats, (lo, hi)


def design_ramp(root, prefix, nslots, lo, hi):
    sums = np.zeros((16, 3)); cnt = np.zeros(16)
    for s in range(nslots):
        p = frame_path(root, prefix, s, 1)
        if not os.path.exists(p):
            continue
        im = load(p)
        m = (im[..., 3] > 0) & acc_px(im)
        if not m.any():
            continue
        c = im[m][:, :3].astype(np.int64)
        pos = (norm_map(yof(im[m]), lo, hi) * 15 + 127) // 255
        for k in range(16):
            sel = pos == k
            sums[k] += c[sel].sum(0)
            cnt[k] += sel.sum()
    have = cnt > 0
    ramp = np.where(have[:, None], sums / np.maximum(cnt, 1)[:, None], 0)
    for p in range(16):
        if have[p]:
            continue
        a = next((q for q in range(p - 1, -1, -1) if have[q]), None)
        b = next((q for q in range(p + 1, 16) if have[q]), None)
        if a is not None and b is not None:
            ramp[p] = ramp[a] + (ramp[b] - ramp[a]) * (p - a) / (b - a)
        elif a is not None:
            ramp[p] = ramp[a]
        elif b is not None:
            ramp[p] = ramp[b]
    lines = ["House ramp recovered from the delivered accent pixels (palette index order, 16 = lightest):"]
    for k in range(16):
        c = [int(np.floor(v + 0.5)) for v in ramp[15 - k]]
        lines.append("%d %d %d %d" % (16 + k, c[0], c[1], c[2]))
    return "\n".join(lines) + "\n"


def write_all(root, prefix, shp_path, outdir):
    os.makedirs(outdir, exist_ok=True)
    W, H, shp = read_shp(shp_path)
    res = {}
    for S in (1, 4):
        data, st, (lo, hi) = build(root, prefix, shp_path, S)
        p = "%s/%s_%dx.TC32" % (outdir, prefix, S)
        open(p, "wb").write(data)
        res[S] = (p, len(data), st)
    open("%s/%s_design_ramp.txt" % (outdir, prefix), "w", newline="\n").write(
        design_ramp(root, prefix, len(shp) // 2, lo, hi))
    return res


if __name__ == "__main__":
    if len(sys.argv) != 5:
        raise SystemExit(__doc__.strip().splitlines()[2])
    for S, (p, n, st) in write_all(*sys.argv[1:]).items():
        print("x%d: %s (%d bytes) %s" % (S, p, n, st))

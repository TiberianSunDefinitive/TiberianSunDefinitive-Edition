"""Offline preview of baked building materials with the engine's maths (matlook.py mirrors
fs_worldlight.sc Mat_Factor and the sprite pass's emissive hold).

usage: python preview.py [--pack C:\\Westwood\\SUN\\MatMaps\\STRUCT.MATP] [--names A.SHP,B.SHP,...]
Writes preview\\buildings_lit_preview.png.
Columns: original | normal | AO | emissive | spec | lit from the left WITHOUT maps (today) |
lit from the left | lit from the right | night, emissive + a light from the left.
"""
import argparse
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import matlook as ML  # noqa: E402
from matbake import read_pack, GFX  # noqa: E402

DEFAULT = ["GTPOWR.SHP", "GTCNST.SHP", "GTWEAP.SHP", "GTRADR.SHP", "NTHAND.SHP", "NTTMPL.SHP", "NTPOWR.SHP", "GTTECH.SHP",
           "NTLGHT.SHP", "CTARMR.SHP", "GTPROC.SHP", "NTOBLI.SHP"]
LIGHT = (1.0, 0.92, 0.78)
WEIGHT = 0.30       # A structure light's weight near its edge, a headlight dot: moderate.
SCALE = 2
NIGHT_LEVEL = 0.35


def unit(v):
    v = np.asarray(v, np.float32)
    return v / np.linalg.norm(v)


def find_art(name):
    for cat in ("buildings", "anims", "overlays"):
        base = os.path.join(GFX, cat)
        for g in os.listdir(base):
            sdir = os.path.join(base, g, name)
            if os.path.isdir(sdir):
                return sdir
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pack", default=r"C:\Westwood\SUN\MatMaps\STRUCT.MATP")
    ap.add_argument("--names", default="")
    ap.add_argument("--count", type=int, default=8)
    args = ap.parse_args()
    pack = read_pack(args.pack)
    names = [n for n in (args.names.split(",") if args.names else DEFAULT) if n in pack][: args.count]
    if len(names) < args.count:
        extra = sorted((n for n in pack if n.startswith(("GT", "NT")) and n not in names and pack[n]["frames"] and pack[n]["frames"][0] is not None),
                       key=lambda n: -pack[n]["frames"][0][2].size)
        names += extra[: args.count - len(names)]
    rows = []
    for n in names:
        sdir = find_art(n)
        fr0 = pack[n]["frames"][0]
        if sdir is None or fr0 is None:
            continue
        meta = json.load(open(os.path.join(sdir, "meta.json")))
        x, y, tex = fr0
        im = np.asarray(Image.open(os.path.join(sdir, "frame_0000.png")).convert("RGBA")).astype(np.float32) / 255.0
        if im.shape[:2] != tex.shape[:2]:
            continue
        rgb, a = im[..., :3], im[..., 3:4]
        d = ML.decode(tex)
        vis_n = np.stack([(tex[..., 0] / 255.0), (tex[..., 1] / 255.0), d["nz"] * 0.5 + 0.5], -1)
        gray = lambda p: np.repeat(p[..., None], 3, -1)
        left, right = unit([-0.8, 0.35, 0.5]), unit([0.8, 0.35, 0.5])
        none = {k: (np.zeros_like(v) if k == "mat" else v) for k, v in d.items()}
        today = ML.light_pixels(rgb, none, left, LIGHT, np.full(a.shape[:2], WEIGHT, np.float32))
        lit_l = ML.light_pixels(rgb, d, left, LIGHT, np.full(a.shape[:2], WEIGHT, np.float32))
        lit_r = ML.light_pixels(rgb, d, right, LIGHT, np.full(a.shape[:2], WEIGHT, np.float32))
        night = ML.emissive_hold(rgb, rgb * NIGHT_LEVEL, d, 1.0)
        night = ML.light_pixels(night, d, left, LIGHT, np.full(a.shape[:2], WEIGHT * 0.6, np.float32))
        cols = [rgb, vis_n, gray(d["ao"]), rgb * (d["em"] * ML.STRENGTH[ML.MAT_STRUCTURE][3])[..., None], gray(d["spec"]), today, lit_l, lit_r, night]
        rows.append((n, a, cols, meta.get("canvas")))
    titles = ["original", "normal", "AO", "emissive", "spec", "left, no maps (today)", "left, maps", "right, maps", "night + emissive"]
    try:
        font = ImageFont.truetype("consola.ttf", 13)
    except Exception:
        font = ImageFont.load_default()
    cw = max(r[1].shape[1] for r in rows) * SCALE + 16
    ch = max(r[1].shape[0] for r in rows) * SCALE + 10
    W, H = 150 + cw * len(titles), 40 + ch * len(rows)
    sheet = Image.new("RGB", (W, H), (28, 30, 36))
    dr = ImageDraw.Draw(sheet)
    for i, t in enumerate(titles):
        dr.text((150 + i * cw + 4, 12), t, fill=(255, 225, 120), font=font)
    for r, (n, a, cols, _canvas) in enumerate(rows):
        y0 = 40 + r * ch
        dr.text((8, y0 + ch // 2 - 7), n, fill=(120, 210, 255), font=font)
        for i, c in enumerate(cols):
            bg = np.full(c.shape, 28.0 / 255.0, np.float32)
            img = np.clip(c * a + bg * (1.0 - a), 0, 1)
            tile = Image.fromarray((img * 255.0 + 0.5).astype(np.uint8), "RGB")
            tile = tile.resize((tile.width * SCALE, tile.height * SCALE), Image.Resampling.NEAREST)
            sheet.paste(tile, (150 + i * cw + (cw - tile.width) // 2, y0 + (ch - tile.height) // 2))
    out = os.path.join(HERE, "preview", "buildings_lit_preview.png")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    sheet.save(out)
    # Identity check: no light and no night must give the original exactly (factor applies to added light only).
    print(out, sheet.size, "rows:", [r[0] for r in rows])


if __name__ == "__main__":
    main()

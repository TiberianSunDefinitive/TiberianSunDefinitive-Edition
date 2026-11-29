"""Generate reference grids for root infantry SHPs (WEEDGUY, E1GDI, E1NOD), unnamed TMP terrain tiles, overlays, and smudges."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import json
import os
import sys
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\graphics'))
from gcommon import read_shp, pal_from_bytes, shp_frame_rgba_mask

ROOT = r"c:\Westwood\SUN"
INF_OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\exports\\reference_grids\\infantry')
TER_OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\exports\\reference_grids\\terrain')
PAL_PATH = os.path.join(ROOT, "modernization", "graphics", "palettes", "UNITTEM.PAL")


def get_font(size=11):
    try:
        return ImageFont.truetype("consola.ttf", size)
    except Exception:
        return ImageFont.load_default()


def make_root_shp_grid(shp_name, out_path, cols=16, scale=2):
    shp_path = os.path.join(ROOT, shp_name)
    data = open(shp_path, "rb").read()
    pal = pal_from_bytes(open(PAL_PATH, "rb").read())
    W, H, fr = read_shp(data)
    total = len(fr)
    half = total // 2
    rows = (half + cols - 1) // cols

    cw = W * scale + 8
    ch = H * scale + 24
    header_h = 36
    pad = 8
    out = Image.new("RGBA", (pad * 2 + cols * cw, pad * 2 + header_h + rows * ch), (26, 29, 36, 255))
    draw = ImageDraw.Draw(out)
    font = get_font(11)
    font_hdr = get_font(15)

    draw.rectangle([0, 0, out.width, header_h], fill=(38, 42, 52, 255))
    draw.text(
        (pad, 9),
        f"{os.path.splitext(shp_name)[0]}  (Root {shp_name})   |   Canvas: {W}x{H}   |   Body frames: {half} (Total w/ shadows: {total})   |   {scale}x",
        fill=(235, 240, 250, 255),
        font=font_hdr,
    )

    for idx in range(half):
        r = idx // cols
        c = idx % cols
        x0 = pad + c * cw
        y0 = pad + header_h + r * ch
        draw.rectangle([x0, y0, x0 + cw - 2, y0 + ch - 2], fill=(42, 46, 56, 255), outline=(62, 68, 82, 255))
        draw.text((x0 + 4, y0 + 5), f"{idx:03d}", fill=(200, 205, 215, 255), font=font)

        sx0 = x0 + 4
        sy0 = y0 + 20
        cx = sx0 + (W * scale) // 2
        cy = sy0 + (H * scale) // 2
        draw.line([cx - 4, cy, cx + 4, cy], fill=(70, 76, 92, 255), width=1)
        draw.line([cx, cy - 4, cx, cy + 4], fill=(70, 76, 92, 255), width=1)

        canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        sh_idx = idx + half
        if sh_idx < total:
            sf = fr[sh_idx]
            if sf["w"] and sf["h"]:
                rgba, _ = shp_frame_rgba_mask(sf, pal, False)
                s_img = Image.frombytes("RGBA", (sf["w"], sf["h"]), bytes(rgba))
                _, _, _, a = s_img.split()
                a = a.point(lambda v: 128 if v > 0 else 0)
                s_img = Image.merge("RGBA", (Image.new("L", s_img.size, 0), Image.new("L", s_img.size, 0), Image.new("L", s_img.size, 0), a))
                canvas.alpha_composite(s_img, (sf["x"], sf["y"]))
        bf = fr[idx]
        if bf["w"] and bf["h"]:
            rgba, _ = shp_frame_rgba_mask(bf, pal, False)
            b_img = Image.frombytes("RGBA", (bf["w"], bf["h"]), bytes(rgba))
            canvas.alpha_composite(b_img, (bf["x"], bf["y"]))

        if scale != 1:
            canvas = canvas.resize((W * scale, H * scale), Image.Resampling.NEAREST)
        out.alpha_composite(canvas, (sx0, sy0))

    out.convert("RGB").save(out_path, optimize=True)
    print(f"Generated {out_path}")


def build_unnamed_tmp_grids():
    from make_terrain_grids import assemble_tmp_preview, render_tile_grid
    tt_dir = os.path.join(ROOT, "modernization", "graphics", "terrain_tiles")
    items = []
    for entry in sorted(os.listdir(tt_dir)):
        epath = os.path.join(tt_dir, entry)
        if not os.path.isdir(epath):
            continue
        for sub in sorted(os.listdir(epath)):
            sdir = os.path.join(epath, sub)
            mpath = os.path.join(sdir, "meta.json")
            if not os.path.exists(mpath):
                continue
            with open(mpath, "r") as f:
                meta = json.load(f)
            if meta.get("kind") != "TMP" or meta.get("theater") in ("TEM", "SNO"):
                continue
            im = assemble_tmp_preview(sdir, meta)
            if im is not None:
                items.append((sub, im, meta))

    page_size = 200
    pages = [items[i : i + page_size] for i in range(0, len(items), page_size)]
    for pi, chunk in enumerate(pages, 1):
        suffix = f"_p{pi}" if len(pages) > 1 else ""
        fname = f"terrain_tiles_unnamed_tmp{suffix}_grid.png"
        title = f"Terrain Tiles (Unnamed / Mix Hash TMPs) ({len(chunk)} of {len(items)}, page {pi}/{len(pages)})"
        render_tile_grid(chunk, title, os.path.join(TER_OUT, fname))


def build_category_grid(cat, title, out_name):
    cat_dir = os.path.join(ROOT, "modernization", "graphics", cat)
    items = []
    for entry in sorted(os.listdir(cat_dir)):
        epath = os.path.join(cat_dir, entry)
        if not os.path.isdir(epath):
            continue
        for sub in sorted(os.listdir(epath)):
            sdir = os.path.join(epath, sub)
            mpath = os.path.join(sdir, "meta.json")
            if not os.path.exists(mpath):
                continue
            with open(mpath, "r") as f:
                meta = json.load(f)
            W, H = meta["canvas"]
            frames = meta.get("frames", [])
            if not frames:
                continue
            # Pick first non-empty frame
            chosen = None
            for fr in frames:
                if not fr.get("empty"):
                    fp = os.path.join(sdir, f"frame_{fr['i']:04d}.png")
                    if os.path.exists(fp):
                        chosen = (fr, fp)
                        break
            if not chosen:
                continue
            fr, fp = chosen
            canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
            canvas.alpha_composite(Image.open(fp).convert("RGBA"), (fr["x"], fr["y"]))
            bb = canvas.getbbox()
            if bb:
                canvas = canvas.crop(bb)
            items.append((sub, canvas, meta))

    if not items:
        return
    font = get_font(11)
    font_hdr = get_font(15)
    cols = 10
    thumbs = []
    for label, im, meta in items:
        scale = min(1.0, 140 / im.width, 100 / im.height)
        tim = im.resize((max(1, int(im.width * scale)), max(1, int(im.height * scale))), Image.Resampling.BILINEAR) if scale < 1.0 else im
        thumbs.append((label, tim, meta))

    cell_w = max(max(t.width for _, t, _ in thumbs) + 12, 140)
    cell_h = max(t.height for _, t, _ in thumbs) + 28
    rows = (len(thumbs) + cols - 1) // cols
    header_h = 36
    pad = 8
    out = Image.new("RGBA", (pad * 2 + cols * cell_w, pad * 2 + header_h + rows * cell_h), (26, 29, 36, 255))
    draw = ImageDraw.Draw(out)
    draw.rectangle([0, 0, out.width, header_h], fill=(38, 42, 52, 255))
    draw.text((pad, 9), f"{title} ({len(thumbs)} assets)", fill=(235, 240, 250, 255), font=font_hdr)

    for idx, (label, tim, meta) in enumerate(thumbs):
        r = idx // cols
        c = idx % cols
        x0 = pad + c * cell_w
        y0 = pad + header_h + r * cell_h
        draw.rectangle([x0, y0, x0 + cell_w - 3, y0 + cell_h - 3], fill=(40, 44, 54, 255), outline=(60, 66, 80, 255))
        draw.text((x0 + 4, y0 + 3), f"{label} ({meta['frame_count']}f)", fill=(255, 225, 120, 255), font=font)
        ox = x0 + (cell_w - tim.width) // 2
        oy = y0 + 20 + (cell_h - 24 - tim.height) // 2
        out.alpha_composite(tim, (ox, oy))

    out_path = os.path.join(TER_OUT, out_name)
    out.convert("RGB").save(out_path, optimize=True)
    print(f"Generated {out_path} ({len(thumbs)} items)")


def main():
    os.makedirs(INF_OUT, exist_ok=True)
    os.makedirs(TER_OUT, exist_ok=True)
    for shp in ("WEEDGUY.SHP", "E1GDI.SHP", "E1NOD.SHP"):
        if os.path.exists(os.path.join(ROOT, shp)):
            name = os.path.splitext(shp)[0]
            make_root_shp_grid(shp, os.path.join(INF_OUT, f"{name}_grid.png"))
    build_unnamed_tmp_grids()
    build_category_grid("overlays", "Terrain Overlays (Tiberium, Walls, Bridges, Crates)", "terrain_overlays_grid.png")
    build_category_grid("smudges", "Terrain Smudges (Craters & Scorch Marks)", "terrain_smudges_grid.png")


if __name__ == "__main__":
    main()

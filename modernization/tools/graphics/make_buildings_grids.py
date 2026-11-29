"""Generate reference grids for all buildings in modernization/graphics/buildings and root building SHPs."""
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
BLD_DIR = os.path.join(ROOT, "modernization", "graphics", "buildings")
OUT_DIR = os.path.join(ROOT, "modernization", "exports", "reference_grids", "buildings")
PAL_PATH = os.path.join(ROOT, "modernization", "graphics", "palettes", "UNITTEM.PAL")

ROOT_BLD_SHPS = [
    "CA0008.SHP",
    "CT0008.SHP",
    "GARBARR.SHP",
    "GARFLAG.SHP",
    "NADPSA.SHP",
    "NADPSAMK.SHP",
    "NTDPSA.SHP",
    "NTDPSAMK.SHP",
]


def get_font(size=11):
    try:
        return ImageFont.truetype("consola.ttf", size)
    except Exception:
        return ImageFont.load_default()


def load_shp_frames(sdir, meta):
    """Load all non-empty frames as cropped RGBA images on their canvas."""
    W, H = meta["canvas"]
    out = []
    for fr in meta.get("frames", []):
        idx = fr["i"]
        if fr.get("empty"):
            out.append((idx, None))
            continue
        fp = os.path.join(sdir, f"frame_{idx:04d}.png")
        if not os.path.exists(fp):
            out.append((idx, None))
            continue
        canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        canvas.alpha_composite(Image.open(fp).convert("RGBA"), (fr["x"], fr["y"]))
        bb = canvas.getbbox()
        out.append((idx, canvas.crop(bb) if bb else None))
    return out


def load_root_shp_frames(shp_name, pal):
    shp_path = os.path.join(ROOT, shp_name)
    data = open(shp_path, "rb").read()
    W, H, fr = read_shp(data)
    out = []
    for idx, f in enumerate(fr):
        if not f["w"] or not f["h"]:
            out.append((idx, None))
            continue
        rgba, _ = shp_frame_rgba_mask(f, pal, False)
        im = Image.frombytes("RGBA", (f["w"], f["h"]), bytes(rgba))
        canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        canvas.alpha_composite(im, (f["x"], f["y"]))
        bb = canvas.getbbox()
        out.append((idx, canvas.crop(bb) if bb else None))
    return (W, H), out


def classify_building(group):
    u = group.upper()
    if u.startswith("ABAN"):
        return "abandoned"
    if u.startswith(("GA", "GT")):
        return "gdi"
    if u.startswith(("NA", "NT")):
        return "nod"
    if u.startswith(("CA", "CT", "CITY", "CIV")):
        return "civilian_tech"
    return "other_and_root"


def make_overview_pages(assets, page_size=168, cols=8):
    font = get_font(11)
    font_hdr = get_font(15)
    pages = [assets[i : i + page_size] for i in range(0, len(assets), page_size)]
    for pi, chunk in enumerate(pages, 1):
        thumbs = []
        for group, sub, canvas_sz, frames in chunk:
            first_im = next((im for _, im in frames if im is not None), None)
            if first_im is None:
                first_im = Image.new("RGBA", (32, 32), (0, 0, 0, 0))
            scale = min(1.0, 170 / first_im.width, 130 / first_im.height)
            tim = (
                first_im.resize(
                    (max(1, int(first_im.width * scale)), max(1, int(first_im.height * scale))),
                    Image.Resampling.BILINEAR,
                )
                if scale < 1.0
                else first_im
            )
            thumbs.append((group, sub, canvas_sz, len(frames), tim))

        cw = max(max(t.width for *_, t in thumbs) + 14, 185)
        ch = max(t.height for *_, t in thumbs) + 34
        rows = (len(thumbs) + cols - 1) // cols
        header_h = 36
        pad = 8
        out = Image.new("RGBA", (pad * 2 + cols * cw, pad * 2 + header_h + rows * ch), (26, 29, 36, 255))
        draw = ImageDraw.Draw(out)
        draw.rectangle([0, 0, out.width, header_h], fill=(38, 42, 52, 255))
        draw.text(
            (pad, 9),
            f"Buildings Overview — Page {pi}/{len(pages)} ({len(thumbs)} of {len(assets)} SHP assets)",
            fill=(235, 240, 250, 255),
            font=font_hdr,
        )

        for idx, (group, sub, canvas_sz, fcnt, tim) in enumerate(thumbs):
            r = idx // cols
            c = idx % cols
            x0 = pad + c * cw
            y0 = pad + header_h + r * ch
            draw.rectangle([x0, y0, x0 + cw - 3, y0 + ch - 3], fill=(40, 44, 54, 255), outline=(60, 66, 80, 255))
            draw.text((x0 + 4, y0 + 3), f"{sub} ({fcnt}f, {canvas_sz[0]}x{canvas_sz[1]})", fill=(255, 225, 120, 255), font=font)
            ox = x0 + (cw - tim.width) // 2
            oy = y0 + 22 + (ch - 26 - tim.height) // 2
            out.alpha_composite(tim, (ox, oy))

        out_path = os.path.join(OUT_DIR, f"buildings_overview_p{pi}_grid.png")
        out.convert("RGB").save(out_path, optimize=True)
        print(f"Generated {out_path}")


def make_all_frames_bucket(cat_name, items, cols=10, thumb_max=(140, 110)):
    """Render all frames of every SHP in a category, paginated to keep image heights reasonable."""
    font = get_font(11)
    font_hdr = get_font(15)
    cw = thumb_max[0] + 12
    ch = thumb_max[1] + 24
    sec_hdr_h = 24
    header_h = 36
    pad = 8
    max_rows_per_page = 34

    # Split items into pages by total row budget
    pages = []
    cur_page = []
    cur_rows = 0
    for item in items:
        n_rows = max(1, (len(item[3]) + cols - 1) // cols)
        if cur_page and cur_rows + n_rows + 1 > max_rows_per_page:
            pages.append(cur_page)
            cur_page = []
            cur_rows = 0
        cur_page.append(item)
        cur_rows += n_rows + 1
    if cur_page:
        pages.append(cur_page)

    for pi, chunk in enumerate(pages, 1):
        total_rows = sum(max(1, (len(it[3]) + cols - 1) // cols) for it in chunk)
        out_w = pad * 2 + cols * cw
        out_h = pad * 2 + header_h + total_rows * ch + len(chunk) * sec_hdr_h
        out = Image.new("RGBA", (out_w, out_h), (26, 29, 36, 255))
        draw = ImageDraw.Draw(out)
        draw.rectangle([0, 0, out_w, header_h], fill=(38, 42, 52, 255))
        suffix = f"_p{pi}" if len(pages) > 1 else ""
        draw.text(
            (pad, 9),
            f"Buildings All Frames — {cat_name.replace('_', ' ').title()} (page {pi}/{len(pages)}, {len(chunk)} SHPs)",
            fill=(235, 240, 250, 255),
            font=font_hdr,
        )

        cy = pad + header_h
        for group, sub, canvas_sz, frames in chunk:
            draw.rectangle([pad, cy, out_w - pad, cy + sec_hdr_h - 2], fill=(50, 56, 70, 255))
            draw.text(
                (pad + 6, cy + 5),
                f"{group} / {sub} — {len(frames)} frames (canvas {canvas_sz[0]}x{canvas_sz[1]})",
                fill=(120, 210, 255, 255),
                font=font,
            )
            cy += sec_hdr_h
            for i, (fidx, im) in enumerate(frames):
                r = i // cols
                c = i % cols
                x0 = pad + c * cw
                y0 = cy + r * ch
                draw.rectangle([x0, y0, x0 + cw - 3, y0 + ch - 3], fill=(40, 44, 54, 255), outline=(60, 66, 80, 255))
                draw.text((x0 + 4, y0 + 3), f"{fidx:03d}", fill=(255, 225, 120, 255), font=font)
                if im is not None:
                    sc = min(1.0, thumb_max[0] / im.width, thumb_max[1] / im.height)
                    tim = im.resize((max(1, int(im.width * sc)), max(1, int(im.height * sc))), Image.Resampling.BILINEAR) if sc < 1.0 else im
                    ox = x0 + (cw - tim.width) // 2
                    oy = y0 + 18 + (ch - 22 - tim.height) // 2
                    out.alpha_composite(tim, (ox, oy))
            cy += max(1, (len(frames) + cols - 1) // cols) * ch

        out_path = os.path.join(OUT_DIR, f"buildings_{cat_name}{suffix}_frames_grid.png")
        out.convert("RGB").save(out_path, optimize=True)
        print(f"Generated {out_path}")


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    pal = pal_from_bytes(open(PAL_PATH, "rb").read())

    assets = []
    for group in sorted(os.listdir(BLD_DIR)):
        gdir = os.path.join(BLD_DIR, group)
        if not os.path.isdir(gdir):
            continue
        for sub in sorted(os.listdir(gdir)):
            sdir = os.path.join(gdir, sub)
            mpath = os.path.join(sdir, "meta.json")
            if not os.path.exists(mpath):
                continue
            with open(mpath, "r") as f:
                meta = json.load(f)
            frames = load_shp_frames(sdir, meta)
            assets.append((group, sub, meta["canvas"], frames))

    for shp in ROOT_BLD_SHPS:
        if os.path.exists(os.path.join(ROOT, shp)):
            csz, frames = load_root_shp_frames(shp, pal)
            assets.append(("ROOT", shp, list(csz), frames))

    print(f"Loaded {len(assets)} building SHP assets.")
    make_overview_pages(assets)

    buckets = {}
    for item in assets:
        cat = classify_building(item[0])
        buckets.setdefault(cat, []).append(item)

    for cat, items in sorted(buckets.items()):
        make_all_frames_bucket(cat, items)


if __name__ == "__main__":
    main()

"""Generate side-by-side Original (Nearest 4x) vs Lanczos (4x) Albedo grids across Infantry, Terrain, Buildings, and Voxels."""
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
import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\graphics'))
from infer_normals import get_font
from make_terrain_grids import assemble_tmp_preview, composite_shp_frame, classify_tile
from make_buildings_grids import load_shp_frames
from make_voxel_grids import parse_vxl_and_render
from gcommon import pal_from_bytes

ROOT = r"c:\Westwood\SUN"
GFX = os.path.join(ROOT, "modernization", "graphics")
PAL_PATH = os.path.join(GFX, "palettes", "UNITTEM.PAL")
OUT_DIR = os.path.join(ROOT, "modernization", "exports", "hd_samplers", "albedo_vs_lanczos")


def lanczos_4x_clean(img_1x):
    w, h = img_1x.size
    up = img_1x.resize((w * 4, h * 4), Image.Resampling.LANCZOS)
    arr = np.asarray(up, dtype=np.uint8).copy()
    arr[..., 3] = np.where(arr[..., 3] > 96, 255, 0).astype(np.uint8)
    return Image.fromarray(arr, "RGBA")


def render_pair_grid(items, title, out_path, pair_cols=4, thumb_max=(140, 120)):
    """Each item is (label, img_1x). Renders [Nearest 4x | Lanczos 4x] side-by-side in pairs."""
    font = get_font(11)
    font_hdr = get_font(15)
    sub_w, sub_h = thumb_max
    pair_w = sub_w * 2 + 12
    pair_h = sub_h + 26
    rows = (len(items) + pair_cols - 1) // pair_cols
    hdr_h = 38
    pad = 8

    out = Image.new("RGBA", (pad * 2 + pair_cols * pair_w, pad * 2 + hdr_h + rows * pair_h), (20, 22, 28, 255))
    draw = ImageDraw.Draw(out)
    draw.rectangle([0, 0, out.width, hdr_h], fill=(32, 36, 46, 255))
    draw.text((pad, 10), f"{title}   [Left: Nearest 4x | Right: Lanczos 4x]", fill=(235, 240, 250, 255), font=font_hdr)

    for idx, (lbl, im1) in enumerate(items):
        r, c = idx // pair_cols, idx % pair_cols
        x0, y0 = pad + c * pair_w, pad + hdr_h + r * pair_h
        draw.rectangle([x0, y0, x0 + pair_w - 4, y0 + pair_h - 4], fill=(30, 34, 43, 255), outline=(56, 62, 76, 255))
        draw.rectangle([x0 + 1, y0 + 1, x0 + pair_w - 5, y0 + 18], fill=(26, 29, 38, 255))
        draw.text((x0 + 5, y0 + 4), lbl, fill=(255, 225, 120, 255), font=font)
        # Divider line between Nearest and Lanczos
        mid_x = x0 + 4 + sub_w + 2
        draw.line([mid_x, y0 + 20, mid_x, y0 + pair_h - 6], fill=(50, 56, 70, 255), width=1)

        near4 = im1.resize((im1.width * 4, im1.height * 4), Image.Resampling.NEAREST)
        lanc4 = lanczos_4x_clean(im1)
        sc = min(1.0, sub_w / max(1, near4.width), sub_h / max(1, near4.height))
        tw, th = max(1, int(near4.width * sc)), max(1, int(near4.height * sc))

        n_disp = near4.resize((tw, th), Image.Resampling.NEAREST) if sc < 1.0 else near4
        l_disp = lanc4.resize((tw, th), Image.Resampling.LANCZOS) if sc < 1.0 else lanc4

        oy = y0 + 20 + (sub_h - th) // 2
        out.alpha_composite(n_disp, (x0 + 4 + (sub_w - tw) // 2, oy))
        out.alpha_composite(l_disp, (mid_x + 2 + (sub_w - tw) // 2, oy))

    out.convert("RGB").save(out_path, optimize=True)
    print(f"Generated {out_path} ({len(items)} pairs)")


def do_infantry():
    inf_dir = os.path.join(GFX, "infantry")
    items = []
    for unit in sorted(os.listdir(inf_dir)):
        udir = os.path.join(inf_dir, unit)
        if not os.path.isdir(udir):
            continue
        shp_dirs = [d for d in os.listdir(udir) if os.path.isdir(os.path.join(udir, d))]
        if not shp_dirs:
            continue
        sdir = os.path.join(udir, shp_dirs[0])
        mpath = os.path.join(sdir, "meta.json")
        if not os.path.exists(mpath):
            continue
        meta = json.load(open(mpath))
        W, H = meta["canvas"]
        bf = meta["frames"][0]
        if not bf.get("empty"):
            bp = os.path.join(sdir, "frame_0000.png")
            if os.path.exists(bp):
                canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
                canvas.alpha_composite(Image.open(bp).convert("RGBA"), (bf["x"], bf["y"]))
                bb = canvas.getbbox()
                items.append((unit, canvas.crop(bb) if bb else canvas))
    render_pair_grid(items, f"Infantry Albedo ({len(items)} units)", os.path.join(OUT_DIR, "infantry_albedo_vs_lanczos.png"), pair_cols=4, thumb_max=(110, 110))


def do_terrain():
    tobj_dir = os.path.join(GFX, "terrain_objects")
    for th in ("TEM", "SNO"):
        items = []
        for name in sorted(os.listdir(tobj_dir)):
            sdir = os.path.join(tobj_dir, name, f"{name}.{th}")
            mpath = os.path.join(sdir, "meta.json")
            if not os.path.exists(mpath):
                continue
            meta = json.load(open(mpath))
            im = composite_shp_frame(sdir, meta, 0, with_next_shadow=(meta.get("frame_count", 0) == 2))
            bb = im.getbbox()
            items.append((f"{name}.{th}", im.crop(bb) if bb else im))
        if items:
            render_pair_grid(items, f"Terrain Objects {th} ({len(items)} assets)", os.path.join(OUT_DIR, f"terrain_objects_{th}_albedo_vs_lanczos.png"), pair_cols=4, thumb_max=(150, 130))

    tt_dir = os.path.join(GFX, "terrain_tiles")
    buckets = {}
    for entry in sorted(os.listdir(tt_dir)):
        epath = os.path.join(tt_dir, entry)
        if not os.path.isdir(epath):
            continue
        for sub in sorted(os.listdir(epath)):
            sdir = os.path.join(epath, sub)
            mpath = os.path.join(sdir, "meta.json")
            if not os.path.exists(mpath):
                continue
            meta = json.load(open(mpath))
            if meta.get("kind") != "TMP":
                continue
            th = meta.get("theater")
            if th not in ("TEM", "SNO"):
                continue
            im = assemble_tmp_preview(sdir, meta)
            if im is None:
                continue
            cat = classify_tile(entry)
            bx, by = meta.get("grid", [1, 1])
            buckets.setdefault((th, cat), []).append((f"{sub} [{bx}x{by}]", im))

    for (th, cat), items in sorted(buckets.items()):
        pages = [items[i : i + 120] for i in range(0, len(items), 120)]
        for pi, chunk in enumerate(pages, 1):
            sfx = f"_p{pi}" if len(pages) > 1 else ""
            render_pair_grid(
                chunk,
                f"Terrain Tiles ({th}) {cat} (p{pi}/{len(pages)})",
                os.path.join(OUT_DIR, f"terrain_tiles_{th}_{cat}{sfx}_albedo_vs_lanczos.png"),
                pair_cols=4,
                thumb_max=(160, 120),
            )


def do_buildings():
    bld_dir = os.path.join(GFX, "buildings")
    items = []
    for group in sorted(os.listdir(bld_dir)):
        gdir = os.path.join(bld_dir, group)
        if not os.path.isdir(gdir):
            continue
        for sub in sorted(os.listdir(gdir)):
            sdir = os.path.join(gdir, sub)
            mpath = os.path.join(sdir, "meta.json")
            if not os.path.exists(mpath):
                continue
            meta = json.load(open(mpath))
            frames = load_shp_frames(sdir, meta)
            first_im = next((im for _, im in frames if im is not None), None)
            if first_im is not None:
                items.append((sub, first_im))

    pages = [items[i : i + 120] for i in range(0, len(items), 120)]
    for pi, chunk in enumerate(pages, 1):
        render_pair_grid(
            chunk,
            f"Buildings Albedo (p{pi}/{len(pages)})",
            os.path.join(OUT_DIR, f"buildings_p{pi}_albedo_vs_lanczos.png"),
            pair_cols=4,
            thumb_max=(160, 130),
        )


def do_voxels():
    vxl_dir = os.path.join(GFX, "voxels")
    pal = pal_from_bytes(open(PAL_PATH, "rb").read())
    items = []
    for name in sorted(os.listdir(vxl_dir)):
        d = os.path.join(vxl_dir, name)
        if not os.path.isdir(d):
            continue
        vx = [f for f in os.listdir(d) if f.upper().endswith(".VXL")]
        hv = [f for f in os.listdir(d) if f.upper().endswith(".HVA")]
        if not vx:
            continue
        vb = open(os.path.join(d, vx[0]), "rb").read()
        hb = open(os.path.join(d, hv[0]), "rb").read() if hv else None
        res = parse_vxl_and_render(vb, hb, pal)
        if res is not None:
            items.append((name, res[0]))
    render_pair_grid(items, f"Voxels Albedo ({len(items)} models)", os.path.join(OUT_DIR, "voxels_albedo_vs_lanczos.png"), pair_cols=4, thumb_max=(120, 110))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    do_infantry()
    do_terrain()
    do_buildings()
    do_voxels()


if __name__ == "__main__":
    main()

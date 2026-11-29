"""Generate reference grids for all terrain objects and terrain tiles in modernization/graphics."""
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
import re
from PIL import Image, ImageDraw, ImageFont

GRAPHICS_BASE = (_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics')
TERRAIN_OBJ_DIR = os.path.join(GRAPHICS_BASE, "terrain_objects")
TERRAIN_TILE_DIR = os.path.join(GRAPHICS_BASE, "terrain_tiles")
OUT_DIR = (_SUN_DEV.replace("/", "\\") + '\\modernization\\exports\\reference_grids\\terrain')


def get_font(size=11):
    try:
        return ImageFont.truetype("consola.ttf", size)
    except Exception:
        return ImageFont.load_default()


def composite_shp_frame(shp_dir, meta, idx, with_next_shadow=False):
    """Composite a terrain_object SHP frame onto its full [W, H] canvas."""
    W, H = meta["canvas"]
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    frames = meta["frames"]
    if with_next_shadow and idx + 1 < len(frames):
        sf = frames[idx + 1]
        if not sf.get("empty"):
            sp = os.path.join(shp_dir, f"frame_{idx + 1:04d}.png")
            if os.path.exists(sp):
                s_img = Image.open(sp).convert("RGBA")
                # Terrain object shadows in SHP are solid black or indexed; render semi-transparent
                r, g, b, a = s_img.split()
                a = a.point(lambda v: min(v, 128))
                s_img = Image.merge("RGBA", (r, g, b, a))
                canvas.alpha_composite(s_img, (sf["x"], sf["y"]))
    bf = frames[idx]
    if not bf.get("empty"):
        bp = os.path.join(shp_dir, f"frame_{idx:04d}.png")
        if os.path.exists(bp):
            b_img = Image.open(bp).convert("RGBA")
            canvas.alpha_composite(b_img, (bf["x"], bf["y"]))
    return canvas


def build_terrain_objects_grids():
    """Generate TEM, SNO, and animated-frames reference grids for all 43 terrain_objects."""
    by_theater = {"TEM": [], "SNO": []}
    animated = []

    for obj_name in sorted(os.listdir(TERRAIN_OBJ_DIR)):
        obj_path = os.path.join(TERRAIN_OBJ_DIR, obj_name)
        if not os.path.isdir(obj_path):
            continue
        for sub in sorted(os.listdir(obj_path)):
            sdir = os.path.join(obj_path, sub)
            mpath = os.path.join(sdir, "meta.json")
            if not os.path.exists(mpath):
                continue
            with open(mpath, "r") as f:
                meta = json.load(f)
            th = meta.get("theater") or "TEM"
            # For 2-frame trees/flora, frame 0 is body and frame 1 is shadow
            fc = meta.get("frame_count", 0)
            if fc == 2:
                img = composite_shp_frame(sdir, meta, 0, with_next_shadow=True)
            else:
                img = composite_shp_frame(sdir, meta, 0, with_next_shadow=False)
                animated.append((sub, sdir, meta))
            bbox = img.getbbox()
            if bbox:
                img = img.crop(bbox)
            by_theater.setdefault(th, []).append((sub, img, meta))

    font = get_font(11)
    font_hdr = get_font(15)

    for th, items in by_theater.items():
        if not items:
            continue
        cols = 8
        max_w = max(im.width for _, im, _ in items)
        max_h = max(im.height for _, im, _ in items)
        cw = max(max_w + 16, 130)
        ch = max_h + 34
        rows = (len(items) + cols - 1) // cols
        header_h = 36
        pad = 10

        out = Image.new("RGBA", (pad * 2 + cols * cw, pad * 2 + header_h + rows * ch), (26, 29, 36, 255))
        draw = ImageDraw.Draw(out)
        draw.rectangle([0, 0, out.width, header_h], fill=(38, 42, 52, 255))
        draw.text(
            (pad, 9),
            f"Terrain Objects — {th} ({len(items)} assets)",
            fill=(235, 240, 250, 255),
            font=font_hdr,
        )

        for idx, (sub, im, meta) in enumerate(items):
            r = idx // cols
            c = idx % cols
            x0 = pad + c * cw
            y0 = pad + header_h + r * ch
            draw.rectangle([x0, y0, x0 + cw - 3, y0 + ch - 3], fill=(42, 46, 56, 255), outline=(62, 68, 82, 255))
            draw.text((x0 + 5, y0 + 4), f"{sub} ({meta['frame_count']}f)", fill=(255, 225, 120, 255), font=font)
            ox = x0 + (cw - im.width) // 2
            oy = y0 + 22 + (max_h - im.height) // 2
            out.alpha_composite(im, (ox, oy))

        out_path = os.path.join(OUT_DIR, f"terrain_objects_{th}_grid.png")
        out.convert("RGB").save(out_path, optimize=True)
        print(f"Generated {out_path}")

    # Multi-frame terrain objects sheet (BIGBLUE3, TIBTRE01..03)
    if animated:
        max_frames = max(m["frame_count"] for _, _, m in animated)
        cols = 11
        # Compute cell size from cropped union
        samples = []
        max_w, max_h = 0, 0
        for sub, sdir, meta in animated:
            frs = []
            for i in range(meta["frame_count"]):
                im = composite_shp_frame(sdir, meta, i, with_next_shadow=False)
                frs.append(im)
                bb = im.getbbox()
                if bb:
                    max_w = max(max_w, bb[2] - bb[0])
                    max_h = max(max_h, bb[3] - bb[1])
            samples.append((sub, sdir, meta, frs))

        cw = max(max_w + 12, 90)
        ch = max_h + 26
        pad = 10
        header_h = 36
        total_rows = sum((len(frs) + cols - 1) // cols for _, _, _, frs in samples)
        sec_hdr_h = 24
        out_h = pad * 2 + header_h + total_rows * ch + len(samples) * sec_hdr_h
        out_w = pad * 2 + cols * cw

        out = Image.new("RGBA", (out_w, out_h), (26, 29, 36, 255))
        draw = ImageDraw.Draw(out)
        draw.rectangle([0, 0, out_w, header_h], fill=(38, 42, 52, 255))
        draw.text((pad, 9), f"Terrain Objects — Multi-Frame Animations ({len(samples)} assets)", fill=(235, 240, 250, 255), font=font_hdr)

        cy = pad + header_h
        for sub, sdir, meta, frs in samples:
            draw.rectangle([pad, cy, out_w - pad, cy + sec_hdr_h - 2], fill=(50, 56, 70, 255))
            draw.text((pad + 6, cy + 5), f"{sub} — {len(frs)} frames (canvas {meta['canvas'][0]}x{meta['canvas'][1]})", fill=(120, 210, 255, 255), font=font)
            cy += sec_hdr_h
            for i, im in enumerate(frs):
                r = i // cols
                c = i % cols
                x0 = pad + c * cw
                y0 = cy + r * ch
                draw.rectangle([x0, y0, x0 + cw - 3, y0 + ch - 3], fill=(40, 44, 54, 255), outline=(60, 66, 80, 255))
                draw.text((x0 + 4, y0 + 3), f"{i:02d}", fill=(255, 225, 120, 255), font=font)
                bb = im.getbbox()
                if bb:
                    cim = im.crop(bb)
                    out.alpha_composite(cim, (x0 + (cw - cim.width) // 2, y0 + 18 + (max_h - cim.height) // 2))
            rows_used = (len(frs) + cols - 1) // cols
            cy += rows_used * ch

        out_path = os.path.join(OUT_DIR, "terrain_objects_animated_grid.png")
        out.convert("RGB").save(out_path, optimize=True)
        print(f"Generated {out_path}")


def assemble_tmp_preview(tdir, meta):
    """Assemble a TMP tile set's (bx, by) isometric tiles into a single cropped RGBA image."""
    bx, by = meta.get("grid", [1, 1])
    cx, cy = meta.get("tile_size", [48, 24])
    tiles = meta.get("tiles", [])
    placements = []
    for t in tiles:
        if t.get("empty"):
            continue
        idx = t["i"]
        tp = os.path.join(tdir, f"tile_{idx:03d}.png")
        if not os.path.exists(tp):
            continue
        gx = idx % bx
        gy = idx // bx
        ox, oy = t.get("origin", [0, 0])
        h = t.get("height", 0)
        dx = (gx - gy) * (cx // 2) - ox
        dy = (gx + gy) * (cy // 2) - h * (cy // 2) - oy
        im = Image.open(tp).convert("RGBA")
        placements.append((dx, dy, im))

    if not placements:
        return None
    min_x = min(dx for dx, _, _ in placements)
    min_y = min(dy for _, dy, _ in placements)
    max_x = max(dx + im.width for dx, _, im in placements)
    max_y = max(dy + im.height for _, _, im in placements)
    canvas = Image.new("RGBA", (max(1, max_x - min_x), max(1, max_y - min_y)), (0, 0, 0, 0))
    for dx, dy, im in placements:
        canvas.alpha_composite(im, (dx - min_x, dy - min_y))
    return canvas


def classify_tile(name):
    u = name.upper()
    if any(u.startswith(p) for p in ("BLAT", "CLAT", "CYLAT", "DLAT", "GLAT", "PLAT", "RLAT", "SLAT", "CLEAR", "SNOW", "GREEN", "DES", "ROUGH", "SWAMP", "SANDY", "RUFF", "ROCK")):
        return "ground_and_lat"
    if any(u.startswith(p) for p in ("CLIFF", "CCLIFF", "DCLIFF", "WCLIFF", "CLIF", "SLOPE", "CSLOPE", "DRSLPE", "PRSLPE", "TSLOPE", "WSLOPE", "RAMP", "RMPFX", "WCAVE")):
        return "cliffs_slopes_ramps"
    if any(u.startswith(p) for p in ("WATER", "SHORE", "ISHORE", "ICE", "FLOW", "W-A-", "W-B-", "W-C-", "W-D-")):
        return "water_shore_ice"
    if any(u.startswith(p) for p in ("DROAD", "PROAD", "PAVE", "PVCLR", "P_END", "OVRPS", "TOVRPS", "TUNNEL", "TUNNET", "TUNNEX", "DTUNN")):
        return "roads_pavement_tunnels"
    return "special_and_misc"


def render_tile_grid(items, title, out_path, max_thumb=(180, 120), cols=8):
    if not items:
        return
    font = get_font(11)
    font_hdr = get_font(15)

    # Compute uniform cell size capped at max_thumb
    thumbs = []
    for label, im, meta in items:
        scale = min(1.0, max_thumb[0] / im.width, max_thumb[1] / im.height)
        if scale < 1.0:
            tw = max(1, int(im.width * scale))
            th = max(1, int(im.height * scale))
            tim = im.resize((tw, th), Image.Resampling.BILINEAR)
        else:
            tim = im
        thumbs.append((label, tim, meta))

    cell_w = max(max(t.width for _, t, _ in thumbs) + 12, 160)
    cell_h = max(t.height for _, t, _ in thumbs) + 28
    rows = (len(thumbs) + cols - 1) // cols
    header_h = 36
    pad = 8

    out = Image.new("RGBA", (pad * 2 + cols * cell_w, pad * 2 + header_h + rows * cell_h), (26, 29, 36, 255))
    draw = ImageDraw.Draw(out)
    draw.rectangle([0, 0, out.width, header_h], fill=(38, 42, 52, 255))
    draw.text((pad, 9), title, fill=(235, 240, 250, 255), font=font_hdr)

    for idx, (label, tim, meta) in enumerate(thumbs):
        r = idx // cols
        c = idx % cols
        x0 = pad + c * cell_w
        y0 = pad + header_h + r * cell_h
        draw.rectangle([x0, y0, x0 + cell_w - 3, y0 + cell_h - 3], fill=(40, 44, 54, 255), outline=(60, 66, 80, 255))
        bx, by = meta.get("grid", [1, 1])
        draw.text((x0 + 4, y0 + 3), f"{label} [{bx}x{by}]", fill=(255, 225, 120, 255), font=font)
        ox = x0 + (cell_w - tim.width) // 2
        oy = y0 + 20 + (cell_h - 24 - tim.height) // 2
        out.alpha_composite(tim, (ox, oy))

    out.convert("RGB").save(out_path, optimize=True)
    print(f"Generated {out_path} ({len(thumbs)} items)")


def build_terrain_tiles_grids():
    buckets = {}
    for entry in sorted(os.listdir(TERRAIN_TILE_DIR)):
        epath = os.path.join(TERRAIN_TILE_DIR, entry)
        if not os.path.isdir(epath):
            continue
        for sub in sorted(os.listdir(epath)):
            sdir = os.path.join(epath, sub)
            mpath = os.path.join(sdir, "meta.json")
            if not os.path.exists(mpath):
                continue
            with open(mpath, "r") as f:
                meta = json.load(f)
            if meta.get("kind") != "TMP":
                continue
            th = meta.get("theater")
            if th not in ("TEM", "SNO"):
                continue
            im = assemble_tmp_preview(sdir, meta)
            if im is None:
                continue
            cat = classify_tile(entry)
            buckets.setdefault((th, cat), []).append((sub, im, meta))

    # Render each (theater, category), paginating if > 200 items so images stay crisp & fast to open
    for (th, cat), items in sorted(buckets.items()):
        page_size = 200
        pages = [items[i : i + page_size] for i in range(0, len(items), page_size)]
        for pi, chunk in enumerate(pages, 1):
            suffix = f"_p{pi}" if len(pages) > 1 else ""
            fname = f"terrain_tiles_{th}_{cat}{suffix}_grid.png"
            title = f"Terrain Tiles ({th}) — {cat.replace('_', ' ').title()} ({len(chunk)} of {len(items)}, page {pi}/{len(pages)})"
            render_tile_grid(chunk, title, os.path.join(OUT_DIR, fname))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    build_terrain_objects_grids()
    build_terrain_tiles_grids()


if __name__ == "__main__":
    main()

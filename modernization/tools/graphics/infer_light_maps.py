"""Infer AO, Specular, Height, and Emissive light maps for infantry, terrain, and buildings (non-destructive)."""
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
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\graphics'))
from infer_normals import box_blur_2d, get_font
from make_infantry_grids import parse_art_sequences, build_frame_labels
from make_terrain_grids import assemble_tmp_preview, composite_shp_frame, classify_tile
from make_buildings_grids import load_shp_frames

ROOT = r"c:\Westwood\SUN"
GFX = os.path.join(ROOT, "modernization", "graphics")
OUT_BASE = os.path.join(ROOT, "modernization", "exports", "light_maps")


def lanczos_prepass(rgba_img, factor=2):
    """Upscale RGBA sprite/tile via Lanczos before light-map inference for smooth anti-aliased maps."""
    if factor <= 1:
        return rgba_img
    w, h = rgba_img.size
    up = rgba_img.resize((w * factor, h * factor), Image.Resampling.LANCZOS)
    arr = np.asarray(up, dtype=np.uint8).copy()
    # Clean alpha edge so interior mask stays crisp without haloing
    arr[..., 3] = np.where(arr[..., 3] > 96, 255, 0).astype(np.uint8)
    return Image.fromarray(arr, "RGBA")


def infer_all_maps(rgba_img, upright_bias=0.0, house_mask=None, pal_emissive=None, voxel_mode=False, lanczos_factor=2):
    """
    Compute (ao_img, spec_img, height_img, emissive_img) from an RGBA sprite/tile.
    - Default (infantry/terrain/buildings): saturated energy/glow + hot-white core near glow.
    - voxel_mode=True: palette 240..254 + local-contrast DoG hotspots (white/pale headlights,
      cockpits, lamps) + house-mask exclusion.
    """
    rgba_img = lanczos_prepass(rgba_img, lanczos_factor)
    arr = np.asarray(rgba_img, dtype=np.float32)
    h, w, _ = arr.shape
    mask = arr[..., 3] > 16.0

    if h < 3 or w < 3 or not np.any(mask):
        z = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        return z, z, z, z

    r, g, b = arr[..., 0] / 255.0, arr[..., 1] / 255.0, arr[..., 2] / 255.0
    lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
    max_c = np.maximum(np.maximum(r, g), b)
    min_c = np.minimum(np.minimum(r, g), b)
    sat = np.where(max_c > 1e-4, (max_c - min_c) / (max_c + 1e-4), 0.0)

    # 1. Silhouette dome
    m_f = mask.astype(np.float32)
    dome = m_f.copy()
    for _ in range(4):
        dome = box_blur_2d(dome, 1) * m_f
    max_d = float(dome.max())
    if max_d > 1e-5:
        dome = np.sqrt(np.clip(dome / max_d, 0.0, 1.0))

    mean_lum = float(lum[mask].mean())
    lum_filled = np.where(mask, lum, mean_lum)
    lum_smooth = box_blur_2d(lum_filled, 1)

    # 2. Height (with optional upright Y bias: top of sprite = higher elevation)
    height = 0.50 * dome + 0.50 * lum_smooth
    if upright_bias > 0.0:
        y_ramp = np.linspace(1.0, 0.0, h, dtype=np.float32)[:, None]
        height = (1.0 - upright_bias) * height + upright_bias * y_ramp
    height = np.clip(height, 0.0, 1.0)

    # 3. Ambient Occlusion (cavity darkening where local height < neighborhood average)
    h_wide = box_blur_2d(np.where(mask, height, float(height[mask].mean())), 3)
    cavity = np.clip((h_wide - height) * 3.8, 0.0, 0.75)
    # Darken very dark crevices slightly too
    dark_crevice = np.clip((0.22 - lum) * 1.4, 0.0, 0.35)
    ao = np.clip(1.0 - np.maximum(cavity, dark_crevice * 0.6), 0.15, 1.0)

    # 4. Specular / Gloss (bright highlights + local sharpness + cool metallic/water/crystal tones)
    l_wide = box_blur_2d(lum_filled, 2)
    local_pop = np.clip((lum - l_wide) * 2.5, 0.0, 0.6)
    cool_tint = np.clip((b - r) * 0.6 + 0.25, 0.0, 0.5)
    spec = np.clip(0.15 + 0.55 * (lum ** 1.4) + 0.65 * local_pop + 0.20 * cool_tint * (1.0 - sat * 0.5), 0.0, 1.0)
    # Suppress specular in very dark areas
    spec *= np.clip(lum * 3.0, 0.0, 1.0)

    if voxel_mode:
        # Voxel-specific logical emissive: local-contrast DoG hotspot + palette 240..254 + house exclusion
        lum_bg = box_blur_2d(lum_filled, 5)
        dog = np.clip(lum - lum_bg, 0.0, 1.0)
        white_lamp = np.clip((lum - 0.62) * 3.0, 0.0, 1.0) * np.clip((dog - 0.14) * 4.5, 0.0, 1.0)
        sat_glow = np.clip((max_c - 0.64) * 2.8, 0.0, 1.0) * np.clip((sat - 0.38) * 2.4, 0.0, 1.0)
        if house_mask is not None:
            hm = np.asarray(house_mask, dtype=np.float32) > 0.0
            sat_glow = np.where(hm, 0.0, sat_glow)
        em_strength = np.clip(np.maximum(white_lamp, sat_glow), 0.0, 1.0)
        if pal_emissive is not None:
            em_strength = np.where(pal_emissive, 1.0, em_strength)
        em_strength = np.where(em_strength > 0.18, em_strength, 0.0)
    else:
        # Original sprite/terrain/building emissive method
        glow_score = np.clip((max_c - 0.62) * 2.6, 0.0, 1.0) * np.clip((sat - 0.28) * 2.2, 0.0, 1.0)
        hot_core = np.clip((lum - 0.88) * 6.0, 0.0, 1.0) * (box_blur_2d(glow_score, 2) > 0.08)
        em_strength = np.clip(np.maximum(glow_score, hot_core), 0.0, 1.0)

    def to_gray_rgba(val):
        u8 = np.where(mask, np.clip(val * 255.0, 0, 255), 0).astype(np.uint8)
        a8 = np.where(mask, 255, 0).astype(np.uint8)
        return Image.fromarray(np.stack([u8, u8, u8, a8], axis=-1), "RGBA")

    em_rgb = np.zeros((h, w, 4), dtype=np.uint8)
    em_rgb[..., 0] = np.where(mask, np.clip(arr[..., 0] * em_strength, 0, 255), 0).astype(np.uint8)
    em_rgb[..., 1] = np.where(mask, np.clip(arr[..., 1] * em_strength, 0, 255), 0).astype(np.uint8)
    em_rgb[..., 2] = np.where(mask, np.clip(arr[..., 2] * em_strength, 0, 255), 0).astype(np.uint8)
    em_rgb[..., 3] = np.where(mask, 255, 0).astype(np.uint8)

    return to_gray_rgba(ao), to_gray_rgba(spec), to_gray_rgba(height), Image.fromarray(em_rgb, "RGBA")


def save_5col_demo(rows_data, title, out_path, scale=2, thumb_max=(140, 120)):
    """Render 5-column comparison: Albedo | AO | Specular | Height | Emissive."""
    font = get_font(12)
    font_hdr = get_font(15)
    cw, ch = thumb_max[0] + 12, thumb_max[1] + 12
    lbl_w = 180
    hdr_h = 54
    pad = 10
    out = Image.new("RGBA", (pad * 2 + lbl_w + 5 * cw, pad * 2 + hdr_h + len(rows_data) * ch), (20, 22, 28, 255))
    draw = ImageDraw.Draw(out)
    draw.rectangle([0, 0, out.width, hdr_h], fill=(32, 36, 46, 255))
    draw.text((pad, 8), title, fill=(235, 240, 250, 255), font=font_hdr)
    for ci, cname in enumerate(("Albedo", "Ambient Occlusion", "Specular", "Height", "Emissive")):
        draw.text((pad + lbl_w + ci * cw + 8, 32), cname, fill=(255, 225, 120, 255), font=font)

    for ri, (name, alb, ao, sp, ht, em) in enumerate(rows_data):
        y0 = pad + hdr_h + ri * ch
        bg = (30, 33, 42, 255) if ri % 2 == 0 else (36, 40, 50, 255)
        draw.rectangle([pad, y0, out.width - pad, y0 + ch - 2], fill=bg, outline=(52, 58, 72, 255))
        draw.text((pad + 6, y0 + ch // 2 - 7), name, fill=(120, 210, 255, 255), font=font)
        base_sc = min(float(scale), thumb_max[0] / max(1, alb.width), thumb_max[1] / max(1, alb.height))
        tw, th = max(1, int(alb.width * base_sc)), max(1, int(alb.height * base_sc))
        for ci, im in enumerate((alb, ao, sp, ht, em)):
            sim = im.resize((tw, th), Image.Resampling.LANCZOS)
            out.alpha_composite(sim, (pad + lbl_w + ci * cw + (cw - tw) // 2, y0 + (ch - th) // 2))

    out.convert("RGB").save(out_path, optimize=True)
    print(f"Generated {out_path}")


def render_map_grid(items, title, out_path, cols=8, cell_size=(185, 160), bg_fill=(26, 29, 36, 255)):
    font = get_font(11)
    font_hdr = get_font(15)
    cw, ch = cell_size
    rows = (len(items) + cols - 1) // cols
    out = Image.new("RGBA", (16 + cols * cw, 52 + rows * ch), (20, 22, 28, 255))
    draw = ImageDraw.Draw(out)
    draw.rectangle([0, 0, out.width, 36], fill=(32, 36, 46, 255))
    draw.text((8, 9), title, fill=(235, 240, 250, 255), font=font_hdr)
    for idx, (lbl, im) in enumerate(items):
        r, c = idx // cols, idx % cols
        x0, y0 = 8 + c * cw, 44 + r * ch
        draw.rectangle([x0, y0, x0 + cw - 3, y0 + ch - 3], fill=bg_fill, outline=(56, 62, 76, 255))
        draw.rectangle([x0 + 1, y0 + 1, x0 + cw - 4, y0 + 18], fill=(28, 32, 42, 255))
        draw.text((x0 + 4, y0 + 4), lbl, fill=(255, 225, 120, 255), font=font)
        sc = min(1.0, (cw - 12) / max(1, im.width), (ch - 26) / max(1, im.height))
        tim = im.resize((max(1, int(im.width * sc)), max(1, int(im.height * sc))), Image.Resampling.LANCZOS) if sc < 1.0 else im
        out.alpha_composite(tim, (x0 + (cw - tim.width) // 2, y0 + 20 + (ch - 24 - tim.height) // 2))
    out.convert("RGB").save(out_path, optimize=True)
    print(f"Generated {out_path}")


def process_infantry():
    out_dir = os.path.join(OUT_BASE, "infantry")
    os.makedirs(out_dir, exist_ok=True)
    inf_dir = os.path.join(GFX, "infantry")
    demo_rows = []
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
        # Pick frame 0 (Ready N) and if FireUp exists (around 164), pick that too for E1-like units so emissive muzzle flash shows
        bf = meta["frames"][0]
        if not bf.get("empty"):
            bp = os.path.join(sdir, "frame_0000.png")
            if os.path.exists(bp):
                canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
                canvas.alpha_composite(Image.open(bp).convert("RGBA"), (bf["x"], bf["y"]))
                hmask = None
                mp = bp[:-4] + "_mask.png"
                if os.path.exists(mp):
                    hm_c = Image.new("L", (W, H), 0)
                    hm_c.paste(Image.open(mp).convert("L"), (bf["x"], bf["y"]))
                    hmask = hm_c
                ao, sp, ht, em = infer_all_maps(canvas, upright_bias=0.25, house_mask=hmask)
                demo_rows.append((unit, canvas, ao, sp, ht, em))
    save_5col_demo(demo_rows, "Infantry Light Maps — Albedo | AO | Specular | Height | Emissive (21 units)", os.path.join(out_dir, "infantry_lightmaps_demo.png"))


def process_terrain():
    out_dir = os.path.join(OUT_BASE, "terrain")
    os.makedirs(out_dir, exist_ok=True)
    tobj_dir = os.path.join(GFX, "terrain_objects")
    for th in ("TEM", "SNO"):
        rows = []
        for name in sorted(os.listdir(tobj_dir)):
            sdir = os.path.join(tobj_dir, name, f"{name}.{th}")
            mpath = os.path.join(sdir, "meta.json")
            if not os.path.exists(mpath):
                continue
            meta = json.load(open(mpath))
            im = composite_shp_frame(sdir, meta, 0, with_next_shadow=False)
            bb = im.getbbox()
            if bb:
                im = im.crop(bb)
            ao, sp, ht, em = infer_all_maps(im, upright_bias=0.20)
            rows.append((f"{name}.{th}", im, ao, sp, ht, em))
        if rows:
            save_5col_demo(rows, f"Terrain Objects ({th}) Light Maps — Albedo | AO | Specular | Height | Emissive", os.path.join(out_dir, f"terrain_objects_{th}_lightmaps_demo.png"), scale=1)

    # Terrain tiles: generate AO, Specular, Emissive grids for TEM & SNO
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
            ao, sp, ht, em = infer_all_maps(im, upright_bias=0.0)
            cat = classify_tile(entry)
            bx, by = meta.get("grid", [1, 1])
            lbl = f"{sub} [{bx}x{by}]"
            buckets.setdefault((th, cat), []).append((lbl, ao, sp, ht, em))

    for (th, cat), items in sorted(buckets.items()):
        pages = [items[i : i + 200] for i in range(0, len(items), 200)]
        for pi, chunk in enumerate(pages, 1):
            sfx = f"_p{pi}" if len(pages) > 1 else ""
            for m_idx, m_name in ((1, "ao"), (2, "spec"), (4, "emissive")):
                m_items = [(it[0], it[m_idx]) for it in chunk]
                render_map_grid(
                    m_items,
                    f"Terrain Tiles ({th}) {cat} — {m_name.upper()} ({len(chunk)}/{len(items)}, p{pi}/{len(pages)})",
                    os.path.join(out_dir, f"terrain_tiles_{th}_{cat}{sfx}_{m_name}_grid.png"),
                    cell_size=(190, 148),
                    bg_fill=(12, 14, 18, 255) if m_name == "emissive" else (26, 29, 36, 255),
                )


def process_buildings():
    out_dir = os.path.join(OUT_BASE, "buildings")
    os.makedirs(out_dir, exist_ok=True)
    bld_dir = os.path.join(GFX, "buildings")
    assets = []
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
                ao, sp, ht, em = infer_all_maps(first_im, upright_bias=0.25)
                csz = meta["canvas"]
                assets.append((f"{sub} ({csz[0]}x{csz[1]})", ao, sp, ht, em))

    pages = [assets[i : i + 168] for i in range(0, len(assets), 168)]
    for pi, chunk in enumerate(pages, 1):
        for m_idx, m_name in ((1, "ao"), (2, "spec"), (3, "height"), (4, "emissive")):
            m_items = [(it[0], it[m_idx]) for it in chunk]
            render_map_grid(
                m_items,
                f"Buildings Overview {m_name.upper()} — Page {pi}/{len(pages)} ({len(chunk)}/{len(assets)} SHPs)",
                os.path.join(out_dir, f"buildings_overview_p{pi}_{m_name}_grid.png"),
                cell_size=(185, 164),
                bg_fill=(12, 14, 18, 255) if m_name == "emissive" else (26, 29, 36, 255),
            )


def main():
    os.makedirs(OUT_BASE, exist_ok=True)
    process_infantry()
    process_terrain()
    process_buildings()


if __name__ == "__main__":
    main()

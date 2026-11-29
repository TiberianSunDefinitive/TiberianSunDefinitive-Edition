"""Infer tangent-space normal maps for all infantry, terrain, and building reference grids (non-destructive)."""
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
from gcommon import read_shp, pal_from_bytes, shp_frame_rgba_mask

ROOT = r"c:\Westwood\SUN"
GFX = os.path.join(ROOT, "modernization", "graphics")
OUT_BASE = os.path.join(ROOT, "modernization", "exports", "normal_maps")
PAL_PATH = os.path.join(GFX, "palettes", "UNITTEM.PAL")


def get_font(size=11):
    try:
        return ImageFont.truetype("consola.ttf", size)
    except Exception:
        return ImageFont.load_default()


def box_blur_2d(arr, passes=1):
    """Fast pure-numpy 3x3 box blur with edge clamping."""
    out = arr
    for _ in range(passes):
        p = np.pad(out, 1, mode="edge")
        out = (
            p[:-2, :-2] + p[:-2, 1:-1] + p[:-2, 2:]
            + p[1:-1, :-2] + p[1:-1, 1:-1] + p[1:-1, 2:]
            + p[2:, :-2] + p[2:, 1:-1] + p[2:, 2:]
        ) * (1.0 / 9.0)
    return out


def infer_normal_rgba(rgba_img, strength=3.2, dome_weight=0.55, lum_weight=0.45):
    """
    Infer an OpenGL tangent-space normal map (+X right, +Y up, +Z out) from an RGBA sprite.
    Combines silhouette inflation dome + edge-safe perceptual luminance gradients.
    Returns an RGBA Image with neutral (128,128,255,0) outside the sprite silhouette.
    """
    arr = np.asarray(rgba_img, dtype=np.float32)
    h, w, _ = arr.shape
    if h < 3 or w < 3:
        out = np.zeros((h, w, 4), dtype=np.uint8)
        out[..., 0] = 128
        out[..., 1] = 128
        out[..., 2] = 255
        out[..., 3] = arr[..., 3].astype(np.uint8)
        return Image.fromarray(out, "RGBA")

    alpha = arr[..., 3]
    mask = alpha > 16.0
    if not np.any(mask):
        out = np.zeros((h, w, 4), dtype=np.uint8)
        out[..., 0] = 128
        out[..., 1] = 128
        out[..., 2] = 255
        return Image.fromarray(out, "RGBA")

    # 1. Silhouette inflation dome (smooth inward ramp from alpha boundary)
    m_f = mask.astype(np.float32)
    # Zero outside so dome curves down cleanly to silhouette edge
    dome = m_f.copy()
    for _ in range(4):
        dome = box_blur_2d(dome, 1) * m_f
    max_d = float(dome.max())
    if max_d > 1e-5:
        dome = np.sqrt(np.clip(dome / max_d, 0.0, 1.0))

    # 2. Perceptual luminance with exterior filled to interior mean (prevents dark outline spikes)
    lum = (0.2126 * arr[..., 0] + 0.7152 * arr[..., 1] + 0.0722 * arr[..., 2]) / 255.0
    mean_lum = float(lum[mask].mean())
    lum_filled = np.where(mask, lum, mean_lum)
    lum_smooth = box_blur_2d(lum_filled, 1)

    # 3. Combined height field
    height = dome_weight * dome + lum_weight * lum_smooth

    # 4. Sobel gradients
    p = np.pad(height, 1, mode="edge")
    dx = (p[:-2, 2:] + 2.0 * p[1:-1, 2:] + p[2:, 2:]) - (p[:-2, :-2] + 2.0 * p[1:-1, :-2] + p[2:, :-2])
    dy = (p[2:, :-2] + 2.0 * p[2:, 1:-1] + p[2:, 2:]) - (p[:-2, :-2] + 2.0 * p[:-2, 1:-1] + p[:-2, 2:])
    dx *= 0.125 * strength
    dy *= 0.125 * strength

    # OpenGL tangent-space: nx = -dx, ny = +dy (since image y goes down), nz = 1
    nx = -dx
    ny = dy
    nz = np.ones_like(nx)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    nx *= inv_len
    ny *= inv_len
    nz *= inv_len

    # Neutral normal outside silhouette
    nx = np.where(mask, nx, 0.0)
    ny = np.where(mask, ny, 0.0)
    nz = np.where(mask, nz, 1.0)

    out = np.zeros((h, w, 4), dtype=np.uint8)
    out[..., 0] = np.clip((nx * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    out[..., 1] = np.clip((ny * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    out[..., 2] = np.clip((nz * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    out[..., 3] = np.where(mask, 255, 0).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def relight_preview(albedo_rgba, normal_rgba, light_dir=(-0.55, 0.65, 0.52)):
    """Simple Lambertian + ambient preview to verify inferred normals."""
    a = np.asarray(albedo_rgba, dtype=np.float32)
    n = (np.asarray(normal_rgba, dtype=np.float32)[..., :3] / 255.0) * 2.0 - 1.0
    l = np.array(light_dir, dtype=np.float32)
    l /= np.linalg.norm(l)
    ndotl = np.clip(n[..., 0] * l[0] + n[..., 1] * l[1] + n[..., 2] * l[2], 0.0, 1.0)
    lit = a[..., :3] * (0.28 + 0.95 * ndotl[..., None])
    out = np.zeros_like(a, dtype=np.uint8)
    out[..., :3] = np.clip(lit, 0, 255).astype(np.uint8)
    out[..., 3] = a[..., 3].astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def process_infantry():
    from make_infantry_grids import parse_art_sequences, build_frame_labels, SEQ_COLORS
    out_dir = os.path.join(OUT_BASE, "infantry")
    os.makedirs(out_dir, exist_ok=True)
    inf_dir = os.path.join(GFX, "infantry")
    unit_seq, sequences = parse_art_sequences(os.path.join(ROOT, "art.ini"))
    font = get_font(11)
    font_hdr = get_font(15)

    units = sorted(os.listdir(inf_dir))
    overview_rows = []
    for unit in units:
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
        total = meta["frame_count"]
        half = total // 2 if meta.get("shadow_second_half") else total
        sname = unit_seq.get(unit.upper()) or "E1Sequence"
        sdict = sequences.get(sname)
        flabels = build_frame_labels(sdict, half) if sdict else {}

        cols = 16
        scale = 2
        rows = (half + cols - 1) // cols
        cw, ch = W * scale + 8, H * scale + 24
        header_h, pad = 36, 8
        out = Image.new("RGBA", (pad * 2 + cols * cw, pad * 2 + header_h + rows * ch), (20, 22, 34, 255))
        draw = ImageDraw.Draw(out)
        draw.rectangle([0, 0, out.width, header_h], fill=(32, 36, 52, 255))
        draw.text((pad, 9), f"{unit} — Inferred Normal Map ({half} frames, {W}x{H}, {scale}x)", fill=(235, 240, 250, 255), font=font_hdr)

        first_norm = None
        for idx in range(half):
            r, c = idx // cols, idx % cols
            x0, y0 = pad + c * cw, pad + header_h + r * ch
            draw.rectangle([x0, y0, x0 + cw - 2, y0 + ch - 2], fill=(128, 128, 255, 255), outline=(62, 68, 82, 255))
            draw.rectangle([x0 + 1, y0 + 1, x0 + cw - 3, y0 + 18], fill=(28, 32, 44, 255))

            tags = flabels.get(idx, [])
            primary, is_start = (tags[0] if tags else (None, False))
            lbl = f"{idx:03d} {primary}" if (primary and is_start) else f"{idx:03d}"
            draw.text((x0 + 4, y0 + 4), lbl, fill=(255, 230, 120, 255), font=font)

            bf = meta["frames"][idx]
            if not bf.get("empty"):
                bp = os.path.join(sdir, f"frame_{idx:04d}.png")
                if os.path.exists(bp):
                    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
                    canvas.alpha_composite(Image.open(bp).convert("RGBA"), (bf["x"], bf["y"]))
                    n_im = infer_normal_rgba(canvas, strength=3.5)
                    if idx == 0:
                        first_norm = (canvas, n_im)
                    if scale != 1:
                        n_im = n_im.resize((W * scale, H * scale), Image.Resampling.NEAREST)
                    out.alpha_composite(n_im, (x0 + 4, y0 + 20))

        out_path = os.path.join(out_dir, f"{unit}_normals_grid.png")
        out.convert("RGB").save(out_path, optimize=True)
        print(f"Generated {out_path}")
        if first_norm is not None:
            overview_rows.append((unit, first_norm[0], first_norm[1]))

    # Demo comparison sheet (Albedo | Inferred Normal | Relit Left | Relit Right)
    if overview_rows:
        cw, ch = 130, 130
        pad, hdr = 10, 36
        demo = Image.new("RGBA", (pad * 2 + 140 + 4 * cw, pad * 2 + hdr + len(overview_rows) * ch), (24, 27, 34, 255))
        draw = ImageDraw.Draw(demo)
        draw.rectangle([0, 0, demo.width, hdr], fill=(36, 40, 50, 255))
        draw.text((pad, 9), "Infantry Inferred Normal Maps — Albedo | Normal | Relit NW | Relit SE", fill=(235, 240, 250, 255), font=font_hdr)
        for ri, (unit, alb, nrm) in enumerate(overview_rows):
            y0 = pad + hdr + ri * ch
            draw.text((pad + 6, y0 + 52), unit, fill=(110, 210, 255, 255), font=font_hdr)
            r1 = relight_preview(alb, nrm, (-0.7, 0.5, 0.5))
            r2 = relight_preview(alb, nrm, (0.7, -0.3, 0.6))
            for ci, im in enumerate((alb, nrm, r1, r2)):
                sim = im.resize((im.width * 2, im.height * 2), Image.Resampling.NEAREST)
                demo.alpha_composite(sim, (pad + 140 + ci * cw + (cw - sim.width) // 2, y0 + (ch - sim.height) // 2))
        demo_path = os.path.join(out_dir, "infantry_normals_demo.png")
        demo.convert("RGB").save(demo_path, optimize=True)
        print(f"Generated {demo_path}")


def process_terrain():
    from make_terrain_grids import assemble_tmp_preview, composite_shp_frame, classify_tile
    out_dir = os.path.join(OUT_BASE, "terrain")
    os.makedirs(out_dir, exist_ok=True)
    font = get_font(11)
    font_hdr = get_font(15)

    # 1. Terrain objects (TEM & SNO)
    tobj_dir = os.path.join(GFX, "terrain_objects")
    for th in ("TEM", "SNO"):
        items = []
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
            nrm = infer_normal_rgba(im, strength=3.0)
            items.append((f"{name}.{th}", nrm))
        if items:
            cols = 8
            cw, ch = 160, 140
            rows = (len(items) + cols - 1) // cols
            out = Image.new("RGBA", (16 + cols * cw, 52 + rows * ch), (20, 22, 34, 255))
            draw = ImageDraw.Draw(out)
            draw.rectangle([0, 0, out.width, 36], fill=(32, 36, 52, 255))
            draw.text((8, 9), f"Terrain Objects ({th}) — Inferred Normal Maps ({len(items)} assets)", fill=(235, 240, 250, 255), font=font_hdr)
            for idx, (lbl, nrm) in enumerate(items):
                r, c = idx // cols, idx % cols
                x0, y0 = 8 + c * cw, 44 + r * ch
                draw.rectangle([x0, y0, x0 + cw - 3, y0 + ch - 3], fill=(128, 128, 255, 255), outline=(62, 68, 82, 255))
                draw.rectangle([x0 + 1, y0 + 1, x0 + cw - 4, y0 + 18], fill=(28, 32, 44, 255))
                draw.text((x0 + 4, y0 + 4), lbl, fill=(255, 225, 120, 255), font=font)
                sc = min(1.0, (cw - 10) / nrm.width, (ch - 26) / nrm.height)
                tim = nrm.resize((max(1, int(nrm.width * sc)), max(1, int(nrm.height * sc))), Image.Resampling.BILINEAR) if sc < 1.0 else nrm
                out.alpha_composite(tim, (x0 + (cw - tim.width) // 2, y0 + 20 + (ch - 24 - tim.height) // 2))
            p = os.path.join(out_dir, f"terrain_objects_{th}_normals_grid.png")
            out.convert("RGB").save(p, optimize=True)
            print(f"Generated {p}")

    # 2. Terrain tiles (TEM, SNO, unnamed)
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
            im = assemble_tmp_preview(sdir, meta)
            if im is None:
                continue
            th = meta.get("theater")
            if th in ("TEM", "SNO"):
                cat = classify_tile(entry)
                buckets.setdefault((th, cat), []).append((sub, infer_normal_rgba(im, strength=2.6, dome_weight=0.25, lum_weight=0.75), meta))
            else:
                buckets.setdefault(("UNNAMED", "tmp"), []).append((sub, infer_normal_rgba(im, strength=2.6, dome_weight=0.25, lum_weight=0.75), meta))

    for (th, cat), items in sorted(buckets.items()):
        page_size = 200
        pages = [items[i : i + page_size] for i in range(0, len(items), page_size)]
        for pi, chunk in enumerate(pages, 1):
            suffix = f"_p{pi}" if len(pages) > 1 else ""
            cols = 8
            cw, ch = 190, 148
            rows = (len(chunk) + cols - 1) // cols
            out = Image.new("RGBA", (16 + cols * cw, 52 + rows * ch), (20, 22, 34, 255))
            draw = ImageDraw.Draw(out)
            draw.rectangle([0, 0, out.width, 36], fill=(32, 36, 52, 255))
            draw.text((8, 9), f"Terrain Tiles ({th}) {cat} — Normals ({len(chunk)}/{len(items)}, p{pi}/{len(pages)})", fill=(235, 240, 250, 255), font=font_hdr)
            for idx, (lbl, nrm, meta) in enumerate(chunk):
                r, c = idx // cols, idx % cols
                x0, y0 = 8 + c * cw, 44 + r * ch
                draw.rectangle([x0, y0, x0 + cw - 3, y0 + ch - 3], fill=(128, 128, 255, 255), outline=(62, 68, 82, 255))
                draw.rectangle([x0 + 1, y0 + 1, x0 + cw - 4, y0 + 18], fill=(28, 32, 44, 255))
                bx, by = meta.get("grid", [1, 1])
                draw.text((x0 + 4, y0 + 4), f"{lbl} [{bx}x{by}]", fill=(255, 225, 120, 255), font=font)
                sc = min(1.0, (cw - 12) / nrm.width, (ch - 26) / nrm.height)
                tim = nrm.resize((max(1, int(nrm.width * sc)), max(1, int(nrm.height * sc))), Image.Resampling.BILINEAR) if sc < 1.0 else nrm
                out.alpha_composite(tim, (x0 + (cw - tim.width) // 2, y0 + 20 + (ch - 24 - tim.height) // 2))
            p = os.path.join(out_dir, f"terrain_tiles_{th}_{cat}{suffix}_normals_grid.png")
            out.convert("RGB").save(p, optimize=True)
            print(f"Generated {p}")


def process_buildings_overview():
    from make_buildings_grids import load_shp_frames
    out_dir = os.path.join(OUT_BASE, "buildings")
    os.makedirs(out_dir, exist_ok=True)
    bld_dir = os.path.join(GFX, "buildings")
    font = get_font(11)
    font_hdr = get_font(15)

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
                assets.append((sub, infer_normal_rgba(first_im, strength=3.0, dome_weight=0.40, lum_weight=0.60), meta["canvas"]))

    pages = [assets[i : i + 168] for i in range(0, len(assets), 168)]
    for pi, chunk in enumerate(pages, 1):
        cols = 8
        cw, ch = 185, 164
        rows = (len(chunk) + cols - 1) // cols
        out = Image.new("RGBA", (16 + cols * cw, 52 + rows * ch), (20, 22, 34, 255))
        draw = ImageDraw.Draw(out)
        draw.rectangle([0, 0, out.width, 36], fill=(32, 36, 52, 255))
        draw.text((8, 9), f"Buildings Overview Normals — Page {pi}/{len(pages)} ({len(chunk)}/{len(assets)} SHPs)", fill=(235, 240, 250, 255), font=font_hdr)
        for idx, (sub, nrm, csz) in enumerate(chunk):
            r, c = idx // cols, idx % cols
            x0, y0 = 8 + c * cw, 44 + r * ch
            draw.rectangle([x0, y0, x0 + cw - 3, y0 + ch - 3], fill=(128, 128, 255, 255), outline=(62, 68, 82, 255))
            draw.rectangle([x0 + 1, y0 + 1, x0 + cw - 4, y0 + 18], fill=(28, 32, 44, 255))
            draw.text((x0 + 4, y0 + 4), f"{sub} ({csz[0]}x{csz[1]})", fill=(255, 225, 120, 255), font=font)
            sc = min(1.0, (cw - 12) / nrm.width, (ch - 26) / nrm.height)
            tim = nrm.resize((max(1, int(nrm.width * sc)), max(1, int(nrm.height * sc))), Image.Resampling.BILINEAR) if sc < 1.0 else nrm
            out.alpha_composite(tim, (x0 + (cw - tim.width) // 2, y0 + 20 + (ch - 24 - tim.height) // 2))
        p = os.path.join(out_dir, f"buildings_overview_p{pi}_normals_grid.png")
        out.convert("RGB").save(p, optimize=True)
        print(f"Generated {p}")


def main():
    os.makedirs(OUT_BASE, exist_ok=True)
    process_infantry()
    process_terrain()
    process_buildings_overview()


if __name__ == "__main__":
    main()

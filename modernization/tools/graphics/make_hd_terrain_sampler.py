"""Non-destructive 4x HD'ification sampler for TEM cliffs, slopes, and ramps."""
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
from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\graphics'))
from make_terrain_grids import assemble_tmp_preview
from infer_normals import box_blur_2d, infer_normal_rgba, relight_preview, get_font

ROOT = r"c:\Westwood\SUN"
TT_DIR = os.path.join(ROOT, "modernization", "graphics", "terrain_tiles")
OUT_DIR = os.path.join(ROOT, "modernization", "exports", "hd_samplers")

SAMPLER_TILES = [
    "CLIFF01",
    "CLIFF09",
    "CCLIFF01",
    "DCLIFF01",
    "RAMP01",
    "WCAVE01",
    "WCLIFF01",
    "SLOPE01",
]


def scale2x_rgba(img):
    """Vectorized EPX / Scale2x pixel-art upscaler (2x) preserving diagonals and alpha."""
    arr = np.asarray(img, dtype=np.uint8)
    h, w, c = arr.shape
    p = np.pad(arr, ((1, 1), (1, 1), (0, 0)), mode="edge")
    P = p[1:-1, 1:-1]
    A = p[:-2, 1:-1]   # N
    B = p[1:-1, 2:]    # E
    C = p[1:-1, :-2]   # W
    D = p[2:, 1:-1]    # S

    def eq(x, y):
        return np.all(x == y, axis=-1, keepdims=True)

    cond_base = (~eq(C, B)) & (~eq(A, D))
    p1 = np.where(cond_base & eq(C, A), A, P)
    p2 = np.where(cond_base & eq(A, B), B, P)
    p3 = np.where(cond_base & eq(C, D), C, P)
    p4 = np.where(cond_base & eq(D, B), D, P)

    out = np.zeros((h * 2, w * 2, c), dtype=np.uint8)
    out[0::2, 0::2] = p1
    out[0::2, 1::2] = p2
    out[1::2, 0::2] = p3
    out[1::2, 1::2] = p4
    return Image.fromarray(out, "RGBA")


def hd_lanczos_detail_4x(img_1x, seed=42):
    """
    4x HD-ification starting purely from 4x Lanczos (no Scale2x blocky artifacts):
      - Pure 4x Lanczos base with clean alpha
      - Multi-octave anisotropic rock/strata micro-detail (stronger on cliff/slope gradients, subtle on flat ground)
      - 4x Normal-guided directional relief + crevice AO
      - High-frequency detail sharpening
    """
    w, h = img_1x.size
    lanc4 = img_1x.resize((w * 4, h * 4), Image.Resampling.LANCZOS)
    l_arr = np.asarray(lanc4, dtype=np.float32)
    alpha = l_arr[..., 3]
    mask = alpha > 96.0
    base_rgb = l_arr[..., :3]

    # Perceptual luminance & local gradient magnitude (identifies cliff faces/rocks vs flat ground)
    lum = (0.2126 * base_rgb[..., 0] + 0.7152 * base_rgb[..., 1] + 0.0722 * base_rgb[..., 2]) / 255.0
    lum_b1 = box_blur_2d(lum, 1)
    lum_b3 = box_blur_2d(lum, 3)
    grad = np.abs(lum - lum_b3)
    detail_weight = np.clip(0.30 + grad * 4.5, 0.30, 1.0)

    # Multi-octave deterministic rock/strata texture
    rng = np.random.default_rng(seed)
    h4, w4 = base_rgb.shape[:2]
    n1 = rng.normal(0.0, 1.0, (h4, w4)).astype(np.float32)
    n2 = box_blur_2d(rng.normal(0.0, 1.0, (h4, w4)).astype(np.float32), 1)
    n3 = box_blur_2d(rng.normal(0.0, 1.0, (h4, w4)).astype(np.float32), 3)
    # Slight horizontal strata bias for sedimentary cliff look
    strata = np.mean(np.pad(n2, ((0, 0), (1, 1)), mode="edge")[:, :-2] + n2, axis=None) * 0.0 + (
        0.5 * n2 + 0.5 * np.roll(n2, 1, axis=1)
    )
    micro_tex = (0.38 * n1 + 0.37 * strata + 0.25 * n3) * 11.0 * detail_weight

    # Perturb height with micro_tex before inferring 4x normals so lighting catches the new detail!
    perturbed_rgb = np.clip(base_rgb + micro_tex[..., None] * 1.4, 0, 255)
    pert_rgba = Image.fromarray(
        np.concatenate([perturbed_rgb.astype(np.uint8), np.where(mask, 255, 0).astype(np.uint8)[..., None]], axis=-1),
        "RGBA",
    )
    nrm4 = infer_normal_rgba(pert_rgba, strength=2.6, dome_weight=0.10, lum_weight=0.90)
    n_vec = (np.asarray(nrm4, dtype=np.float32)[..., :3] / 255.0) * 2.0 - 1.0
    sun = np.array([-0.55, 0.65, 0.52], dtype=np.float32)
    sun /= np.linalg.norm(sun)
    ndotl = np.clip(n_vec[..., 0] * sun[0] + n_vec[..., 1] * sun[1] + n_vec[..., 2] * sun[2], 0.0, 1.0)
    light_mod = 0.87 + 0.26 * ndotl

    # Subtle high-freq crispness
    relief = (lum - lum_b1) * 75.0
    final_rgb = perturbed_rgb * light_mod[..., None] + relief[..., None]

    out = np.zeros((h4, w4, 4), dtype=np.uint8)
    out[..., :3] = np.where(mask[..., None], np.clip(final_rgb, 0, 255), 0).astype(np.uint8)
    out[..., 3] = np.where(mask, 255, 0).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def lanczos_crisp_4x(img_1x):
    w, h = img_1x.size
    up = img_1x.resize((w * 4, h * 4), Image.Resampling.LANCZOS)
    r, g, b, a = up.split()
    rgb = Image.merge("RGB", (r, g, b)).filter(ImageFilter.UnsharpMask(radius=1.8, percent=130, threshold=2))
    # Keep crisp alpha thresholded smoothly
    a = a.point(lambda v: 255 if v > 110 else 0)
    return Image.merge("RGBA", (*rgb.split(), a))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    samples_dir = os.path.join(OUT_DIR, "samples")
    os.makedirs(samples_dir, exist_ok=True)

    rows = []
    for name in SAMPLER_TILES:
        sdir = os.path.join(TT_DIR, name, f"{name}.TEM")
        mpath = os.path.join(sdir, "meta.json")
        if not os.path.exists(mpath):
            continue
        meta = json.load(open(mpath))
        im1 = assemble_tmp_preview(sdir, meta)
        if im1 is None:
            continue

        near4 = im1.resize((im1.width * 4, im1.height * 4), Image.Resampling.NEAREST)
        lanc_raw4 = im1.resize((im1.width * 4, im1.height * 4), Image.Resampling.LANCZOS)
        lanc4 = lanczos_crisp_4x(im1)
        hd4 = hd_lanczos_detail_4x(im1)

        hd4.save(os.path.join(samples_dir, f"{name}_TEM_4x_hd_lanczos_detail.png"))
        rows.append((name, im1.size, near4, lanc_raw4, lanc4, hd4))
        print(f"Processed {name}.TEM ({im1.width}x{im1.height} -> {hd4.width}x{hd4.height})")

    # Build side-by-side comparison sampler sheet
    font = get_font(12)
    font_hdr = get_font(16)
    col_titles = [
        "1. Nearest 4x (Raw Pixel)",
        "2. Lanczos 4x (Smooth Base)",
        "3. Lanczos + Unsharp 4x",
        "4. Lanczos + HD Detail & Normals 4x",
    ]
    thumb_max = (320, 220)
    cw, ch = thumb_max[0] + 16, thumb_max[1] + 16
    lbl_w = 160
    hdr_h = 56
    pad = 12

    out = Image.new("RGBA", (pad * 2 + lbl_w + 4 * cw, pad * 2 + hdr_h + len(rows) * ch), (20, 22, 28, 255))
    draw = ImageDraw.Draw(out)
    draw.rectangle([0, 0, out.width, hdr_h], fill=(32, 36, 46, 255))
    draw.text((pad, 8), "TEM Cliffs / Slopes / Ramps — 4x HD'ification Sampler (Non-Destructive)", fill=(235, 240, 250, 255), font=font_hdr)
    for ci, ct in enumerate(col_titles):
        draw.text((pad + lbl_w + ci * cw + 8, 34), ct, fill=(255, 225, 120, 255), font=font)

    for ri, (name, sz1, c1, c2, c3, c4) in enumerate(rows):
        y0 = pad + hdr_h + ri * ch
        bg = (30, 33, 42, 255) if ri % 2 == 0 else (36, 40, 50, 255)
        draw.rectangle([pad, y0, out.width - pad, y0 + ch - 3], fill=bg, outline=(56, 62, 76, 255))
        draw.text((pad + 8, y0 + ch // 2 - 14), f"{name}.TEM", fill=(120, 210, 255, 255), font=font_hdr)
        draw.text((pad + 8, y0 + ch // 2 + 8), f"{sz1[0]}x{sz1[1]} -> {c4.width}x{c4.height}", fill=(180, 188, 204, 255), font=font)

        for ci, im in enumerate((c1, c2, c3, c4)):
            sc = min(1.0, thumb_max[0] / im.width, thumb_max[1] / im.height)
            tim = im.resize((max(1, int(im.width * sc)), max(1, int(im.height * sc))), Image.Resampling.BILINEAR) if sc < 1.0 else im
            ox = pad + lbl_w + ci * cw + (cw - tim.width) // 2
            oy = y0 + (ch - tim.height) // 2
            out.alpha_composite(tim, (ox, oy))

    sampler_path = os.path.join(OUT_DIR, "tem_cliffs_slopes_ramps_hd_sampler.png")
    out.convert("RGB").save(sampler_path, optimize=True)
    print(f"Generated {sampler_path}")


if __name__ == "__main__":
    main()

"""Generate reference grids for all 21 infantry sprites in modernization/graphics/infantry."""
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

GRAPHICS_INF = (_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics\\infantry')
ART_INI = r"c:\Westwood\SUN\art.ini"
OUT_DIR = (_SUN_DEV.replace("/", "\\") + '\\modernization\\exports\\reference_grids\\infantry')

# Sequence color palette for top accent bars
SEQ_COLORS = {
    "Ready": (100, 200, 255),
    "Guard": (100, 200, 255),
    "Walk": (100, 230, 140),
    "Idle1": (200, 170, 255),
    "Idle2": (180, 140, 255),
    "Prone": (255, 200, 100),
    "Crawl": (255, 175, 80),
    "Die1": (255, 95, 95),
    "Die2": (235, 70, 110),
    "Die3": (210, 60, 120),
    "Die4": (210, 60, 120),
    "Die5": (210, 60, 120),
    "FireUp": (255, 235, 90),
    "FireProne": (255, 140, 60),
    "Down": (140, 210, 210),
    "Up": (140, 230, 230),
    "Fly": (120, 180, 255),
    "Hover": (150, 200, 255),
    "FireFly": (255, 220, 110),
    "Tumble": (255, 120, 180),
}


def parse_art_sequences(ini_path):
    """Parse [Unit] -> Sequence= and [*Sequence] -> {action: (start, cnt, jump, dir)} from art.ini."""
    unit_seq = {}
    sequences = {}
    cur = None
    with open(ini_path, "r", encoding="utf-8", errors="ignore") as f:
        for raw in f:
            line = raw.split(";")[0].strip()
            if not line:
                continue
            m = re.match(r"^\[(.+)\]$", line)
            if m:
                cur = m.group(1)
                continue
            if cur and "=" in line:
                k, v = [x.strip() for x in line.split("=", 1)]
                if cur.endswith("Sequence"):
                    parts = [p.strip() for p in v.split(",")]
                    if len(parts) >= 3 and parts[0].isdigit():
                        sequences.setdefault(cur, {})[k] = (
                            int(parts[0]),
                            int(parts[1]),
                            int(parts[2]),
                            parts[3] if len(parts) > 3 else "",
                        )
                elif k == "Sequence":
                    unit_seq[cur.upper()] = v
    return unit_seq, sequences


def build_frame_labels(seq_dict, body_count):
    """Map each frame index 0..body_count-1 to a list of sequence action names."""
    labels = {}
    # Order so more specific actions (e.g. Crawl vs Prone) or primary ones are clear
    for action, (start, cnt, jump, _) in seq_dict.items():
        if cnt <= 0:
            continue
        if jump == 0:
            # Non-directional sequence: cnt consecutive frames
            for k in range(cnt):
                idx = start + k
                if 0 <= idx < body_count:
                    labels.setdefault(idx, []).append((action, k == 0))
        else:
            # 8 facings * jump frames (cnt frames per facing)
            for fac in range(8):
                for k in range(cnt):
                    idx = start + fac * jump + k
                    if 0 <= idx < body_count:
                        labels.setdefault(idx, []).append((action, fac == 0 and k == 0))
    return labels


def composite_frame(shp_dir, meta, idx):
    """Return RGBA Image on full [W, H] canvas with shadow composited under body."""
    W, H = meta["canvas"]
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    frames = meta["frames"]
    total = meta["frame_count"]
    half = total // 2 if meta.get("shadow_second_half") else total

    # Shadow first
    sh_idx = idx + half
    if meta.get("shadow_second_half") and sh_idx < total:
        sf = frames[sh_idx]
        if not sf.get("empty"):
            sp = os.path.join(shp_dir, "shadow", f"frame_{sh_idx:04d}.png")
            if os.path.exists(sp):
                s_img = Image.open(sp).convert("RGBA")
                canvas.alpha_composite(s_img, (sf["x"], sf["y"]))

    # Body on top
    bf = frames[idx]
    if not bf.get("empty"):
        bp = os.path.join(shp_dir, f"frame_{idx:04d}.png")
        if os.path.exists(bp):
            b_img = Image.open(bp).convert("RGBA")
            canvas.alpha_composite(b_img, (bf["x"], bf["y"]))
    return canvas


def get_font(size=11):
    try:
        return ImageFont.truetype("consola.ttf", size)
    except Exception:
        return ImageFont.load_default()


def make_unit_grid(unit, shp_dir, meta, seq_name, seq_dict, out_path, cols=16, scale=2):
    W, H = meta["canvas"]
    total = meta["frame_count"]
    half = total // 2 if meta.get("shadow_second_half") else total
    rows = (half + cols - 1) // cols

    cw = W * scale + 8
    ch = H * scale + 24
    header_h = 36
    pad = 8

    img_w = pad * 2 + cols * cw
    img_h = pad * 2 + header_h + rows * ch
    out = Image.new("RGBA", (img_w, img_h), (26, 29, 36, 255))
    draw = ImageDraw.Draw(out)
    font = get_font(11)
    font_hdr = get_font(15)

    # Header
    draw.rectangle([0, 0, img_w, header_h], fill=(38, 42, 52, 255))
    hdr_txt = f"{unit}  ({meta['name']})   |   Canvas: {W}x{H}   |   Body frames: {half} (Total w/ shadows: {total})   |   Sequence: {seq_name or 'N/A'}   |   {scale}x"
    draw.text((pad, 9), hdr_txt, fill=(235, 240, 250, 255), font=font_hdr)

    frame_labels = build_frame_labels(seq_dict, half) if seq_dict else {}

    for idx in range(half):
        r = idx // cols
        c = idx % cols
        x0 = pad + c * cw
        y0 = pad + header_h + r * ch

        # Cell background & border
        draw.rectangle([x0, y0, x0 + cw - 2, y0 + ch - 2], fill=(42, 46, 56, 255), outline=(62, 68, 82, 255))

        # Sequence tag & accent bar
        tags = frame_labels.get(idx, [])
        # Prefer non-Guard/non-Prone if multiple
        primary = None
        is_start = False
        for act, st in tags:
            if act not in ("Guard",):
                primary = act
                is_start = st
                break
        if primary is None and tags:
            primary, is_start = tags[0]

        if primary:
            col = SEQ_COLORS.get(primary, (160, 160, 180))
            draw.rectangle([x0 + 1, y0 + 1, x0 + cw - 3, y0 + 3], fill=col + (255,))

        # Frame index & sequence label
        lbl = f"{idx:03d}"
        if primary and is_start:
            lbl = f"{idx:03d} {primary}"
            lbl_col = SEQ_COLORS.get(primary, (255, 230, 120))
        elif primary:
            lbl_col = (200, 205, 215)
        else:
            lbl_col = (140, 145, 160)

        draw.text((x0 + 4, y0 + 5), lbl, fill=lbl_col + (255,), font=font)

        # Center crosshair inside sprite area
        sx0 = x0 + 4
        sy0 = y0 + 20
        cx = sx0 + (W * scale) // 2
        cy = sy0 + (H * scale) // 2
        draw.line([cx - 4, cy, cx + 4, cy], fill=(70, 76, 92, 255), width=1)
        draw.line([cx, cy - 4, cx, cy + 4], fill=(70, 76, 92, 255), width=1)

        # Composite sprite
        comp = composite_frame(shp_dir, meta, idx)
        if scale != 1:
            comp = comp.resize((W * scale, H * scale), Image.Resampling.NEAREST)
        out.alpha_composite(comp, (sx0, sy0))

    out.convert("RGB").save(out_path, optimize=True)


def make_overview_grid(units_info, out_path, scale=2):
    """Master overview grid of all 21 infantry: 8 Ready facings + Walk + FireUp + Crawl + Die1."""
    # Columns: Label (220px) + 8 Ready facings + Walk(f0) + FireUp(f0) + Crawl(f0) + Die1(mid)
    cols = 12
    max_w = max(m["canvas"][0] for _, _, m, _, _ in units_info)
    max_h = max(m["canvas"][1] for _, _, m, _, _ in units_info)
    cw = max_w * scale + 6
    ch = max_h * scale + 10
    label_w = 240
    header_h = 56
    pad = 10

    img_w = pad * 2 + label_w + cols * cw
    img_h = pad * 2 + header_h + len(units_info) * ch
    out = Image.new("RGBA", (img_w, img_h), (24, 27, 34, 255))
    draw = ImageDraw.Draw(out)
    font = get_font(12)
    font_hdr = get_font(16)

    draw.rectangle([0, 0, img_w, header_h], fill=(36, 40, 50, 255))
    draw.text(
        (pad, 8),
        f"Tiberian Sun — All Infantry Sprites Reference Overview ({len(units_info)} units, {scale}x)",
        fill=(240, 244, 252, 255),
        font=font_hdr,
    )
    col_names = ["N", "NE", "E", "SE", "S", "SW", "W", "NW", "Walk", "FireUp", "Crawl", "Die1"]
    draw.text((pad, 34), "Unit / Sequence / Canvas / Frames", fill=(170, 180, 200, 255), font=font)
    for ci, cname in enumerate(col_names):
        cx = pad + label_w + ci * cw + 6
        draw.text((cx, 34), cname, fill=(255, 225, 120, 255), font=font)

    for ri, (unit, shp_dir, meta, seq_name, seq_dict) in enumerate(units_info):
        y0 = pad + header_h + ri * ch
        row_bg = (34, 38, 47, 255) if ri % 2 == 0 else (40, 44, 54, 255)
        draw.rectangle([pad, y0, img_w - pad, y0 + ch - 2], fill=row_bg, outline=(56, 62, 76, 255))

        W, H = meta["canvas"]
        total = meta["frame_count"]
        half = total // 2 if meta.get("shadow_second_half") else total

        draw.text((pad + 8, y0 + 14), unit, fill=(110, 210, 255, 255), font=font_hdr)
        draw.text((pad + 8, y0 + 36), f"{seq_name or 'Custom'} | {W}x{H}", fill=(190, 196, 210, 255), font=font)
        draw.text((pad + 8, y0 + 54), f"{half} body / {total} total", fill=(150, 156, 170, 255), font=font)

        # Pick indices
        indices = list(range(8))  # Ready N..NW
        for act in ("Walk", "FireUp", "Crawl", "Die1"):
            if seq_dict and act in seq_dict and seq_dict[act][1] > 0:
                st, cnt, jmp, _ = seq_dict[act]
                if act == "Die1":
                    indices.append(min(st + cnt // 2, half - 1))
                else:
                    # Pick SE facing (index 3) or N if non-directional
                    fac = 3 if jmp > 0 else 0
                    indices.append(min(st + fac * jmp, half - 1))
            else:
                indices.append(0)

        for ci, idx in enumerate(indices):
            x0 = pad + label_w + ci * cw
            comp = composite_frame(shp_dir, meta, idx)
            if scale != 1:
                comp = comp.resize((W * scale, H * scale), Image.Resampling.NEAREST)
            ox = x0 + (cw - W * scale) // 2
            oy = y0 + (ch - H * scale) // 2
            out.alpha_composite(comp, (ox, oy))

    out.convert("RGB").save(out_path, optimize=True)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    unit_seq, sequences = parse_art_sequences(ART_INI)
    # Fallback overrides for infantry SHPs whose INI section name differs
    seq_overrides = {
        "CHAMSPY": "E1Sequence",
        "CIV1": "E1Sequence",
        "CIV2": "E1Sequence",
        "CIV3": "E1Sequence",
        "CYC2": "CyborgSequence",
        "DOGGIE": "DoggieSequence",
        "E1": "E1Sequence",
        "E2": "E1Sequence",
        "E3": "E1Sequence",
        "ENGINEER": "E1Sequence",
        "GHOST": "E1Sequence",
        "JUMPJET": "JumpjetSequence",
        "MEDIC": "MedicSequence",
        "MHIJACK": "E1Sequence",
        "MUTANT": "E1Sequence",
        "MUTANT3": "E1Sequence",
        "MWMN": "E1Sequence",
        "SLAV": "E1Sequence",
        "TRATOS": "E1Sequence",
        "UMAGON": "E1Sequence",
    }

    units = sorted(os.listdir(GRAPHICS_INF))
    units_info = []
    for unit in units:
        u_dir = os.path.join(GRAPHICS_INF, unit)
        if not os.path.isdir(u_dir):
            continue
        shp_dirs = [d for d in os.listdir(u_dir) if os.path.isdir(os.path.join(u_dir, d))]
        if not shp_dirs:
            continue
        shp_dir = os.path.join(u_dir, shp_dirs[0])
        meta_path = os.path.join(shp_dir, "meta.json")
        if not os.path.exists(meta_path):
            continue
        with open(meta_path, "r") as f:
            meta = json.load(f)
        sname = unit_seq.get(unit.upper()) or seq_overrides.get(unit.upper())
        sdict = sequences.get(sname) if sname else None
        units_info.append((unit, shp_dir, meta, sname, sdict))

        out_file = os.path.join(OUT_DIR, f"{unit}_grid.png")
        make_unit_grid(unit, shp_dir, meta, sname, sdict, out_file, cols=16, scale=2)
        print(f"Generated {out_file}")

    ov_path = os.path.join(OUT_DIR, "infantry_overview_grid.png")
    make_overview_grid(units_info, ov_path, scale=2)
    print(f"Generated {ov_path}")


if __name__ == "__main__":
    main()

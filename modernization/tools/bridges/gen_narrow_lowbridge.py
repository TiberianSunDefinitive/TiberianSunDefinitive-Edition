"""Generate crisp 2-cell-wide (2-lane) low wooden bridge SHPs (NLOBRDG01..28, NLOBRDGE1..4).

Outputs 64 SHP files into C:\\Westwood\\SUN-dev\\game-src\\PCACHE\\ (TEM + SNO).
Frame layout per overlay matches Tiberian Sun low bridge conventions:
  NLOBRDG01..28: 6 frames (144x96 canvas)
    Frame 0: Lane 0 (OverlayData == 0)
    Frame 1: Lane 1 (OverlayData == 1)
    Frame 2..5: Empty (0x0)
  NLOBRDGE1..4:  2 frames (144x96 canvas)
    Frame 0: Combined 2-lane abutment preview for editor/tests (19, 21, 23, 25)
    Frame 1: Empty (0x0)

Isometric cell projection (matching OpenTS TacticalClass::Coord_To_Pixel):
  screen_dx = 24 * (cellX - cellY)
  screen_dy = 12 * (cellX + cellY) - z_px
"""

from __future__ import annotations

import argparse
import hashlib
import math
import os
import sys

_SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
_TOOLS_DIR = os.path.dirname(_SCRIPT_DIR)
if _TOOLS_DIR not in sys.path:
    sys.path.insert(0, _TOOLS_DIR)
_BATCH11 = os.path.join(_TOOLS_DIR, "batch11")
if _BATCH11 not in sys.path:
    sys.path.insert(0, _BATCH11)

try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = r"C:\Westwood\SUN-dev"

from tslib import load_pal, png, read_shp, write_shp

CANVAS_W = 144
CANVAS_H = 96
CENTER_X = CANVAS_W // 2  # 72
CENTER_Y = CANVAS_H // 2  # 48

# Safe static palette indices (excluding 0, animated/blue water, neon cyan/pink/green/tib)
SAFE_TEM_INDICES = (
    list(range(16, 95))       # warm/tan/brown wood ramps, golden-tan
    + list(range(99, 127))    # neutral stone/iron/charcoal (skip pure blinding white)
    + list(range(128, 160))   # weathered earth/stone/amber
    + list(range(176, 192))   # cool slate shadow
    + [224, 226, 227, 230, 231, 233, 234, 235, 236]  # moss/weathered dark olive
)

SAFE_SNO_INDICES = (
    list(range(18, 47))       # snow-gray -> charcoal
    + list(range(48, 64))     # cool ice/snow tint
    + list(range(96, 112))    # off-white warm stone/snow
    + list(range(112, 120))   # crisp frost highlights
    + list(range(144, 160))   # warm oak wood
    + list(range(176, 192))   # weathered driftwood
    + list(range(192, 224))   # warm light-to-dark brown wood & tar shadows
    + list(range(248, 255))   # deep dark timber crevices
)


def build_quantizer(pal: list[tuple[int, int, int]], safe_indices: list[int]):
    """Build deterministic RGB -> palette index mapper restricted to safe_indices."""
    entries = [(idx, pal[idx]) for idx in safe_indices]
    cache: dict[tuple[int, int, int], int] = {}

    def q(rgb: tuple[float, float, float]) -> int:
        r = max(0, min(255, int(round(rgb[0]))))
        g = max(0, min(255, int(round(rgb[1]))))
        b = max(0, min(255, int(round(rgb[2]))))
        key = (r >> 2, g >> 2, b >> 2)
        hit = cache.get(key)
        if hit is not None:
            return hit
        best_idx = entries[0][0]
        best_dist = 10**12
        for idx, (pr, pg, pb) in entries:
            dr = r - pr
            dg = g - pg
            db = b - pb
            # Slight luminance-weighted perceptual distance
            d = dr * dr * 3 + dg * dg * 4 + db * db * 2
            if d < best_dist:
                best_dist = d
                best_idx = idx
        cache[key] = best_idx
        return best_idx

    return q


def hnoise(ix: int, iy: int, seed: int) -> float:
    """Deterministic hash noise in [-1.0, +1.0]."""
    n = (ix * 374761393 + iy * 668265263 + seed * 2147483647) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    n ^= (n >> 16)
    return ((n & 0xFFFF) / 32767.5) - 1.0


def clamp01(v: float) -> float:
    return 0.0 if v < 0.0 else (1.0 if v > 1.0 else v)


def iso_project(cell_x: float, cell_y: float, z_px: float) -> tuple[float, float]:
    """Project fractional cell (cellX, cellY, z_px) into 144x96 canvas coords centered at (72,48)."""
    sx = CENTER_X + 24.0 * (cell_x - cell_y)
    sy = CENTER_Y + 12.0 * (cell_x + cell_y) - z_px
    return sx, sy


class ZCanvas:
    """2D canvas with floating-point painter depth + supersampled z-buffer per pixel."""

    def __init__(self, pal: list[tuple[int, int, int]], quantizer):
        self.pal = pal
        self.quantizer = quantizer
        self.rgb = [[None] * CANVAS_W for _ in range(CANVAS_H)]
        self.depth = [[-1e9] * CANVAS_W for _ in range(CANVAS_H)]

    def plot(self, px: int, py: int, z_order: float, color: tuple[float, float, float]):
        if 0 <= px < CANVAS_W and 0 <= py < CANVAS_H:
            if z_order >= self.depth[py][px]:
                self.depth[py][px] = z_order
                self.rgb[py][px] = color

    def draw_voxel_point(self, cx: float, cy: float, z_px: float,
                         color: tuple[float, float, float], bias: float = 0.0):
        sx, sy = iso_project(cx, cy, z_px)
        px = int(round(sx))
        py = int(round(sy))
        # Screen-back-to-front depth: larger (cx + cy) and larger z_px win.
        z_ord = (cx + cy) * 100.0 + z_px * 2.0 + bias
        self.plot(px, py, z_ord, color)

    def to_indexed_frame(self, flags: int = 3) -> dict:
        min_x, min_y = CANVAS_W, CANVAS_H
        max_x, max_y = -1, -1
        idx_grid = [[0] * CANVAS_W for _ in range(CANVAS_H)]
        for py in range(CANVAS_H):
            row = self.rgb[py]
            for px in range(CANVAS_W):
                c = row[px]
                if c is not None:
                    # Subtle deterministic 2x2 Bayer dither before palette quantization
                    bayer = (((px & 1) * 2 + (py & 1) * 3) - 1.5) * 2.5
                    v = self.quantizer((c[0] + bayer, c[1] + bayer, c[2] + bayer))
                    idx_grid[py][px] = v
                    if px < min_x:
                        min_x = px
                    if px > max_x:
                        max_x = px
                    if py < min_y:
                        min_y = py
                    if py > max_y:
                        max_y = py
        if max_x < min_x:
            return dict(x=0, y=0, w=0, h=0, flags=0, color=(0, 0, 0, 0), res=0, pix=bytearray())
        w = max_x - min_x + 1
        h = max_y - min_y + 1
        pix = bytearray(w * h)
        for yy in range(h):
            src = idx_grid[min_y + yy]
            base = yy * w
            for xx in range(w):
                pix[base + xx] = src[min_x + xx]
        return dict(x=min_x, y=min_y, w=w, h=h, flags=flags, color=(0, 0, 0, 0), res=0, pix=pix)


def empty_frame() -> dict:
    return dict(x=0, y=0, w=0, h=0, flags=0, color=(0, 0, 0, 0), res=0, pix=bytearray())


# Material color palettes (linear RGB before quantization into ISOTEM/ISOSNO)
def material_colors(theater: str):
    if theater == "TEM":
        return {
            "plank_base": (146.0, 106.0, 62.0),
            "plank_alt": (132.0, 95.0, 55.0),
            "plank_worn": (112.0, 86.0, 56.0),
            "plank_seam": (52.0, 34.0, 18.0),
            "curb_top": (158.0, 121.0, 78.0),
            "curb_side": (76.0, 52.0, 30.0),
            "rail_top": (172.0, 134.0, 88.0),
            "rail_side": (88.0, 62.0, 34.0),
            "post_top": (176.0, 138.0, 90.0),
            "post_side": (78.0, 54.0, 30.0),
            "girder": (72.0, 52.0, 32.0),
            "piling": (58.0, 42.0, 26.0),
            "piling_wet": (44.0, 34.0, 24.0),
            "iron": (96.0, 96.0, 96.0),
            "stone_top": (145.0, 137.0, 122.0),
            "stone_side": (96.0, 89.0, 76.0),
            "dirt": (114.0, 89.0, 60.0),
            "dirt_dark": (84.0, 64.0, 42.0),
            "scorch": (42.0, 34.0, 26.0),
            "snow": None,
        }
    else:  # SNO: frosted weathered timber + crisp snow caps on curbs/abutments
        return {
            "plank_base": (136.0, 112.0, 72.0),
            "plank_alt": (122.0, 100.0, 66.0),
            "plank_worn": (102.0, 90.0, 68.0),
            "plank_seam": (48.0, 36.0, 20.0),
            "curb_top": (178.0, 188.0, 202.0),    # snow-dusted curb edge
            "curb_side": (76.0, 64.0, 42.0),
            "rail_top": (212.0, 224.0, 238.0),    # crisp snow cap along top rail
            "rail_side": (92.0, 76.0, 48.0),
            "post_top": (218.0, 230.0, 242.0),
            "post_side": (80.0, 64.0, 40.0),
            "girder": (74.0, 60.0, 42.0),
            "piling": (60.0, 48.0, 32.0),
            "piling_wet": (46.0, 40.0, 32.0),
            "iron": (105.0, 105.0, 105.0),
            "stone_top": (174.0, 184.0, 198.0),
            "stone_side": (102.0, 106.0, 112.0),
            "dirt": (166.0, 178.0, 194.0),        # snow/slush shore apron
            "dirt_dark": (112.0, 124.0, 140.0),
            "scorch": (44.0, 38.0, 32.0),
            "snow": (210.0, 222.0, 238.0),
        }


def mul_rgb(c: tuple[float, float, float], f: float) -> tuple[float, float, float]:
    return (c[0] * f, c[1] * f, c[2] * f)


def lerp_rgb(a: tuple[float, float, float], b: tuple[float, float, float], t: float):
    t = clamp01(t)
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def render_box(
    canvas: ZCanvas,
    ew: bool,
    lane_origin: float,
    s0: float, s1: float,
    w0: float, w1: float,
    z0: float, z1: float,
    top_col,
    side_s_col,
    side_w_col,
    step: float = 0.018,
    bias: float = 0.0,
):
    """Rasterize an axis-aligned 3D timber/stone prism in bridge coords (s along road, w across lanes)."""
    def to_cell(s: float, w: float) -> tuple[float, float]:
        wl = w - lane_origin
        return (s, wl) if ew else (wl, s)

    # Top face (z = z1)
    ns = max(2, int((s1 - s0) / step))
    nw = max(2, int((w1 - w0) / step))
    for i in range(ns + 1):
        s = s0 + (s1 - s0) * (i / ns)
        for j in range(nw + 1):
            w = w0 + (w1 - w0) * (j / nw)
            cx, cy = to_cell(s, w)
            c = top_col(s, w) if callable(top_col) else top_col
            canvas.draw_voxel_point(cx, cy, z1, c, bias=bias + 0.2)

    # Near side face along +s (East for EW, South for NS)
    nz = max(2, int(math.ceil((z1 - z0) * 1.5)))
    if side_s_col is not None and z1 > z0:
        for j in range(nw + 1):
            w = w0 + (w1 - w0) * (j / nw)
            for k in range(nz + 1):
                z = z0 + (z1 - z0) * (k / nz)
                cx, cy = to_cell(s1, w)
                c = side_s_col(s1, w, z) if callable(side_s_col) else side_s_col
                canvas.draw_voxel_point(cx, cy, z, c, bias=bias)

    # Near side face along +w (bottom-left edge of bridge for EW, bottom-right edge for NS)
    if side_w_col is not None and z1 > z0:
        for i in range(ns + 1):
            s = s0 + (s1 - s0) * (i / ns)
            for k in range(nz + 1):
                z = z0 + (z1 - z0) * (k / nz)
                cx, cy = to_cell(s, w1)
                c = side_w_col(s, w1, z) if callable(side_w_col) else side_w_col
                canvas.draw_voxel_point(cx, cy, z, c, bias=bias)


def bridge_spec(piece_idx: int) -> dict:
    """Return structural & visual spec for piece index 1..28."""
    ew = (1 <= piece_idx <= 9) or (19 <= piece_idx <= 22) or (piece_idx == 27)
    if piece_idx in (1, 2, 3, 4, 10, 11, 12, 13):
        v = (piece_idx - 1) if ew else (piece_idx - 10)
        return dict(ew=ew, kind="intact", variant=v)
    if piece_idx in (5, 15):
        return dict(ew=ew, kind="cracked_neg", variant=piece_idx)   # West (-X) / North (-Y) cracked
    if piece_idx in (6, 14):
        return dict(ew=ew, kind="cracked_pos", variant=piece_idx)   # East (+X) / South (+Y) cracked
    if piece_idx in (7, 16):
        return dict(ew=ew, kind="damaged_mid", variant=piece_idx)
    if piece_idx in (8, 18):
        return dict(ew=ew, kind="stump_neg_gap", variant=piece_idx) # gap on -s (West / North), intact on +s
    if piece_idx in (9, 17):
        return dict(ew=ew, kind="stump_pos_gap", variant=piece_idx) # gap on +s (East / South), intact on -s
    if piece_idx in (19, 25):
        return dict(ew=ew, kind="abut_pos", damaged=False, variant=piece_idx) # slopes down at +s (East / South)
    if piece_idx in (20, 26):
        return dict(ew=ew, kind="abut_pos", damaged=True, variant=piece_idx)
    if piece_idx in (21, 23):
        return dict(ew=ew, kind="abut_neg", damaged=False, variant=piece_idx) # slopes down at -s (West / North)
    if piece_idx in (22, 24):
        return dict(ew=ew, kind="abut_neg", damaged=True, variant=piece_idx)
    if piece_idx in (27, 28):
        return dict(ew=ew, kind="destroyed", variant=piece_idx)
    raise ValueError(f"Invalid piece index {piece_idx}")


def render_lane_into(
    canvas: ZCanvas,
    piece_idx: int,
    lane: int,
    theater: str,
    cell_offset_x: float = 0.0,
    cell_offset_y: float = 0.0,
):
    """Render one lane (0 or 1) of bridge piece 1..28 onto canvas."""
    spec = bridge_spec(piece_idx)
    ew = spec["ew"]
    kind = spec["kind"]
    variant = spec.get("variant", 0)
    mats = material_colors(theater)

    # Lane cross bounds in global bridge width coords w in [-0.5, +1.5], seam at w = +0.5
    lane_origin = float(lane)
    # Apply optional composite preview shift (for NLOBRDGE1..4 Frame 0)
    if cell_offset_x != 0.0 or cell_offset_y != 0.0:
        # Wrap canvas plot shift seamlessly by translating lane_origin / s_shift
        pass

    # Bridge width envelope across 2 cells: [-0.36, +1.36] (leaves ~0.14 outer shoulder)
    w_outer_0 = -0.36
    w_outer_1 = +1.36
    w_deck_min = -0.30 if lane == 0 else +0.50
    w_deck_max = +0.50 if lane == 0 else +1.30
    seed = piece_idx * 137 + variant * 31 + (7 if theater == "TEM" else 53)

    def shift_to_cell(s: float, w: float) -> tuple[float, float]:
        wl = w - lane_origin
        cx, cy = (s, wl) if ew else (wl, s)
        return cx + cell_offset_x, cy + cell_offset_y

    def plot_pt(s: float, w: float, z: float, col: tuple[float, float, float], bias: float = 0.0):
        cx, cy = shift_to_cell(s, w)
        canvas.draw_voxel_point(cx, cy, z, col, bias=bias)

    # Height profile along s in [-0.5, +0.5]
    DECK_Z = 5.0

    def height_at(s: float, w: float) -> float:
        if kind == "intact":
            return DECK_Z
        if kind == "cracked_neg":
            # Sags slightly toward -s edge
            t = clamp01((-0.05 - s) / 0.45)
            return DECK_Z - 2.2 * (t * t)
        if kind == "cracked_pos":
            t = clamp01((s - 0.05) / 0.45)
            return DECK_Z - 2.2 * (t * t)
        if kind == "damaged_mid":
            bow = math.cos(s * math.pi)
            return DECK_Z - 1.8 * max(0.0, bow) + 0.35 * hnoise(int((s + 1) * 12), int((w + 1) * 8), seed)
        if kind == "stump_neg_gap":
            # Drops downward steeply on -s half
            if s < -0.05:
                t = clamp01((-0.05 - s) / 0.30)
                return DECK_Z - 4.0 * t
            return DECK_Z
        if kind == "stump_pos_gap":
            if s > 0.05:
                t = clamp01((s - 0.05) / 0.30)
                return DECK_Z - 4.0 * t
            return DECK_Z
        if kind == "abut_pos":
            # Flat at DECK_Z on bridge-facing side [-0.50, -0.20], then ramps smoothly down to shore at +0.38
            t = clamp01((s + 0.20) / 0.58)
            drop = 0.8 if spec.get("damaged") else 0.0
            return max(0.2, DECK_Z * (1.0 - t) - drop * 0.4 * math.sin(t * math.pi))
        if kind == "abut_neg":
            # Ramps smoothly up from shore at -0.38 to DECK_Z at +0.20, then flat [-0.20/+0.20, +0.50]
            t = clamp01((s + 0.38) / 0.58)
            drop = 0.8 if spec.get("damaged") else 0.0
            return max(0.2, DECK_Z * t - drop * 0.4 * math.sin(t * math.pi))
        return DECK_Z

    def s_active(s: float, w: float) -> bool:
        """Whether deck planks exist at (s, w) for broken/gap/missing-plank pieces."""
        if kind == "destroyed":
            return False
        jag = 0.14 * hnoise(0, int(round((w + 1.0) * 11.0)), seed)
        if kind == "stump_neg_gap":
            return s >= (-0.12 + jag)
        if kind == "stump_pos_gap":
            return s <= (0.12 + jag)
        if kind == "damaged_mid":
            # A couple of blown-out plank holes near middle
            hole1 = (-0.22 <= s <= -0.04) and (0.05 <= w <= 0.48)
            hole2 = (0.08 <= s <= 0.28) and (0.55 <= w <= 0.98)
            return not (hole1 or hole2)
        if kind == "cracked_neg" and s < -0.25:
            if (0.20 <= w <= 0.45) or (0.62 <= w <= 0.88):
                return hnoise(int(s * 20), int(w * 20), seed) > -0.15
        if kind == "cracked_pos" and s > 0.25:
            if (0.15 <= w <= 0.42) or (0.60 <= w <= 0.86):
                return hnoise(int(s * 20), int(w * 20), seed) > -0.15
        return True

    # === Case 1: Destroyed gap (27 / 28) -> submerged timber pier pilings in water ===
    if kind == "destroyed":
        piling_pos = [
            (-0.18, -0.32 if lane == 0 else 1.32, 3.2),
            (0.18, -0.32 if lane == 0 else 1.32, 2.5),
            (-0.04, 0.28 if lane == 0 else 0.72, 2.2),
        ]
        for ps, pw, ph in piling_pos:
            # Submerged dark base -> damp wet timber -> weathered splintered cap
            for ds in (-0.04, -0.015, 0.015, 0.04):
                for dw in (-0.04, -0.015, 0.015, 0.04):
                    r = math.hypot(ds, dw)
                    if r > 0.052:
                        continue
                    top_h = ph + 0.5 * hnoise(int((ps + ds) * 50), int((pw + dw) * 50), seed)
                    for z in [0.0, 0.6, 1.2, 1.8, top_h]:
                        if z > top_h:
                            continue
                        col = mats["piling_wet"] if z < 1.3 else mats["piling"]
                        if z >= top_h - 0.1:
                            col = mul_rgb(mats["plank_worn"], 0.85 if theater == "TEM" else 0.95)
                        plot_pt(ps + ds, pw + dw, z, col, bias=0.1)
        # Small floating broken beam fragment in water
        for k in range(14):
            u_f = -0.22 + 0.36 * (k / 13.0)
            w_f = (0.12 if lane == 0 else 0.90) + 0.05 * math.sin(k * 0.4)
            for dw in (-0.03, 0.0, 0.03):
                plot_pt(u_f, w_f + dw, 0.5, mul_rgb(mats["piling"], 0.92), bias=0.05)
        return

    # === Case 2: Abutment shore approach dirt/gravel apron (ground level on shore end) ===
    if kind in ("abut_pos", "abut_neg"):
        shore_s0, shore_s1 = (0.10, 0.50) if kind == "abut_pos" else (-0.50, -0.10)
        ns = 26
        nw = 36
        for i in range(ns + 1):
            s = shore_s0 + (shore_s1 - shore_s0) * (i / ns)
            edge_t = abs(s) / 0.50
            # Taper road apron slightly at shore transition to blend smoothly into DROADS dirt
            for j in range(nw + 1):
                w = w_deck_min + (w_deck_max - w_deck_min) * (j / nw)
                if w < -0.32 or w > 1.32:
                    continue
                n = hnoise(int(round(s * 60)), int(round(w * 60)), seed)
                base_col = lerp_rgb(mats["dirt_dark"], mats["dirt"], 0.5 + 0.45 * n)
                if spec.get("damaged"):
                    base_col = lerp_rgb(base_col, mats["scorch"], 0.35 * clamp01(0.5 + n))
                plot_pt(s, w, 0.0, base_col, bias=-0.5)

    # === Case 3: Underside longitudinal stringer beams & water pilings ===
    # Draw pilings first at structural pier stations (under intact, cracked, abutment bridge-ends)
    if kind in ("intact", "cracked_neg", "cracked_pos", "damaged_mid", "abut_pos", "abut_neg"):
        pier_w_list = [-0.30, 0.34] if lane == 0 else [0.66, 1.30]
        pier_s = -0.32 if kind == "abut_pos" else (0.32 if kind == "abut_neg" else 0.0)
        for pw in pier_w_list:
            z_top = height_at(pier_s, pw) - 0.5
            for ds in (-0.045, -0.02, 0.0, 0.02, 0.045):
                for dw in (-0.045, -0.02, 0.0, 0.02, 0.045):
                    if math.hypot(ds, dw) > 0.052:
                        continue
                    for z in [0.0, 0.8, 1.6, 2.4, 3.2, 4.0]:
                        if z <= z_top:
                            col = mats["piling_wet"] if z < 1.3 else mats["piling"]
                            plot_pt(pier_s + ds, pw + dw, z, col, bias=-0.2)

    # === Case 4: Main cross-plank timber bridge deck ===
    # 5 distinct planks per 1-cell span (each plank width = 0.20 in s)
    num_planks = 5
    plank_w_step = 0.016
    plank_s_step = 0.015
    for p_idx in range(num_planks):
        p_s0 = -0.50 + p_idx * (1.0 / num_planks)
        p_s1 = p_s0 + (1.0 / num_planks)
        plank_tone = hnoise(p_idx + variant * 7, lane, seed)
        # Split deck planks asymmetrically across lanes in natural offset stagger
        split_w = 0.50 if (p_idx % 2 == 0) else (0.48 if lane == 0 else 0.48)
        # Actually keep each lane's frame strictly on its side of w=0.50 so painter order is clean!
        n_s = max(4, int((p_s1 - p_s0) / plank_s_step))
        n_w = max(8, int((w_deck_max - w_deck_min) / plank_w_step))
        for i in range(n_s + 1):
            frac_s = i / n_s
            s = p_s0 + (p_s1 - p_s0) * frac_s
            # Dark cross-plank bevel seam at plank edges
            is_seam_s = (i == 0) or (i == n_s and p_idx == num_planks - 1)
            for j in range(n_w + 1):
                w = w_deck_min + (w_deck_max - w_deck_min) * (j / n_w)
                if not s_active(s, w):
                    continue
                z = height_at(s, w)
                # Centerline plank butt-joint highlight/seam at w = 0.50
                is_center_seam = (abs(w - 0.50) < 0.016)
                grain = hnoise(int(round(s * 90)), int(round(w * 28)) + p_idx * 13, seed)

                # Base plank color with directional wood plank contrast
                col = lerp_rgb(mats["plank_alt"], mats["plank_base"], 0.5 + 0.35 * plank_tone + 0.15 * grain)

                # Two subtle worn tire/track paths centered in each lane (around w=0.08 and w=0.92)
                lane_track = min(abs(w - 0.08), abs(w - 0.92))
                if lane_track < 0.16:
                    wear = 1.0 - (lane_track / 0.16)
                    col = lerp_rgb(col, mats["plank_worn"], 0.55 * wear)

                # Slight centerline longitudinal joint & bolt details
                if is_center_seam:
                    col = lerp_rgb(col, mats["plank_seam"], 0.45)

                # Bevel highlight on north/west plank lip, shadow seam between planks
                if is_seam_s:
                    col = mats["plank_seam"]
                elif i == 1:
                    col = mul_rgb(col, 1.08)

                # Snow dusting along bridge deck borders in snow theater
                if theater == "SNO":
                    edge_dist = min(abs(w - (-0.30)), abs(w - 1.30))
                    if edge_dist < 0.09 and kind != "damaged_mid":
                        snow_t = (1.0 - edge_dist / 0.09) * (0.65 + 0.25 * grain)
                        col = lerp_rgb(col, mats["snow"], snow_t)

                # Abutment stone sill near shore junction (s near +0.26..+0.42 for abut_pos, or -0.42..-0.26 for abut_neg)
                if kind == "abut_pos" and s > 0.22:
                    stone_t = clamp01((s - 0.22) / 0.14)
                    if s > 0.38:
                        continue  # Leave dirt apron visible at outer tip
                    col = lerp_rgb(col, mats["stone_top"], stone_t)
                elif kind == "abut_neg" and s < -0.22:
                    stone_t = clamp01((-0.22 - s) / 0.14)
                    if s < -0.38:
                        continue
                    col = lerp_rgb(col, mats["stone_top"], stone_t)

                # Burn/scorch damage shading
                if kind in ("damaged_mid", "cracked_neg", "cracked_pos", "stump_neg_gap", "stump_pos_gap") or spec.get("damaged"):
                    dmg_mask = 0.0
                    if kind == "damaged_mid":
                        dmg_mask = 0.45 + 0.35 * clamp01(1.0 - abs(s) * 1.6)
                    elif kind == "cracked_neg":
                        dmg_mask = 0.55 * clamp01((-s) / 0.45)
                    elif kind == "cracked_pos":
                        dmg_mask = 0.55 * clamp01(s / 0.45)
                    elif kind == "stump_neg_gap":
                        dmg_mask = 0.65 * clamp01((0.15 - s) / 0.35)
                    elif kind == "stump_pos_gap":
                        dmg_mask = 0.65 * clamp01((s + 0.15) / 0.35)
                    elif spec.get("damaged"):
                        dmg_mask = 0.45 * clamp01(0.5 + 0.5 * grain)
                    col = lerp_rgb(col, mats["scorch"], dmg_mask * (0.45 + 0.35 * max(0.0, grain)))

                # Iron bolts near outer curb edge of planks
                if (i == 2) and (abs(w - (-0.24)) < 0.015 or abs(w - 1.24) < 0.015):
                    col = mats["iron"]

                plot_pt(s, w, z, col, bias=0.15)

                # Exposed deck edge thickness / stringer beam along near outer lane edge (w = w_outer_1 = +1.30 on Lane 1)
                if lane == 1 and j == n_w and z > 0.4:
                    skirt_top = z
                    skirt_bot = max(0.0, z - 4.2) if kind not in ("abut_pos", "abut_neg") else 0.0
                    kz = max(2, int((skirt_top - skirt_bot) * 2))
                    for m in range(kz + 1):
                        zz = skirt_bot + (skirt_top - skirt_bot) * (m / kz)
                        scol = mats["girder"] if m > 0 else mul_rgb(mats["piling_wet"], 0.85)
                        if is_seam_s:
                            scol = mul_rgb(scol, 0.72)
                        plot_pt(s, w + 0.02, zz, scol, bias=0.18)

                # Exposed broken cut edge along +s or -s gap (stump_pos_gap / stump_neg_gap)
                if kind in ("stump_pos_gap", "stump_neg_gap") and ((p_idx == num_planks - 1 and i == n_s) or not s_active(s + 0.03, w) or not s_active(s - 0.03, w)):
                    for zz in (z - 0.6, z - 1.4, z - 2.2):
                        if zz >= 0.2:
                            plot_pt(s, w, zz, mats["plank_seam"], bias=0.12)

    # === Case 5: Protruding jagged stringers / broken tilted beams at sheared gap ends (08/09, 17/18) ===
    if kind in ("stump_neg_gap", "stump_pos_gap"):
        beam_w_positions = [w_deck_min + 0.14, w_deck_min + 0.56] if lane == 0 else [0.74, 1.16]
        for b_idx, bw in enumerate(beam_w_positions):
            sign = -1.0 if kind == "stump_neg_gap" else 1.0
            for t_step in range(18):
                frac = t_step / 17.0
                bs = sign * (0.04 + 0.34 * frac)
                bz = max(0.2, DECK_Z - 0.8 - 3.6 * frac)
                for dw in (-0.025, 0.0, 0.025):
                    col = lerp_rgb(mats["girder"], mats["scorch"], 0.35 + 0.3 * frac)
                    plot_pt(bs, bw + dw, bz, col, bias=0.22)

    # === Case 6: Outer Wooden Curb & Guardrail Posts + Top Rail (Outer edge ONLY of each lane!) ===
    # Lane 0 outer rail is at w = -0.34 (top-right for EW, top-left for NS).
    # Lane 1 outer rail is at w = +1.34 (bottom-left for EW, bottom-right for NS).
    rail_w0 = -0.36 if lane == 0 else 1.30
    rail_w1 = -0.30 if lane == 0 else 1.36
    rail_s_min, rail_s_max = -0.50, 0.50
    if kind == "stump_neg_gap":
        rail_s_min = -0.02
    elif kind == "stump_pos_gap":
        rail_s_max = 0.02
    elif kind == "abut_pos":
        rail_s_max = 0.32
    elif kind == "abut_neg":
        rail_s_min = -0.32

    if rail_s_max > rail_s_min + 0.05:
        # Timber wheel-guard curb beam sitting on deck edge
        for i in range(30):
            s = rail_s_min + (rail_s_max - rail_s_min) * (i / 29.0)
            z_curb = height_at(s, (rail_w0 + rail_w1) * 0.5)
            # Outer abutment wing-wall blocks at shore end turn into stone curbing
            is_wing = (kind == "abut_pos" and s > 0.14) or (kind == "abut_neg" and s < -0.14)
            ctop = mats["stone_top"] if is_wing else mats["curb_top"]
            cside = mats["stone_side"] if is_wing else mats["curb_side"]
            curb_h = 1.6 if is_wing else 1.3
            for dw_f in (0.0, 0.5, 1.0):
                ww = rail_w0 + (rail_w1 - rail_w0) * dw_f
                plot_pt(s, ww, z_curb + curb_h, ctop, bias=0.35)
                if dw_f == 1.0 or (lane == 0 and dw_f == 0.0):
                    for zoff in (0.3, 0.8):
                        plot_pt(s, ww, z_curb + zoff, cside, bias=0.32)

        # Vertical guardrail posts & top wooden rail beam
        post_stations = (-0.28, 0.24)
        for p_s in post_stations:
            if p_s < rail_s_min or p_s > rail_s_max:
                continue
            pw = (rail_w0 + rail_w1) * 0.5
            z_base = height_at(p_s, pw)
            post_h = 4.6
            if kind == "damaged_mid" or spec.get("damaged"):
                post_h = 3.2 if p_s < 0 else 4.0
            for ds in (-0.025, 0.0, 0.025):
                for dw in (-0.025, 0.0, 0.025):
                    for zp in [1.0, 2.0, 3.0, 4.0, post_h]:
                        if zp > post_h:
                            continue
                        col = mats["post_top"] if zp >= post_h - 0.1 else mats["post_side"]
                        plot_pt(p_s + ds, pw + dw, z_base + zp, col, bias=0.45)

        # Horizontal top handrail connecting continuously across [-0.50, +0.50] seams
        for i in range(30):
            s = rail_s_min + (rail_s_max - rail_s_min) * (i / 29.0)
            if kind == "damaged_mid" and -0.18 < s < 0.18:
                continue
            if spec.get("damaged") and -0.10 < s < 0.20:
                continue
            if (kind == "abut_pos" and s > 0.24) or (kind == "abut_neg" and s < -0.24):
                continue
            pw = (rail_w0 + rail_w1) * 0.5
            z_r = height_at(s, pw) + 4.3
            if kind == "abut_pos" and s > 0.02:
                z_r -= (s - 0.02) * 3.0
            elif kind == "abut_neg" and s < -0.02:
                z_r -= (-0.02 - s) * 3.0
            for dw in (-0.02, 0.02):
                plot_pt(s, pw + dw, z_r + 0.5, mats["rail_top"], bias=0.50)
                plot_pt(s, pw + dw, z_r, mats["rail_side"], bias=0.48)


def generate_piece_shp(out_dir: str, piece_idx: int, theater: str, pal, quantizer) -> str:
    """Generate NLOBRDG{piece_idx:02d}.{TEM,SNO} with 6 frames matching LOBRDG structure."""
    fname = f"NLOBRDG{piece_idx:02d}.{theater}"
    path = os.path.join(out_dir, fname)

    frames = []
    for lane in (0, 1):
        canvas = ZCanvas(pal, quantizer)
        render_lane_into(canvas, piece_idx, lane, theater)
        frames.append(canvas.to_indexed_frame(flags=3))
    # Frame 2 (unused 3rd lane) and Frames 3..5 (shadow slots left empty matching LOBRDG)
    for _ in range(4):
        frames.append(empty_frame())

    write_shp(path, CANVAS_W, CANVAS_H, frames)
    return path


def generate_fake_end_shp(out_dir: str, end_idx: int, theater: str, pal, quantizer) -> str:
    """Generate NLOBRDGE{1..4}.{TEM,SNO} (2 frames: Frame 0 = 2-lane preview, Frame 1 = empty)."""
    abut_map = {1: 19, 2: 21, 3: 23, 4: 25}
    piece_idx = abut_map[end_idx]
    ew = (end_idx in (1, 2))
    fname = f"NLOBRDGE{end_idx}.{theater}"
    path = os.path.join(out_dir, fname)

    canvas = ZCanvas(pal, quantizer)
    # Center the 2-lane abutment nicely at (72, 48): shift (-0.5 along cross axis)
    off_x = 0.0 if ew else -0.5
    off_y = -0.5 if ew else 0.0
    render_lane_into(canvas, piece_idx, 0, theater, cell_offset_x=off_x, cell_offset_y=off_y)
    # Lane 1 cell sits at +1 in cross axis
    render_lane_into(canvas, piece_idx, 1, theater,
                     cell_offset_x=(off_x if ew else off_x + 1.0),
                     cell_offset_y=(off_y + 1.0 if ew else off_y))

    frames = [canvas.to_indexed_frame(flags=3), empty_frame()]
    write_shp(path, CANVAS_W, CANVAS_H, frames)
    return path


def verify_pcache_shps(out_dir: str, tem_pal, sno_pal) -> tuple[int, list[str]]:
    """Verify every generated SHP reads back cleanly with valid dims, frame counts, and palette indices."""
    errors = []
    checked = 0
    for th, pal in (("TEM", tem_pal), ("SNO", sno_pal)):
        # NLOBRDG01..28
        for idx in range(1, 29):
            p = os.path.join(out_dir, f"NLOBRDG{idx:02d}.{th}")
            if not os.path.isfile(p):
                errors.append(f"Missing {p}")
                continue
            w, h, frames = read_shp(p)
            if (w, h) != (CANVAS_W, CANVAS_H) or len(frames) != 6:
                errors.append(f"{p}: bad hdr {(w, h, len(frames))}")
                continue
            for l in (0, 1):
                f = frames[l]
                nz = sum(1 for v in f["pix"] if v > 0)
                if f["w"] <= 0 or f["h"] <= 0 or nz < 8:
                    errors.append(f"{p} frame {l}: empty/sparse ({f['w']}x{f['h']}, nz={nz})")
                if f["x"] < 0 or f["y"] < 0 or f["x"] + f["w"] > w or f["y"] + f["h"] > h:
                    errors.append(f"{p} frame {l}: out of canvas bounds {f['x']},{f['y']} {f['w']}x{f['h']}")
                bad_v = [v for v in f["pix"] if v < 0 or v > 255]
                if bad_v:
                    errors.append(f"{p} frame {l}: invalid palette idx {bad_v[:4]}")
            for l in range(2, 6):
                if frames[l]["w"] != 0 or frames[l]["h"] != 0:
                    errors.append(f"{p} frame {l}: expected empty 0x0, got {frames[l]['w']}x{frames[l]['h']}")
            checked += 1

        # NLOBRDGE1..4
        for idx in range(1, 5):
            p = os.path.join(out_dir, f"NLOBRDGE{idx}.{th}")
            if not os.path.isfile(p):
                errors.append(f"Missing {p}")
                continue
            w, h, frames = read_shp(p)
            if (w, h) != (CANVAS_W, CANVAS_H) or len(frames) != 2:
                errors.append(f"{p}: bad hdr {(w, h, len(frames))}")
                continue
            if frames[0]["w"] <= 0 or frames[0]["h"] <= 0:
                errors.append(f"{p} frame 0 empty")
            if frames[1]["w"] != 0 or frames[1]["h"] != 0:
                errors.append(f"{p} frame 1 expected empty")
            checked += 1

    return checked, errors


def render_contact_sheets(out_dir: str, scratch_dir: str, tem_pal, sno_pal):
    """Render visual inspection contact sheets & assembled multi-cell bridge previews."""
    os.makedirs(scratch_dir, exist_ok=True)
    for th, pal in (("TEM", tem_pal), ("SNO", sno_pal)):
        # Sheet 1: 7x4 grid showing all 28 pieces assembled (Lane 0 + Lane 1 side by side)
        cols, rows_n = 7, 4
        cell_w, cell_h = 176, 124
        W, H = cols * cell_w, rows_n * cell_h
        img = [[(28, 30, 34)] * W for _ in range(H)]
        for idx in range(1, 29):
            r_idx = (idx - 1) // cols
            c_idx = (idx - 1) % cols
            ox = c_idx * cell_w + 16
            oy = r_idx * cell_h + 14
            _, _, fr = read_shp(os.path.join(out_dir, f"NLOBRDG{idx:02d}.{th}"))
            ew = (1 <= idx <= 9) or (19 <= idx <= 22) or (idx == 27)
            for lane in (0, 1):
                f = fr[lane]
                dx_lane = 0 if lane == 0 else (-24 if ew else 24)
                dy_lane = 0 if lane == 0 else 12
                for yy in range(f["h"]):
                    for xx in range(f["w"]):
                        v = f["pix"][yy * f["w"] + xx]
                        if v:
                            px = ox + f["x"] + xx + dx_lane
                            py = oy + f["y"] + yy + dy_lane
                            if 0 <= px < W and 0 <= py < H:
                                img[py][px] = pal[v]
        # Scale 2x cleanly for clear pixel inspection
        scale = 2
        png_rows = []
        for y in range(H):
            row_bytes = bytearray()
            for x in range(W):
                row_bytes += bytes(img[y][x]) * scale
            for _ in range(scale):
                png_rows.append(row_bytes)
        png(os.path.join(scratch_dir, f"NLOBRDG_{th}_sheet.png"), W * scale, H * scale, png_rows)

        # Sheet 2: Assembled multi-cell bridges in isometric terrain context:
        #   Row 0: Intact EW span (21 - 01 - 02 - 03 - 19)
        #   Row 1: Broken EW span (21 - 09 - 27 - 08 - 19)
        #   Row 2: Intact NS span (23 - 10 - 11 - 12 - 25)
        #   Row 3: Broken NS span (23 - 17 - 28 - 18 - 25)
        AW, AH = 540, 340
        bg_water = (32, 64, 96) if th == "TEM" else (48, 72, 92)
        bg_shore = (74, 100, 56) if th == "TEM" else (210, 224, 236)
        a_img = [[bg_water] * AW for _ in range(AH)]

        def draw_piece_at(piece_idx: int, gx: int, gy: int, ox: int, oy: int):
            _, _, fr = read_shp(os.path.join(out_dir, f"NLOBRDG{piece_idx:02d}.{th}"))
            ew_p = (1 <= piece_idx <= 9) or (19 <= piece_idx <= 22) or (piece_idx == 27)
            for lane in (0, 1):
                cx = gx + (0 if ew_p else lane)
                cy = gy + (lane if ew_p else 0)
                sx = ox + 24 * (cx - cy)
                sy = oy + 12 * (cx + cy)
                # Paint subtle ground diamond behind shore abutments
                if piece_idx in (19, 21, 23, 25):
                    for py_d in range(-12, 13):
                        half_w = 24 - 2 * abs(py_d)
                        for px_d in range(-half_w, half_w + 1):
                            px = sx + px_d
                            py = sy + py_d
                            if 0 <= px < AW and 0 <= py < AH:
                                a_img[py][px] = bg_shore
                f = fr[lane]
                for yy in range(f["h"]):
                    for xx in range(f["w"]):
                        v = f["pix"][yy * f["w"] + xx]
                        if v:
                            px = sx - CENTER_X + f["x"] + xx
                            py = sy - CENTER_Y + f["y"] + yy
                            if 0 <= px < AW and 0 <= py < AH:
                                a_img[py][px] = pal[v]

        # EW spans sorted back-to-front by x
        for step_x, pid in enumerate((21, 1, 2, 3, 19)):
            draw_piece_at(pid, step_x, 0, 90, 60)
        for step_x, pid in enumerate((21, 9, 27, 8, 19)):
            draw_piece_at(pid, step_x, 0, 90, 190)
        # NS spans sorted back-to-front by y
        for step_y, pid in enumerate((23, 10, 11, 12, 25)):
            draw_piece_at(pid, 0, step_y, 380, 60)
        for step_y, pid in enumerate((23, 17, 28, 18, 25)):
            draw_piece_at(pid, 0, step_y, 380, 190)

        a_rows = []
        for y in range(AH):
            rb = bytearray()
            for x in range(AW):
                rb += bytes(a_img[y][x]) * 2
            a_rows.append(rb)
            a_rows.append(rb)
        png(os.path.join(scratch_dir, f"NLOBRDG_{th}_assembled.png"), AW * 2, AH * 2, a_rows)


def main():
    parser = argparse.ArgumentParser(description="Generate 2-lane narrow low wood bridge SHPs (NLOBRDG*).")
    parser.add_argument("--out", default=os.path.join(_SUN_DEV, "game-src", "PCACHE"),
                        help="Output PCACHE directory for SHPs.")
    parser.add_argument("--pal-dir", default=os.path.join(_TOOLS_DIR, "batch12", "raw"),
                        help="Directory containing ISOTEM.PAL and ISOSNO.PAL.")
    parser.add_argument("--preview-dir", default="",
                        help="Optional scratch directory for inspection contact sheets.")
    args = parser.parse_args()

    os.makedirs(args.out, exist_ok=True)
    tem_pal = load_pal(os.path.join(args.pal_dir, "ISOTEM.PAL"))
    sno_pal = load_pal(os.path.join(args.pal_dir, "ISOSNO.PAL"))
    tem_q = build_quantizer(tem_pal, SAFE_TEM_INDICES)
    sno_q = build_quantizer(sno_pal, SAFE_SNO_INDICES)

    written = []
    for th, pal, q in (("TEM", tem_pal, tem_q), ("SNO", sno_pal, sno_q)):
        for idx in range(1, 29):
            written.append(generate_piece_shp(args.out, idx, th, pal, q))
        for idx in range(1, 5):
            written.append(generate_fake_end_shp(args.out, idx, th, pal, q))

    checked, errors = verify_pcache_shps(args.out, tem_pal, sno_pal)
    print(f"Generated {len(written)} SHPs into {args.out}; verified {checked}/64 cleanly.")
    if errors:
        for e in errors[:20]:
            print("ERROR:", e)
        sys.exit(1)

    if args.preview_dir:
        render_contact_sheets(args.out, args.preview_dir, tem_pal, sno_pal)
        print(f"Wrote contact sheets to {args.preview_dir}")


if __name__ == "__main__":
    main()

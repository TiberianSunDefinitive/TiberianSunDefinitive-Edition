"""Offline check of the sun shading (b26-matmaps-sun, docs/gpu_material_maps.md section 14).

Applies the formula of fs_gpusprite.sc (Sun_Ratio) to building, infantry and SHP unit frames with their baked
maps from C:\\Westwood\\SUN\\MatMaps and writes before / after strips to
modernization/docs/_triage/evidence/sunshade/. The constants mirror gpumaterial.h SUN_*; keep them equal.

Strip layout per sprite: art as today | with sun shading | the ratio (grey 128 = 1.0, x4 contrast) |
difference x4 on grey. Also writes stats.txt: mean brightness change per sprite (flat-on average must stay
within a few percent), share of pixels brighter / darker, edge-ring mean ratio (dark halos).

usage: py sunshade_strips.py
"""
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
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\matbake'))
from matbake import read_pack  # noqa: E402

ROOT = r"c:\Westwood\SUN"
GFX = os.path.join(ROOT, "modernization", "graphics")
OUT = os.path.join(ROOT, "modernization", "docs", "_triage", "evidence", "sunshade")

# gpumaterial.h SUN_* (keep equal).
VIEW_ELEV = math.radians(30.0)
SUN_VIEW = np.array([-0.70710678, 0.0, 0.70710678])	# The voxel light (_voxel.h), view frame: x right, y up, z toward the viewer.
WRAP = 0.50
TILT = 0.60			# Share of the baked normal's tilt used (the dome part over-tilts the rim).
BIAS = 0.0			# Calibrated below, written to stats.txt; the shader constant is that value.
R_MIN, R_MAX = 0.82, 1.18
RIM_DARK = 0.35		# Darkening kept on silhouette-rim texels (n.z low), so the rim turned away is not outlined dark.
CLASS = {			# normal strength, AO strength
	"structure": (0.90, 0.20),
	"object": (0.75, 0.15),
	"infantry": (0.45, 0.10),
	"unit": (0.60, 0.15),
	"smudge": (0.60, 0.10),
}
SUN_GROUND = np.array([-0.70710678, 0.61237244, 0.35355339])	# The same sun in ground axes (x right, y toward the viewer, z up).
MOON_RGB = np.array([0.88, 0.96, 1.16])
STORM_RGB = np.array([0.92, 0.98, 1.10])
AO_NZ_LO, AO_NZ_HI = 0.93, 0.98	# The AO term fades out on texels tilted like the silhouette rim.
AO_REF = 0.86		# Mean AO of structure texels (measured below); the AO term is 1 at the mean.
SUN_RGB = np.array([1.03, 1.00, 0.96])


def wrapf(x):
	return np.clip((x + WRAP) / (1.0 + WRAP), 0.0, 1.0)


def decode(tex):
	nxy = (tex[..., :2].astype(np.float32) - 128.0) / 127.0
	nz = np.sqrt(np.clip(1.0 - (nxy ** 2).sum(-1), 0.0, 1.0))
	ao = (tex[..., 2] >> 4).astype(np.float32) / 15.0
	mid = tex[..., 3] >> 5
	return nxy, nz, ao, mid


def sun_ratio(tex, cls, strength=1.0, bias=None):
	"""The shader's ratio (before colour): 1 where there is no data."""
	bias = BIAS if bias is None else bias
	nxy, nz, ao, mid = decode(tex)
	k, ka = CLASS[cls]
	if cls == "smudge":
		d = wrapf(np.dstack([nxy, nz]) @ SUN_GROUND) - wrapf(SUN_GROUND[2])
		r = np.clip(1.0 + strength * k * d, R_MIN, R_MAX)
		r *= 1.0 + strength * ka * (ao - AO_REF) * np.clip((nz - AO_NZ_LO) / (AO_NZ_HI - AO_NZ_LO), 0.0, 1.0)
		return np.where(mid > 0, r, 1.0)
	t = nxy * TILT
	n = np.dstack([t, np.sqrt(np.clip(1.0 - (t ** 2).sum(-1), 0.0, 1.0))])
	d = wrapf(n @ SUN_VIEW) - wrapf(SUN_VIEW[2]) - bias
	d = np.where(d < 0.0, d * (RIM_DARK + (1.0 - RIM_DARK) * np.clip((nz - 0.55) / 0.35, 0.0, 1.0)), d)
	r = np.clip(1.0 + strength * k * d, R_MIN, R_MAX)
	# Contact shading only inside the silhouette: the inferred AO darkens every outline texel (a dark halo).
	r *= 1.0 + strength * ka * (ao - AO_REF) * np.clip((nz - AO_NZ_LO) / (AO_NZ_HI - AO_NZ_LO), 0.0, 1.0)
	return np.where(mid > 0, r, 1.0)


def apply(rgb, r, sun_rgb=None):
	c = SUN_RGB if sun_rgb is None else sun_rgb
	return np.clip(rgb * (1.0 + (r[..., None] - 1.0) * c), 0.0, 1.0)


def load_frame(cat_dir, name, i):
	sd = os.path.join(GFX, cat_dir, os.path.splitext(name)[0], name)
	if not os.path.isdir(sd):
		hits = [os.path.join(GFX, cat_dir, g, name) for g in os.listdir(os.path.join(GFX, cat_dir)) if os.path.isdir(os.path.join(GFX, cat_dir, g, name))]
		if not hits:
			return None
		sd = hits[0]
	d = json.load(open(os.path.join(sd, "meta.json")))
	W, H = d["canvas"]
	fr = {f["i"]: f for f in d["frames"]}
	f = fr.get(i)
	if f is None or f.get("w", 0) <= 0:
		return None
	fp = os.path.join(sd, "frame_%04d.png" % i)
	if not os.path.exists(fp):
		fp = os.path.join(sd, "shadow", "frame_%04d.png" % i)
	c = Image.new("RGBA", (W, H), (0, 0, 0, 0))
	c.alpha_composite(Image.open(fp).convert("RGBA"), (f["x"], f["y"]))
	return np.asarray(c).astype(np.float32) / 255.0, d


def pack_frame(pack, name, i, W, H):
	e = pack.get(name.upper())
	if e is None or i >= len(e["frames"]) or e["frames"][i] is None:
		return None
	x, y, t = e["frames"][i]
	out = np.zeros((H, W, 4), np.uint8)
	h, w = t.shape[:2]
	out[y:y + h, x:x + w] = t
	return out


def grey_bg(rgba, bg=(0.36, 0.42, 0.30)):
	a = rgba[..., 3:4]
	return rgba[..., :3] * a + np.array(bg) * (1.0 - a)


def to_img(x, scale):
	im = Image.fromarray((np.clip(x, 0, 1) * 255.0 + 0.5).astype(np.uint8), "RGB")
	return im.resize((im.width * scale, im.height * scale), Image.NEAREST)


def strip(rgba, r, title, scale=3):
	a = rgba[..., 3] > 0.06
	before = grey_bg(rgba)
	after_rgba = rgba.copy()
	after_rgba[..., :3] = apply(rgba[..., :3], r)
	after = grey_bg(after_rgba)
	rm = np.where(a, np.clip(0.5 + 4.0 * (r - 1.0), 0, 1), 0.2)
	ratio = np.dstack([rm, rm, rm])
	diff = np.where(a[..., None], np.clip(0.5 + 4.0 * (after_rgba[..., :3] - rgba[..., :3]), 0, 1), 0.2)
	tiles = [to_img(before, scale), to_img(after, scale), to_img(ratio, scale), to_img(diff, scale)]
	W = sum(t.width for t in tiles) + 6 * len(tiles)
	H = tiles[0].height + 16
	o = Image.new("RGB", (W, H), (24, 24, 24))
	x = 0
	for t in tiles:
		o.paste(t, (x, 16))
		x += t.width + 6
	ImageDraw.Draw(o).text((4, 2), title + "   [today | sun shading | ratio x4 | difference x4]", fill=(230, 230, 230))
	return o


def stats(rgba, r):
	a = rgba[..., 3] > 0.06
	lum = rgba[..., :3] @ np.array([0.299, 0.587, 0.114])
	after = apply(rgba[..., :3], r) @ np.array([0.299, 0.587, 0.114])
	m0, m1 = lum[a].mean(), after[a].mean()
	af = a.astype(np.float32)
	nb = (np.roll(af, 1, 0) + np.roll(af, -1, 0) + np.roll(af, 1, 1) + np.roll(af, -1, 1))
	rim = a & (nb < 3.5)
	rim2 = a & ~rim
	return dict(mean_change=(m1 / m0 - 1.0), brighter=float((r[a] > 1.01).mean()), darker=float((r[a] < 0.99).mean()),
		rim_ratio=float(r[rim].mean()), inner_ratio=float(r[rim2].mean()), rmin=float(r[a].min()), rmax=float(r[a].max()))


BUILDINGS = ["GAPOWR", "GAWEAP", "GAPILE", "GACNST", "GATECH", "GARADR", "NAHAND", "NAPOWR", "NAWEAP", "NATMPL", "NARADR", "CA0001",
	"CITY06", "NAOBEL", "GAREFN", "NAREFN"]


def find_building(name):
	base = os.path.join(GFX, "buildings")
	for g in os.listdir(base):
		p = os.path.join(base, g, name + ".SHP")
		if os.path.isdir(p):
			return name + ".SHP"
	return None


def main():
	os.makedirs(OUT, exist_ok=True)
	struct = read_pack(os.path.join(ROOT, "MatMaps", "STRUCT.MATP"))
	# Calibration: mean AO and the bias that keeps the mean ratio of structure texels at 1.
	aos, ds = [], []
	for nm, e in list(struct.items())[::7]:
		for fr in e["frames"][:1]:
			if fr is None:
				continue
			nxy, nz, ao, mid = decode(fr[2])
			m = mid == 2
			aos.append(ao[m])
	ao_mean = float(np.concatenate(aos).mean())
	global AO_REF
	AO_REF = round(ao_mean, 2)
	rs = []
	for nm, e in list(struct.items())[::7]:
		fr = e["frames"][0] if e["frames"] else None
		if fr is None:
			continue
		rs.append(sun_ratio(fr[2], "structure", bias=0.0)[(fr[2][..., 3] >> 5) == 2])
	r_all = np.concatenate(rs)
	k = CLASS["structure"][0]
	bias = float((r_all.mean() - 1.0) / k)
	global BIAS
	BIAS = round(bias, 3)
	lines = ["AO_REF (mean structure AO) %.3f; BIAS (keeps the mean structure ratio at 1) %.3f; mean ratio before bias %.4f over %d texels" % (
		ao_mean, BIAS, r_all.mean(), r_all.size)]
	shown = []
	for b in BUILDINGS:
		nm = find_building(b)
		if nm is None:
			continue
		ld = load_frame("buildings", nm, 0)
		if ld is None:
			continue
		rgba, meta = ld
		W, H = meta["canvas"]
		tex = pack_frame(struct, nm, 0, W, H)
		if tex is None:
			continue
		r = sun_ratio(tex, "structure")
		s = stats(rgba, r)
		lines.append("%-10s mean brightness %+.2f %%  brighter %.0f %%  darker %.0f %%  ratio %.3f..%.3f  rim mean %.3f  inner mean %.3f" % (
			b, 100 * s["mean_change"], 100 * s["brighter"], 100 * s["darker"], s["rmin"], s["rmax"], s["rim_ratio"], s["inner_ratio"]))
		shown.append(strip(rgba, r, b))
		if len(shown) >= 12:
			break
	# Infantry and SHP units: one frame each.
	inf = read_pack(os.path.join(ROOT, "MatMaps", "INFANTRY.MATP"))
	uni = read_pack(os.path.join(ROOT, "MatMaps", "UNITS.MATP"))
	extra = []
	for cat, pk, nm, i, cls in (("infantry", inf, "E1.SHP", 0, "infantry"), ("infantry", inf, "E2.SHP", 0, "infantry"), ("infantry", inf, "CYBORG.SHP", 0, "infantry"),
			("units", uni, "MMCH.SHP", 0, "unit"), ("units", uni, "SMECH.SHP", 0, "unit"), ("units", uni, "JUGGER.SHP", 0, "unit")):
		ld = load_frame(cat, nm, i)
		if ld is None:
			continue
		rgba, meta = ld
		W, H = meta["canvas"]
		tex = pack_frame(pk, nm, i, W, H)
		if tex is None:
			continue
		r = sun_ratio(tex, cls)
		s = stats(rgba, r)
		lines.append("%-10s mean brightness %+.2f %%  brighter %.0f %%  darker %.0f %%  ratio %.3f..%.3f  rim mean %.3f  inner mean %.3f" % (
			nm[:-4], 100 * s["mean_change"], 100 * s["brighter"], 100 * s["darker"], s["rmin"], s["rmax"], s["rim_ratio"], s["inner_ratio"]))
		extra.append(strip(rgba, r, nm[:-4] + " (" + cls + ")", scale=4))

	def sheet(tiles, path):
		W = max(t.width for t in tiles)
		H = sum(t.height + 4 for t in tiles)
		o = Image.new("RGB", (W, H), (24, 24, 24))
		y = 0
		for t in tiles:
			o.paste(t, (0, y))
			y += t.height + 4
		o.save(path)

	sheet(shown[:6], os.path.join(OUT, "buildings_1.png"))
	sheet(shown[6:12], os.path.join(OUT, "buildings_2.png"))
	if extra:
		sheet(extra, os.path.join(OUT, "infantry_units.png"))
	conditions(struct, lines)
	smudges(lines)
	facing_test(uni, lines)
	voxel_facing_test(lines)
	open(os.path.join(OUT, "stats.txt"), "w").write("\n".join(lines) + "\n")
	print("\n".join(lines))


FACING_FRAME0, FACING_STEP = 0, 15		# MMCH: art.ini WalkFrames=15, 8 facings: the first walk frame of each facing.


def conditions(struct, lines):
	"""One building under the three skies the code makes (tactical.cpp Gpu_Sun_State): neutral daylight
	(strength 1), full moon (0.5, cool), full storm (0.55, bluer). The map's own darkening of the art is not
	modelled here: only the sun's ratio on today's art."""
	tiles = []
	for b in ("GACNST", "NAHAND", "CA0001"):
		nm = find_building(b)
		rgba, meta = load_frame("buildings", nm, 0)
		W, H = meta["canvas"]
		tex = pack_frame(struct, nm, 0, W, H)
		row = [grey_bg(rgba)]
		for lab, st, rgb in (("day", 1.0, SUN_RGB), ("moon", 0.5, MOON_RGB), ("storm", 0.55, STORM_RGB)):
			r = sun_ratio(tex, "structure", strength=st)
			a = rgba.copy()
			a[..., :3] = apply(rgba[..., :3], r, rgb / (rgb @ np.array([0.299, 0.587, 0.114])))
			row.append(grey_bg(a))
			s = stats(rgba, r)
			lines.append("%-8s %-5s strength %.2f: mean brightness %+.2f %%, ratio %.3f..%.3f" % (b, lab, st, 100 * s["mean_change"], s["rmin"], s["rmax"]))
		tiles.append(to_img(np.concatenate(row, axis=1), 3))
	W = max(t.width for t in tiles)
	o = Image.new("RGB", (W, sum(t.height + 4 for t in tiles) + 16), (24, 24, 24))
	y = 16
	for t in tiles:
		o.paste(t, (0, y))
		y += t.height + 4
	ImageDraw.Draw(o).text((4, 2), "today | sun, neutral daylight | full moon (weaker, cooler) | full storm (weaker, bluer)", fill=(230, 230, 230))
	o.save(os.path.join(OUT, "conditions.png"))


def smudges(lines):
	"""Craters and scorch marks (SMUDGE.MATP, ground-axes normals): a dent must darken on the sun's side of its
	rim's inner wall and brighten on the far wall, never the reverse."""
	pk = read_pack(os.path.join(ROOT, "MatMaps", "SMUDGE.MATP"))
	tiles = []
	for nm in ("CRATER01.TEM", "CRATER04.TEM", "CRATER08.TEM", "BURNT01.TEM", "BURNT05.TEM"):
		ld = load_frame("smudges", nm, 0)
		if ld is None:
			continue
		rgba, meta = ld
		W, H = meta["canvas"]
		tex = pack_frame(pk, nm, 0, W, H)
		if tex is None:
			continue
		r = sun_ratio(tex, "smudge")
		s = stats(rgba, r)
		a = rgba[..., 3] > 0.06
		ys, xs = np.nonzero(a)
		cx = xs.mean()
		left = a & (np.arange(W)[None, :] < cx)
		right = a & (np.arange(W)[None, :] >= cx)
		lines.append("%-12s mean brightness %+.2f %%, ratio %.3f..%.3f; left half mean ratio %.3f, right half %.3f" % (
			nm[:-4], 100 * s["mean_change"], s["rmin"], s["rmax"], r[left].mean(), r[right].mean()))
		tiles.append(strip(rgba, r, nm[:-4] + " (smudge)", scale=4))
	if tiles:
		W = max(t.width for t in tiles)
		o = Image.new("RGB", (W, sum(t.height + 4 for t in tiles)), (24, 24, 24))
		y = 0
		for t in tiles:
			o.paste(t, (0, y))
			y += t.height + 4
		o.save(os.path.join(OUT, "smudges.png"))


def facing_test(uni, lines):
	"""Titan (MMCH): the first frame of each of its 8 facings (the walk cycle's first frame), its shadow frame,
	and where the sun lights it: the ratio-weighted centroid of the lit texels against the shadow's centroid."""
	meta = json.load(open(os.path.join(GFX, "units", "MMCH", "MMCH.SHP", "meta.json")))
	half = meta["frame_count"] // 2
	tiles = []
	for f in range(8):
		i = FACING_FRAME0 + f * FACING_STEP
		ld = load_frame("units", "MMCH.SHP", i)
		if ld is None:
			continue
		rgba, _m = ld
		W, H = _m["canvas"]
		tex = pack_frame(uni, "MMCH.SHP", i, W, H)
		if tex is None:
			continue
		r = sun_ratio(tex, "unit")
		sh = load_frame("units", "MMCH.SHP", i + half)
		a = rgba[..., 3] > 0.06
		ys, xs = np.nonzero(a)
		lit = a & (r > 1.005)
		dark = a & (r < 0.995)
		lx = xs.mean() if not lit.any() else np.nonzero(lit)[1].mean()
		dx = xs.mean() if not dark.any() else np.nonzero(dark)[1].mean()
		line = "MMCH frame %3d: lit texels' mean x %.1f, darkened texels' mean x %.1f (lit side %s)" % (i, lx, dx, "left" if lx < dx else "right")
		if sh is not None:
			sa = sh[0][..., 3] > 0.06
			if sa.any():
				sy, sx = np.nonzero(sa & ~a)
				if len(sx):
					line += "; shadow beyond the body: mean x %.1f vs body %.1f (%s)" % (sx.mean(), xs.mean(), "right" if sx.mean() > xs.mean() else "left")
		lines.append(line)
		after = rgba.copy()
		after[..., :3] = apply(rgba[..., :3], r)
		bg = grey_bg(after)
		if sh is not None:
			sa = sh[0][..., 3] > 0.06
			bg = np.where((sa & ~a)[..., None], bg * 0.55, bg)
		tiles.append(to_img(np.concatenate([grey_bg(rgba), bg, np.dstack([np.where(a, np.clip(0.5 + 4 * (r - 1), 0, 1), 0.2)] * 3)], axis=0), 3))
	if tiles:
		W = sum(t.width + 4 for t in tiles)
		o = Image.new("RGB", (W, tiles[0].height + 16), (24, 24, 24))
		x = 0
		for t in tiles:
			o.paste(t, (x, 16))
			x += t.width + 4
		ImageDraw.Draw(o).text((4, 2), "Titan, 8 facings: today / sun shading with its painted shadow / ratio x4 (light from the left, shadow to the right)", fill=(230, 230, 230))
		o.save(os.path.join(OUT, "facings_titan.png"))


def convex_hull(pts):
	p = sorted({(float(a), float(b)) for a, b in pts})
	def half(seq):
		h = []
		for q in seq:
			while len(h) >= 2 and (h[-1][0] - h[-2][0]) * (q[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (q[0] - h[-2][0]) <= 0:
				h.pop()
			h.append(q)
		return h
	lo, hi = half(p), half(p[::-1])
	return lo[:-1] + hi[:-1]


def voxel_facing_test(lines):
	"""A box standing on the ground at 8 facings: its faces' world normals through the view basis, lit by the
	sun as the voxel table lights them (voxlib.cpp Precalculate_Normal_Lookup), drawn as an iso box with the
	sun's ground shadow. The lit faces stay on the sun's world side at every facing."""
	ex = np.array([0.70710678, -0.70710678, 0.0])
	fwd = np.array([0.70710678, 0.70710678, 0.0])
	up = np.array([0.0, 0.0, 1.0])
	ey = -math.sin(VIEW_ELEV) * fwd + math.cos(VIEW_ELEV) * up
	ez = math.cos(VIEW_ELEV) * fwd + math.sin(VIEW_ELEV) * up
	sun_cell = SUN_VIEW[0] * ex + SUN_VIEW[1] * ey + SUN_VIEW[2] * ez
	def shade(nv):
		up_v = np.array([0.0, math.cos(VIEW_ELEV), math.sin(VIEW_ELEV)])
		diffuse = max((nv @ SUN_VIEW + 0.30) / 1.30, 0.0)
		amb = 0.24 * (1.0 + 0.35 * (nv @ up_v))
		return (amb + (1.0 - amb) * diffuse) * 1.06
	S = 120
	o = Image.new("RGB", (S * 8, S + 18), (70, 96, 60))
	dr = ImageDraw.Draw(o)
	dr.text((4, 2), "Voxel-lit box, 8 facings (cell X right-down, cell Y left-down): sun from cell (%.2f, %.2f, %.2f)" % tuple(sun_cell), fill=(240, 240, 240))
	def proj(p):
		return np.array([(p[0] - p[1]) * 0.70710678, (p[0] + p[1]) * 0.70710678 * math.sin(VIEW_ELEV) - p[2] * math.cos(VIEW_ELEV)])
	for f in range(8):
		a = f * math.pi / 4.0 + 0.3
		c, s = math.cos(a), math.sin(a)
		R = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])
		hx, hy, hz = 0.9, 0.45, 0.6
		corners = np.array([[sx * hx, sy * hy, sz * hz] for sx in (-1, 1) for sy in (-1, 1) for sz in (0, 1)])
		wc = corners @ R.T
		ox = f * S + S / 2
		oy = S * 0.62 + 18
		# Shadow: the box's corners pushed along the ground away from the sun, by height / tan(elevation).
		g = -sun_cell[:2] / np.linalg.norm(sun_cell[:2])
		tl = 1.0 / math.tan(math.asin(sun_cell[2]))
		pts = []
		for p in wc:
			q = p.copy()
			q[:2] += g * p[2] * tl * 0.5
			q[2] = 0.0
			pts.append(proj(q) * 30 + [ox, oy])
		dr.polygon(convex_hull(pts), fill=(40, 58, 36))
		faces = [((0, 1, 3, 2), np.array([-1, 0, 0])), ((4, 5, 7, 6), np.array([1, 0, 0])), ((0, 1, 5, 4), np.array([0, -1, 0])),
			((2, 3, 7, 6), np.array([0, 1, 0])), ((1, 3, 7, 5), np.array([0, 0, 1]))]
		idx = {}
		k = 0
		for sx in (-1, 1):
			for sy in (-1, 1):
				for sz in (0, 1):
					idx[(sx, sy, sz)] = k
					k += 1
		quads = [([(-1, -1, 0), (-1, 1, 0), (-1, 1, 1), (-1, -1, 1)], [-1, 0, 0]), ([(1, -1, 0), (1, 1, 0), (1, 1, 1), (1, -1, 1)], [1, 0, 0]),
			([(-1, -1, 0), (1, -1, 0), (1, -1, 1), (-1, -1, 1)], [0, -1, 0]), ([(-1, 1, 0), (1, 1, 0), (1, 1, 1), (-1, 1, 1)], [0, 1, 0]),
			([(-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)], [0, 0, 1])]
		draw = []
		for q, n in quads:
			nw = R @ np.array(n, float)
			nv = np.array([nw @ ex, nw @ ey, nw @ ez])
			if nv[2] <= 0.02:
				continue
			v = shade(nv)
			col = tuple(int(min(255, 150 * v)) for _ in range(3))
			pp = [tuple(proj(wc[idx[c]]) * 30 + [ox, oy]) for c in q]
			depth = np.mean([wc[idx[c]] @ ez for c in q])
			draw.append((depth, pp, col, nw))
		for _dpt, pp, col, nw in sorted(draw, key=lambda t: t[0]):
			dr.polygon(pp, fill=col, outline=(20, 20, 20))
		lit = max(draw, key=lambda t: t[2][0])
		lines.append("voxel box facing %d: brightest visible face's world normal (%.2f, %.2f, %.2f), sun.normal %.2f" % (
			f, lit[3][0], lit[3][1], lit[3][2], lit[3] @ sun_cell))
	o.save(os.path.join(OUT, "facings_voxel_box.png"))


if __name__ == "__main__":
	main()

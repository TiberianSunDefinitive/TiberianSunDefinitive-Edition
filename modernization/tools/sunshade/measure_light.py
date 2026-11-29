"""Measure the light painted into the building art (b26-matmaps-sun, docs/gpu_material_maps.md section 14).

Three independent estimates, all in the voxel view's screen frame (x right, y up the screen, z toward the
viewer):
  1. Painted shading: per-pixel luminance (house colour excluded, normalised by each sprite's mean) regressed
     on the silhouette dome normal (the luminance-free half of the baked normal), pooled over every building
     body frame; and the same against the baked normal from STRUCT.MATP.
  2. Painted shadows: the shadow frame (second half of the frames) against its body frame; the shadow's
     centroid offset, in screen pixels and as a ground direction.
  3. The engine's voxel light (_voxel.h Set_Voxel_Light_Angle with DefaultLightAngle 45 degrees, in view
     space after Get_Isometric_View_Matrix): (-cos 45, 0, sin 45).

usage: py measure_light.py [--limit N]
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
import argparse
import glob
import json
import math
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\matbake'))
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\graphics'))
from matbake import read_pack  # noqa: E402
from infer_normals import box_blur_2d  # noqa: E402

GFX = (_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics\\buildings')
PACK = r"c:\Westwood\SUN\MatMaps\STRUCT.MATP"
ELEV = math.radians(30.0)		# The voxel view's elevation (Rotate_X(-60)): screen up = cos 30 up - sin 30 forward.


def view_to_cell(v):
	"""View frame (x right, y up the screen, z toward the viewer) to cell axes (X, Y, height)."""
	ex = np.array([0.70710678, -0.70710678, 0.0])
	fwd = np.array([0.70710678, 0.70710678, 0.0])
	up = np.array([0.0, 0.0, 1.0])
	ey = -math.sin(ELEV) * fwd + math.cos(ELEV) * up
	ez = math.cos(ELEV) * fwd + math.sin(ELEV) * up
	return v[0] * ex + v[1] * ey + v[2] * ez


def dome_normal(mask, strength=3.0):
	m = mask.astype(np.float32)
	dome = m.copy()
	for _ in range(4):
		dome = box_blur_2d(dome, 1) * m
	if dome.max() > 1e-5:
		dome = np.sqrt(np.clip(dome / dome.max(), 0.0, 1.0))
	p = np.pad(dome, 1, mode="edge")
	dx = (p[:-2, 2:] + 2 * p[1:-1, 2:] + p[2:, 2:]) - (p[:-2, :-2] + 2 * p[1:-1, :-2] + p[2:, :-2])
	dy = (p[2:, :-2] + 2 * p[2:, 1:-1] + p[2:, 2:]) - (p[:-2, :-2] + 2 * p[:-2, 1:-1] + p[:-2, 2:])
	nx, ny = -dx * 0.125 * strength, dy * 0.125 * strength
	inv = 1.0 / np.sqrt(nx * nx + ny * ny + 1.0)
	return np.dstack([nx * inv, ny * inv, inv])


def placed(sdir, fr, W, H):
	c = Image.new("RGBA", (W, H), (0, 0, 0, 0))
	c.alpha_composite(Image.open(os.path.join(sdir, "frame_%04d.png" % fr["i"])).convert("RGBA"), (fr["x"], fr["y"]))
	m = np.zeros((H, W), bool)
	mp = os.path.join(sdir, "frame_%04d_mask.png" % fr["i"])
	if os.path.exists(mp):
		mm = np.asarray(Image.open(mp).convert("L")) > 0
		m[fr["y"]:fr["y"] + mm.shape[0], fr["x"]:fr["x"] + mm.shape[1]] = mm
	return np.asarray(c), m


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument("--limit", type=int, default=0)
	args = ap.parse_args()
	pack = read_pack(PACK)
	rows_d, rows_b, ys = [], [], []
	per_sprite = []
	shadows = []
	metas = sorted(glob.glob(os.path.join(GFX, "*", "*.SHP", "meta.json")))
	if args.limit:
		metas = metas[:args.limit]
	for mp in metas:
		d = json.load(open(mp))
		name = os.path.splitext(d["name"])[0].upper()
		if name.endswith("MK") or name.startswith(("ABAN", "CACRSH", "CTCRSH")):
			continue
		sdir = os.path.dirname(mp)
		W, H = d["canvas"]
		fr = {f["i"]: f for f in d["frames"]}
		if 0 not in fr or fr[0].get("w", 0) <= 0:
			continue
		art, house = placed(sdir, fr[0], W, H)
		opaque = art[..., 3] > 16
		if opaque.sum() < 300:
			continue
		rgb = art[..., :3].astype(np.float32) / 255.0
		lum = rgb @ np.array([0.299, 0.587, 0.114], np.float32)
		use = opaque & ~house & (lum > 0.03)
		# Away from the outermost ring, whose dome slope is steepest and whose art is outline.
		inner = box_blur_2d(opaque.astype(np.float32), 1) > 0.99
		use &= inner
		if use.sum() < 200:
			continue
		ln = lum / lum[use].mean()
		dn = dome_normal(opaque)
		rows_d.append(dn[use])
		ys.append(ln[use])
		ent = pack.get(d["name"].upper()) or pack.get(name)
		if ent is not None and ent["frames"] and ent["frames"][0] is not None:
			x, y, t = ent["frames"][0]
			bn = np.zeros((H, W, 3), np.float32)
			bn[..., 2] = 1.0
			h, w = t.shape[:2]
			nxy = (t[..., :2].astype(np.float32) - 128.0) / 127.0
			nz = np.sqrt(np.clip(1.0 - (nxy ** 2).sum(-1), 0.0, 1.0))
			bn[y:y + h, x:x + w] = np.dstack([nxy, nz])
			rows_b.append((bn[use], ln[use]))
		# Per sprite (dome): screen-plane direction of the painted light.
		A = np.column_stack([np.ones(use.sum()), dn[use][:, 0], dn[use][:, 1]])
		coef, *_ = np.linalg.lstsq(A, ln[use], rcond=None)
		per_sprite.append((name, coef[1], coef[2]))
		# Shadow frame: the second half's first frame.
		fc = d["frame_count"]
		if fc >= 2 and fc % 2 == 0 and (fc // 2) in fr and fr[fc // 2].get("w", 0) > 0:
			sh, _ = placed(sdir, fr[fc // 2], W, H)
			sm = sh[..., 3] > 16
			if sm.sum() > 20 and len(np.unique(sh[..., :3][sm].reshape(-1, 3), axis=0)) <= 2:
				by, bx = np.nonzero(opaque)
				sy, sx = np.nonzero(sm)
				# The far end of the shadow (5 % of its pixels farthest from the body's foot centre).
				foot = np.array([bx.mean(), by.max() - 0.25 * (by.max() - by.min())])
				dd = np.hypot(sx - foot[0], sy - foot[1])
				far = dd >= np.percentile(dd, 95)
				shadows.append((name, sx.mean() - bx.mean(), sy.mean() - by.mean(), sx[far].mean() - foot[0], sy[far].mean() - foot[1]))

	X = np.vstack(rows_d)
	Y = np.concatenate(ys)
	A = np.column_stack([np.ones(len(Y)), X[:, 0], X[:, 1], X[:, 2]])
	coef, *_ = np.linalg.lstsq(A, Y, rcond=None)
	print("sprites used: %d, pixels: %d" % (len(rows_d), len(Y)))
	print("dome regression lum/mean = %.3f + %.3f nx + %.3f ny + %.3f nz" % tuple(coef))
	bxy = np.array(coef[1:3])
	print("  painted light, screen plane: (%.3f, %.3f), azimuth %.1f deg (0 = right, 90 = up the screen)" % (
		bxy[0] / np.linalg.norm(bxy), bxy[1] / np.linalg.norm(bxy), math.degrees(math.atan2(bxy[1], bxy[0]))))
	ang = np.array([math.degrees(math.atan2(b, a)) for _n, a, b in per_sprite])
	vec = np.array([[a, b] for _n, a, b in per_sprite])
	lefts = (vec[:, 0] < 0).mean()
	print("  per sprite: %d sprites, median azimuth %.1f deg, share lit from the left %.2f, from below the screen centre line %.2f" % (
		len(ang), float(np.median(ang)), lefts, (vec[:, 1] < 0).mean()))
	if rows_b:
		Xb = np.vstack([r[0] for r in rows_b])
		Yb = np.concatenate([r[1] for r in rows_b])
		Ab = np.column_stack([np.ones(len(Yb)), Xb[:, 0], Xb[:, 1]])
		cb, *_ = np.linalg.lstsq(Ab, Yb, rcond=None)
		nb = np.linalg.norm(cb[1:])
		print("baked-normal regression lum/mean = %.3f + %.3f nx + %.3f ny; screen azimuth %.1f deg; mean n = (%.3f, %.3f, %.3f)" % (
			cb[0], cb[1], cb[2], math.degrees(math.atan2(cb[2], cb[1])), Xb[:, 0].mean(), Xb[:, 1].mean(), Xb[:, 2].mean()))
		# Painted response by quadrant of the baked normal (how much brighter the left-facing texels are).
		for lab, sel in (("n.x < -0.2", Xb[:, 0] < -0.2), ("n.x > 0.2", Xb[:, 0] > 0.2), ("n.y > 0.2", Xb[:, 1] > 0.2), ("n.y < -0.2", Xb[:, 1] < -0.2)):
			print("  mean lum/mean where %s: %.3f (%d px)" % (lab, Yb[sel].mean(), sel.sum()))
	if shadows:
		s = np.array([r[1:] for r in shadows])
		far = s[:, 2:4]
		g = np.column_stack([far[:, 0], 2.0 * far[:, 1]])		# Screen to ground (a screen row is two ground units).
		gm = np.median(g / np.linalg.norm(g, axis=1, keepdims=True), axis=0)
		print("shadows: %d frames; centroid offset median (%.1f, %.1f) px; far end from the foot median (%.1f, %.1f) px" % (
			len(s), np.median(s[:, 0]), np.median(s[:, 1]), np.median(far[:, 0]), np.median(far[:, 1])))
		print("  share falling to the screen right %.2f; ground direction of the shadow (x right, y toward the viewer) (%.3f, %.3f)" % (
			(far[:, 0] > 0).mean(), gm[0] / np.linalg.norm(gm), gm[1] / np.linalg.norm(gm)))
	vl = np.array([-math.cos(math.radians(45)), 0.0, math.sin(math.radians(45))])
	c = view_to_cell(vl)
	gx = (c[0] - c[1]) * 0.70710678
	gy = (c[0] + c[1]) * 0.70710678
	print("voxel light (view) (%.3f, %.3f, %.3f) = cell (%.3f, %.3f, %.3f); ground (x right, y toward viewer, up) (%.3f, %.3f, %.3f); elevation %.1f deg" % (
		vl[0], vl[1], vl[2], c[0], c[1], c[2], gx, gy, c[2], math.degrees(math.asin(c[2]))))
	print("  its shadow on the ground points (%.3f, %.3f) (x right, y toward viewer); on screen (%.3f, %.3f) (x right, y down)" % (
		-gx / math.hypot(gx, gy), -gy / math.hypot(gx, gy), -gx, -gy * 0.5))


if __name__ == "__main__":
	main()

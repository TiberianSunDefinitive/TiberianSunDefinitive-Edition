"""Proof sheets, animated GIFs and a check list for a completed unit.

usage: py -I preview.py <UNIT>
  Reads out/<IMAGE>/ (complete_frames.py output) and the unit's original SHP. Writes out/<IMAGE>/preview/:
    proof_<Entry>.png   per sequence block: rows = facings, each frame as three tiles
                        (original 1x, new 1x, both enlarged 4x without smoothing; new 4x as drawn)
    walk.gif, fire.gif, die.gif and *_x3.gif   original (top) and new (bottom) on clear terrain, game scale
    checks.json, checks.md                     frame count, foot-anchor drift, accent coverage, silhouette overlap
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import infantry_lib as L  # noqa: E402

TILE = L.GFX + "/terrain_tiles/CLEAR01/CLEAR01.TEM/tile_000.png"
GAP = 4


def ground(w, h):
    t = Image.open(TILE).convert("RGBA")
    g = Image.new("RGBA", (w, h), (70, 84, 46, 255))
    for yy in range(-1, h // 12 + 2):
        for xx in range(-1, w // 48 + 2):
            g.paste(t, (xx * 48 + (yy % 2) * 24, yy * 12), t)
    return g


def load_new(root, img, s, scale):
    p = "%s/frames%s/%s_%03d%s.png" % (root, "4x" if scale == 4 else "", img, s, "_4x" if scale == 4 else "")
    return np.array(Image.open(p).convert("RGBA")) if os.path.exists(p) else None


def shadow_1x(body):
    """Hard shadow the importer derives (tc_import.cpp MakeShadow1x)."""
    import tc32_write
    return tc32_write.make_shadow_1x(body)


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: py -I preview.py <UNIT>")
    info = L.unit_info(sys.argv[1])
    img = info["image"]
    root = L.OUT + "/" + img
    pdir = root + "/preview"
    os.makedirs(pdir, exist_ok=True)
    grid = json.load(open(L.TOOL + "/inputs/%s/grid.json" % img))
    W, H = info["canvas"]
    nbody = info["frame_count"] // 2
    _, _, orig = L.read_shp(info["sprite"])
    pink = L.pink_ramp()
    crop = grid["crop_1x"]
    sx, sy, size = crop["x"], crop["y"], crop["size"]

    def orig1(s):
        return L.shp_frame_rgba(W, H, orig[s], remap=pink)

    def crop1(a, scale):
        return L.crop_canvas(a, sx, sy, size, scale) if a is not None else None

    # ---------------- proof sheets
    seq = info["sequence"]
    done_blocks = set()
    proofs = []
    for entry, (start, count, jump, facing) in seq.items():
        if count <= 0 or start >= nbody or (start, count, jump) in done_blocks:
            continue
        done_blocks.add((start, count, jump))
        nf = 8 if jump else 1
        T = size * 4
        cw = 3 * T + 2 * GAP
        sheet = Image.new("RGB", (count * (cw + 3 * GAP) + GAP, nf * (T + GAP) + GAP + 14), (40, 40, 48))
        d = ImageDraw.Draw(sheet)
        d.text((GAP, 1), "%s %d,%d,%d   tiles: original 1x | new 1x | new 4x" % (entry, start, count, jump), fill=(220, 220, 220))
        for f in range(nf):
            for k in range(count):
                s = start + f * jump + k
                x = GAP + k * (cw + 3 * GAP)
                y = 14 + GAP + f * (T + GAP)
                tiles = [crop1(orig1(s), 1), crop1(load_new(root, img, s, 1), 1), crop1(load_new(root, img, s, 4), 4)]
                for n, t in enumerate(tiles):
                    bg = Image.new("RGB", (T, T), L.BG)
                    if t is not None:
                        ti = Image.fromarray(t, "RGBA")
                        if ti.size[0] != T:
                            ti = ti.resize((T, T), Image.NEAREST)
                        bg.paste(ti, (0, 0), ti)
                    sheet.paste(bg, (x + n * (T + GAP), y))
        p = "%s/proof_%s.png" % (pdir, entry)
        sheet.save(p)
        proofs.append(p)

    # ---------------- GIFs at game scale on terrain
    def anim(name, blocks, fps_ms=100):
        cells = []
        for (start, count, jump, nf) in blocks:
            for f in range(nf):
                cells.append([start + f * jump + k for k in range(count)])
        if not cells:
            return None
        n = max(len(c) for c in cells)
        cwid = size + 6
        Wd, Hd = cwid * len(cells) + 6, 2 * (size + 6) + 6
        gr = ground(Wd, Hd)
        frames = []
        for t in range(n):
            fr = gr.copy()
            for ci, c in enumerate(cells):
                s = c[t % len(c)]
                for row, a in enumerate((orig1(s), load_new(root, img, s, 1))):
                    if a is None:
                        continue
                    if row == 0:
                        shp = orig[s + nbody]
                        sh = L.shp_frame_rgba(W, H, shp, shadow=True)
                    else:
                        m = shadow_1x(a)
                        sh = np.zeros((H, W, 4), np.uint8)
                        sh[m, 3] = 128
                    ox, oy = 6 + ci * cwid - sx, 6 + row * (size + 6) - sy
                    shi = Image.fromarray(sh, "RGBA")
                    ai = Image.fromarray(a, "RGBA")
                    fr.paste(Image.new("RGBA", shi.size, (0, 0, 0, 255)), (ox, oy), shi)
                    fr.paste(ai, (ox, oy), ai)
            frames.append(fr.convert("RGB"))
        p = "%s/%s.gif" % (pdir, name)
        frames[0].save(p, save_all=True, append_images=frames[1:], duration=fps_ms, loop=0)
        big = [f.resize((f.width * 3, f.height * 3), Image.NEAREST) for f in frames]
        big[0].save("%s/%s_x3.gif" % (pdir, name), save_all=True, append_images=big[1:], duration=fps_ms, loop=0)
        return p

    def blk(entry):
        if entry not in seq:
            return []
        start, count, jump, _ = seq[entry]
        if count <= 0 or start >= nbody:
            return []
        return [(start, count, jump, 8 if jump else 1)]

    gifs = [anim("walk", blk("Walk")), anim("fire", blk("FireUp") + (blk("FireProne") if seq.get("FireProne") != seq.get("FireUp") else [])),
            anim("die", blk("Die1") + blk("Die2"), 90)]
    if "Fly" in seq:
        gifs.append(anim("fly", blk("Fly") + blk("Hover")))

    # ---------------- checks
    tc = {}
    for S in (1, 4):
        p = "%s/%s_%dx.TC32" % (root, img, S)
        if os.path.exists(p):
            import tc32_read
            h, fr, notes = tc32_read.check(p, root + "/%s.SHP" % img)
            tc[S] = dict(frames=h["count"], present=sum(1 for f in fr if f["flags"] & 1), notes=notes)
    _, _, newshp = L.read_shp(root + "/%s.SHP" % img)
    block_of = {}
    for entry, (start, count, jump, facing) in seq.items():
        if count <= 0:
            continue
        for f in range(8 if jump else 1):
            for k in range(count):
                block_of.setdefault(start + f * jump + k, (entry, start + f * jump))
    per = []
    feet = {}
    for s in range(nbody):
        n1 = load_new(root, img, s, 1)
        if n1 is None:
            continue
        n4 = load_new(root, img, s, 4)
        o = L.shp_frame_rgba(W, H, orig[s])
        fo, fn = L.foot_anchor(o, 1), L.foot_anchor(n1, 1)
        feet[s] = fn
        drift = None if (fo is None or fn is None) else [round(fn[0] - fo[0], 2), round(fn[1] - fo[1], 2)]
        entry, first = block_of.get(s, ("unused", s))
        f0 = feet.get(first)
        jit = None if (f0 is None or fn is None) else round(max(abs(fn[0] - f0[0]), abs(fn[1] - f0[1])), 2)
        op4, acc4, _ = L.classes(n4)
        per.append(dict(slot=s, block=entry, drift=drift, jitter=jit, iou=round(L.silhouette_iou(n1, o), 3),
                        accent_pct=round(100.0 * acc4.sum() / max(1, op4.sum()), 2), px4=int(op4.sum())))
    by_block = {}
    for p in per:
        b = by_block.setdefault(p["block"], dict(drift=[], jitter=[], iou=[]))
        if p["drift"]:
            b["drift"].append(max(abs(p["drift"][0]), abs(p["drift"][1])))
        if p["jitter"] is not None:
            b["jitter"].append(p["jitter"])
        b["iou"].append(p["iou"])
    summary = {k: dict(drift_max=round(max(v["drift"]), 2) if v["drift"] else None,
                       drift_mean=round(float(np.mean(v["drift"])), 2) if v["drift"] else None,
                       jitter_max=round(max(v["jitter"]), 2) if v["jitter"] else None,
                       iou_mean=round(float(np.mean(v["iou"])), 3)) for k, v in by_block.items()}
    ious = [p["iou"] for p in per]
    acc = [p["accent_pct"] for p in per]
    no_acc = [p["slot"] for p in per if p["accent_pct"] == 0]
    checks = dict(
        unit=info["type"], image=img,
        frame_count=dict(original=info["frame_count"], new_shp=len(newshp), tc32_1x=tc.get(1), tc32_4x=tc.get(4),
                         ok=len(newshp) == info["frame_count"] and all(v["frames"] == info["frame_count"] for v in tc.values())),
        blocks=summary,
        accent=dict(mean_pct=round(float(np.mean(acc)), 2) if acc else 0, frames_without=no_acc),
        silhouette_iou=dict(mean=round(float(np.mean(ious)), 3) if ious else None, min=min(ious) if ious else None,
                            worst=sorted(per, key=lambda p: p["iou"])[:10]),
        per_frame=per, proofs=proofs, gifs=[g for g in gifs if g])
    json.dump(checks, open(pdir + "/checks.json", "w"), indent=1)
    md = ["# %s check list" % img, "",
          "- Frame count: original %d, new SHP %d, TC32 4x %s, TC32 1x %s: %s" % (
              info["frame_count"], len(newshp), tc.get(4, {}).get("frames"), tc.get(1, {}).get("frames"),
              "match" if checks["frame_count"]["ok"] else "MISMATCH"),
          "- TC32 frames present (4x): %s of %s; the rest draw the SHP frame" % (tc.get(4, {}).get("present"), info["frame_count"]),
          "- Accent (house colour) share of opaque 4x pixels: mean %s%%; frames without accent: %s" % (
              checks["accent"]["mean_pct"], compact(no_acc) or "none"),
          "- Silhouette overlap (IoU) with the original at 1x: mean %s, min %s; worst: %s" % (
              checks["silhouette_iou"]["mean"], checks["silhouette_iou"]["min"],
              ", ".join("%d (%.2f)" % (p["slot"], p["iou"]) for p in checks["silhouette_iou"]["worst"])),
          "", "Foot anchor per block, game pixels. Drift: new frame against the original frame in the same slot "
          "(lowest pixel row and mean x of the bottom 1.5 pixels; in prone and death poses it follows the pose, so only "
          "standing blocks should be near 0). Jitter: new frame against the first new frame of its facing in the block.", "",
          "| Block | Drift max | Drift mean | Jitter max | IoU mean |", "|---|---|---|---|---|"]
    for k, v in summary.items():
        md.append("| %s | %s | %s | %s | %s |" % (k, v["drift_max"], v["drift_mean"], v["jitter_max"], v["iou_mean"]))
    md += ["", "Per-frame values are in checks.json. Proof sheets: " + ", ".join(os.path.basename(p) for p in proofs) + ".",
           "GIFs (original above, new below, game scale; _x3 enlarged): " + ", ".join(os.path.basename(g) for g in gifs if g) + "."]
    open(pdir + "/checks.md", "w", encoding="utf-8", newline="\n").write("\n".join(md) + "\n")
    print("\n".join(md))


def compact(nums):
    out = []
    for n in nums:
        if out and n == out[-1][1] + 1:
            out[-1][1] = n
        else:
            out.append([n, n])
    return ", ".join("%d" % a if a == b else "%d-%d" % (a, b) for a, b in out)


if __name__ == "__main__":
    main()

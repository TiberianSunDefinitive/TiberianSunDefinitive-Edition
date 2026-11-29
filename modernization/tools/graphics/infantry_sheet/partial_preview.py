"""Animation previews from a PARTIAL key set (part 1 only: facings 0-3 of each row).

usage: py -I partial_preview.py <UNIT>      (MEDIC or E3)

Does not touch out/<UNIT>/frames*, the SHP or the TC32 files; complete_frames.py and preview.py are not
changed and are only imported for their frame builders (run30, strip_flash_clean, original_flash_frames,
E1.make_idle_frame). Reads out/<UNIT>/keys/ and writes proofs/<UNIT>_part1_preview_*.gif and
proofs/<UNIT>_part1_preview_sheet.png, plus proofs/<UNIT>_part1_preview_metrics.txt.

Why a separate script: complete_frames.py needs a full Ready row (it exits otherwise), fills missing
facings 4-7 by mirroring or by copying the nearest facing, and writes a whole SHP/TC32 set. Here only what
is really drawn or really derived is shown, each facing 0-3 on its own and the mirrored facings 5-7 as a
separate, labelled set. Facing 4 (down) has no mirror and is never shown.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, HERE + "/e1_port")
import infantry_lib as L  # noqa: E402
import complete_e1_frames as E1  # noqa: E402
import complete_frames as CF  # noqa: E402

BG = L.BG
FLIP = Image.FLIP_LEFT_RIGHT
MIRROR_OF = {5: 3, 6: 2, 7: 1}  # mirrored facing -> drawn facing
FACING_NAME = ["0 up", "1 up-left", "2 left", "3 down-left", "4 down", "5 down-right", "6 right", "7 up-right"]


def keyimg(keydir, slot):
    p = "%s/%03d_4x.png" % (keydir, slot)
    return Image.open(p).convert("RGBA") if os.path.exists(p) else None


def to1x(im4):
    return Image.fromarray(L.downsample_4x_to_1x(np.array(im4.convert("RGBA"))), "RGBA")


def on_bg(im, scale=1):
    b = Image.new("RGBA", im.size, BG + (255,))
    b.alpha_composite(im)
    b = b.convert("RGB")
    return b.resize((b.width * scale, b.height * scale), Image.NEAREST) if scale != 1 else b


def metrics(frames):
    """foot row, centre x of the lowest 6 rows and of the whole body, per frame (4x texels)."""
    out = []
    for im in frames:
        a = np.array(im)[..., 3] > 0
        ys, xs = np.nonzero(a)
        foot = ys.max()
        low = xs[ys >= foot - 8]
        out.append((int(foot), float(low.mean()), float(xs.mean())))
    return out


def main():
    unit = sys.argv[1]
    info = L.unit_info(unit)
    img = info["image"]
    grid = json.load(open(L.TOOL + "/inputs/%s/grid.json" % img))
    W, H = grid["canvas"]
    E1.W1, E1.H1, E1.W4, E1.H4 = W, H, W * 4, H * 4
    keydir = "%s/%s/keys" % (L.OUT, img)
    proofs = HERE + "/proofs"
    os.makedirs(proofs, exist_ok=True)
    seq = info["sequence"]
    rows = {r["row"]: r for r in grid["rows"]}

    ready = [keyimg(keydir, rows["ready"]["slots"][f]) for f in range(4)]
    assert all(r is not None for r in ready), "Ready keys 0-3 missing"

    # animations: name -> list of (label, facing_note, [(frame image 4x, origin tag)])
    anims = {}      # drawn facings 0-3
    anims_m = {}    # mirrored facings 5-7
    notes = []

    def add(d, name, label, frames):
        d.setdefault(name, []).append((label, frames))

    # ---- standing: the drawn Ready key (one frame) and the pipeline's idle fidget on it
    idle_n = seq.get("Idle1", (0, 16, 0, None))[1] or 16
    for f in range(4):
        add(anims, "stand", "f%d" % f, [(ready[f], "KEY ready")])
        fr = []
        for k in range(idle_n):
            t = k / float(idle_n) * 2 * math.pi
            mid = idle_n // 5 <= k <= idle_n - idle_n // 3
            fr.append((E1.make_idle_frame(ready[f], int(round(2 * math.sin(t))), -1 if mid else 0), "GEN idle"))
        add(anims, "idle", "f%d" % f, fr)
    for m, s in MIRROR_OF.items():
        add(anims_m, "stand", "f%d" % m, [(ready[s].transpose(FLIP), "MIRROR ready f%d" % s)])

    # ---- walking: complete_frames' run cycle warped from Ready, sampled to the block length
    count = seq["Walk"][1]
    cyc = {f: CF.run30(ready[f], f) for f in range(4)}
    for f in range(4):
        add(anims, "walk", "f%d" % f,
            [(cyc[f][int(k * 30 / count) % 30], "GEN walk %d/%d" % (k + 1, count)) for k in range(count)])
    for m, s in MIRROR_OF.items():
        add(anims_m, "walk", "f%d" % m,
            [(cyc[s][int(k * 30 / count) % 30].transpose(FLIP), "MIRROR GEN walk %d/%d" % (k + 1, count))
             for k in range(count)])
    # the drawn walk keys, for comparison only (the pipeline does not use them)
    drawn_walk = [keyimg(keydir, rows["walk"]["slots"][f]) for f in range(4)]
    for f in range(4):
        add(anims, "walkkey", "f%d" % f, [(drawn_walk[f], "KEY walk (unused by pipeline)")])

    # ---- fire (E3 FireUp / FireProne), heal (Medic)
    for entry, rname in (("FireUp", "fireup"), ("FireProne", "fireprone")):
        if rname not in rows:
            continue
        r = rows[rname]
        start, cnt, jump, _ = seq[entry]
        flash_on = CF.original_flash_frames(info, start, cnt, jump)
        keys = [keyimg(keydir, r["slots"][f]) for f in range(4)]
        name = "fire" if rname == "fireup" else "fireprone"
        for f in range(4):
            fr = []
            for k in range(cnt):
                strip = (not flash_on[k]) if flash_on else (k % 2 == 1)
                fr.append((CF.strip_flash_clean(keys[f]) if strip else keys[f],
                           "GEN stripped" if strip else "KEY flash"))
            add(anims, name, "f%d" % f, fr)
        for m, s in MIRROR_OF.items():
            fr = []
            for k in range(cnt):
                strip = (not flash_on[k]) if flash_on else (k % 2 == 1)
                im = CF.strip_flash_clean(keys[s]) if strip else keys[s]
                fr.append((im.transpose(FLIP), "MIRROR " + ("GEN stripped" if strip else "KEY flash")))
            add(anims_m, name, "f%d" % m, fr)
        notes.append("%s flash frames (original sprite): %s" % (entry, [int(x) for x in flash_on] if flash_on else "unreadable"))
    if "special" in rows and info["type"] == "MEDIC" or "special" in rows:
        r = rows["special"]
        heal = [keyimg(keydir, s) for s in r["slots"][:4]]
        if all(h is not None for h in heal):
            # complete_frames' rule for facing-less blocks: slot s shows the last key whose slot <= s.
            # Only slots 292..299 are covered by part 1 (15 frame block, keys at 292,294,296,298).
            fr = []
            for s in range(r["start"], r["slots"][3] + 2):
                best = max(c for c in range(4) if r["slots"][c] <= s)
                fr.append((heal[best], "KEY heal %d" % (best + 1) if s == r["slots"][best] else "HOLD of key %d" % (best + 1)))
            add(anims, "heal", "heal", fr)
            notes.append("heal block has %d frames, part 1 covers the first %d" % (r["count"], len(fr)))

    # ---- metrics
    lines = ["%s part-1 preview metrics (4x texels = 0.25 game px). foot = lowest opaque row, "
             "footx = mean x of the lowest 8 rows, bodyx = mean x of the whole figure." % unit, ""]
    for d, tag in ((anims, "drawn"), (anims_m, "mirrored")):
        for name, lst in d.items():
            for label, frs in lst:
                if len(frs) < 2:
                    continue
                m = metrics([f for f, _ in frs])
                foot = [x[0] for x in m]
                fx = [x[1] for x in m]
                bx = [x[2] for x in m]
                step = [abs(fx[i + 1] - fx[i]) for i in range(len(m) - 1)] + [abs(fx[0] - fx[-1])]
                bstep = [abs(bx[i + 1] - bx[i]) for i in range(len(m) - 1)] + [abs(bx[0] - bx[-1])]
                lines.append("%-9s %-10s %-4s foot range %2d..%2d (%+.1f game px)  footx range %5.1f  max footx step %5.1f  "
                             "max bodyx step %5.1f (incl. loop wrap)" %
                             (tag, name, label, min(foot), max(foot), (max(foot) - min(foot)) / 4.0,
                              max(fx) - min(fx), max(step), max(bstep)))
    lines += [""] + notes
    open("%s/%s_part1_preview_metrics.txt" % (proofs, unit), "w").write("\n".join(lines) + "\n")

    # ---- GIFs: one per animation, facings side by side; 4x (1x frame enlarged x4, nearest) and 1x
    FRAME_MS = {"walk": 90, "idle": 110, "fire": 110, "fireprone": 110, "heal": 160, "stand": 500, "walkkey": 500}

    def write_gif(d, suffix, name):
        lst = d[name]
        n = max(len(fr) for _, fr in lst)
        if n == 1:
            n = 1
        ims1 = [[to1x(im) for im, _ in fr] for _, fr in lst]
        for scale, tag in ((4, "4x"), (1, "1x")):
            cw = W * scale
            pad = 4 * scale if scale > 1 else 2
            lab = 12 if scale > 1 else 0
            wd = len(lst) * (cw + pad) + pad
            ht = H * scale + 2 * pad + lab
            frames = []
            for t in range(max(n, 2)):
                canvas = Image.new("RGB", (wd, ht), BG)
                dr = ImageDraw.Draw(canvas)
                for ci, (label, fr) in enumerate(lst):
                    im = ims1[ci][t % len(fr)]
                    canvas.paste(on_bg(im, scale), (pad + ci * (cw + pad), pad + lab))
                    if lab:
                        dr.text((pad + ci * (cw + pad) + 2, 1), label + ("  " + suffix if suffix else ""), fill=(230, 230, 230))
                frames.append(canvas)
            p = "%s/%s_part1_preview_%s%s_%s.gif" % (proofs, unit, name, ("_" + suffix) if suffix else "", tag)
            frames[0].save(p, save_all=True, append_images=frames[1:], duration=FRAME_MS.get(name, 100), loop=0)
            print(p)

    for name in anims:
        write_gif(anims, "", name)
    for name in anims_m:
        write_gif(anims_m, "mirrored", name)

    # ---- contact sheet: every frame of every preview, rows with labels, 4x frames at 244 px
    cell = W * 4
    lw = 250
    ncols = 8  # longer rows (idle, 15 frames) wrap onto a second line
    rows_out = []  # (label, [(im, tag)], colour)
    order = ["stand", "idle", "walk", "walkkey", "fire", "fireprone", "heal"]
    for d, head in ((anims, "DRAWN FACINGS 0-3"), (anims_m, "MIRRORED FACINGS 5-7 (left-right flip of 3,2,1; weapon is in the wrong hand)")):
        rows_out.append((head, None, None, 0))
        for name in order:
            for label, fr in d.get(name, []):
                col = (40, 55, 40) if d is anims else (60, 40, 40)
                for part in range(0, len(fr), ncols):
                    rows_out.append(("%s %s%s%s" % (name, label, "" if d is anims else " mirrored",
                                                    " (cont.)" if part else ""), fr[part:part + ncols], col, part))
    th = 14
    Wd = lw + ncols * (cell + 6) + 6
    Ht = sum(26 if fr is None else cell + th + 6 for _, fr, _, _ in rows_out) + 6
    sheet = Image.new("RGB", (Wd, Ht), (20, 20, 24))
    dr = ImageDraw.Draw(sheet)
    y = 6
    for label, fr, col, off in rows_out:
        if fr is None:
            dr.text((6, y + 6), label, fill=(255, 220, 120))
            y += 26
            continue
        dr.rectangle([0, y, Wd, y + cell + th + 4], fill=col)
        dr.text((6, y + 6), label, fill=(240, 240, 240))
        for i, (im, tag) in enumerate(fr):
            x = lw + i * (cell + 6)
            sheet.paste(on_bg(im, 1), (x, y + th))
            dr.text((x + 2, y + 1), "%d %s" % (off + i + 1, tag), fill=(255, 255, 255))
        y += cell + th + 6
    sheet.save("%s/%s_part1_preview_sheet.png" % (proofs, unit))
    print("sheet", sheet.size)
    print("\n".join(lines))


if __name__ == "__main__":
    main()

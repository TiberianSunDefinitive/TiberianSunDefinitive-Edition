"""Build a unit's full frame set from its cut key frames and write the true-colour files.

usage: py -I complete_frames.py <UNIT> [--mirror-walk]
  Reads inputs/<IMAGE>/grid.json and out/<IMAGE>/keys/, writes into out/<IMAGE>/:
    frames4x/<IMAGE>_NNN_4x.png, frames/<IMAGE>_NNN.png   every body slot the unit's sequence uses
    <IMAGE>.SHP                                          palette SHP, same frame count as the original
    <IMAGE>_4x.TC32, <IMAGE>_1x.TC32, <IMAGE>_design_ramp.txt
    report.json, report.md                               how each sequence block was filled

Method (complete_e1_frames.py, generalised to any sequence layout):
  Ready: the drawn keys. Walk: the 30-frame run cycle warped from Ready (make_run_cycle_24 and
  make_vertical_run_cycle_24), sampled to the block length; with --mirror-walk facings 3, 6, 7 are
  mirrors of 5, 2, 1 as for E1, otherwise each facing uses its own Ready with mirrored parameters.
  Fire: drawn key with flash on the frames where the original sprite shows a flash, the same key with
  the flash stripped on the others (E1's alternate-frame rule only if the original cannot be read); a second
  drawn key (fireup_kN rows) takes the frames nearest to it. Crawl: drawn key with the E1 bob.
  Down/Up: make_crouch between Ready and Crawl. Idle: make_idle_frame on the Ready of the idle's
  facing. Deaths and other facing-less blocks: the drawn frames, the last one held.
  Jumpjet Fly/Hover/FireFly: drawn key per facing with a 1-2 pixel bob (FireFly flashes where the original does).
  A missing facing key is the mirror of the opposite facing. Slots no sequence entry uses keep the
  original SHP frame and get no TC32 frame, so the engine draws the original there.
"""
import argparse
import json
import math
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, HERE + "/e1_port")
import infantry_lib as L  # noqa: E402
import complete_e1_frames as E1  # noqa: E402
import tc32_write  # noqa: E402

RUN_PARAMS = {  # complete_e1_frames.main(): facing -> (dir_x, dir_y, lean, head_lead, reach_x, reach_y, heel, knee, arm, bounce)
    1: (-1.0, -0.45, 7.5, -2.5, 10.5, 5.5, 5.5, 4.5, 6.0, 2.8),
    2: (-1.0, 0.00, 13.0, -3.5, 14.5, 0.0, 7.0, 5.5, 7.5, 3.0),
    5: (0.88, 0.44, -8.5, 2.5, 11.0, 5.0, 5.5, 5.0, 6.0, 2.8),
}
for _src, _dst in ((5, 3), (2, 6), (1, 7)):
    p = RUN_PARAMS[_src]
    RUN_PARAMS[_dst] = (-p[0], p[1], -p[2], -p[3]) + p[4:]


def strip_flash_clean(im):
    """The frame between two shots: the muzzle flash removed.

    E1's strip_flash took every flash-coloured pixel, which here would also take the Nod light
    infantry's orange visor. A flash-coloured piece counts as a muzzle flash when it has 100 texels
    or more (a visor has 25 to 60) or when more than a quarter of the ring 3 texels outside it is
    transparent (it sits at the barrel tip; the ring skips the dark rim a drawn flash has). Flash
    pieces within 6 texels of a muzzle flash go with it.
    Its warm halo goes with it, thin leftovers next to it are peeled away, and a hole it leaves in
    the body is filled from the surrounding pixels."""
    out = arr(im)
    op, _, fl = L.classes(out)
    if not fl.any():
        return pil(out)
    lab, n = L.label(fl)
    muzzle = np.zeros_like(fl)
    for k in range(1, n + 1):
        comp = lab == k
        ring = L.dilate(comp, 3) & ~L.dilate(comp, 2)
        if comp.sum() >= 100 or (ring.any() and (ring & ~op).sum() > 0.25 * ring.sum()):
            muzzle |= comp
    if muzzle.any():
        muzzle |= fl & L.dilate(muzzle, 6)
    if not muzzle.any():
        return pil(out)
    r, g, b = (out[..., i].astype(int) for i in range(3))
    halo = (r > 145) & (g > 85) & (b < 125) & (r > b + 50) & (g > b + 20)
    warm = (r > b + 25) & (r > 80) & ~((r > 115) & (b > g + 20))
    near = L.dilate(muzzle, 2)
    remove = muzzle | (near & op & (halo | warm))
    out[remove] = 0
    zone = L.dilate(muzzle, 4)
    for _ in range(3):
        op = out[..., 3] > 0
        p = np.pad(op, 1).astype(np.int32)
        nb = sum(p[1 + dy:p.shape[0] - 1 + dy, 1 + dx:p.shape[1] - 1 + dx]
                 for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dy or dx)
        kill = zone & op & (nb < 5)
        if not kill.any():
            break
        out[kill] = 0
    # a flash drawn over the body leaves a hole: fill it from the surrounding body pixels
    op = out[..., 3] > 0
    hole = L.fill_holes(op) & ~op & zone
    for _ in range(12):
        if not hole.any():
            break
        op = out[..., 3] > 0
        acc = np.zeros(out.shape[:2] + (3,), np.int64)
        cnt = np.zeros(out.shape[:2], np.int64)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if not (dy or dx):
                    continue
                sh_op = np.roll(np.roll(op, dy, 0), dx, 1)
                sh_c = np.roll(np.roll(out[..., :3].astype(np.int64), dy, 0), dx, 1)
                acc += sh_c * sh_op[..., None]
                cnt += sh_op
        grow = hole & (cnt >= 3)
        if not grow.any():
            break
        out[grow, :3] = (acc[grow] // cnt[grow][:, None]).astype(np.uint8)
        out[grow, 3] = 255
        hole &= ~grow
    return pil(out)


def original_flash_frames(info, start, count, jump):
    """Which frames of a fire block show the muzzle flash in the unit's original sprite: a frame counts
    when at least half the facings have flash-coloured pixels in it. The new frames keep the drawn flash
    on those frames only, so the shot lands when the original's did (E1 flashes on 1, 3, 5; E3 on 3-5;
    CYBORG on 2-5; the chem sprayers never). None when the original cannot be read (then E1's
    alternate-frame rule applies)."""
    try:
        W, H, fr = L.read_shp(info["sprite"])
        votes = []
        for k in range(count):
            n = 0
            for f in range(8):
                s = start + f * jump + k
                if s < len(fr) and L.classes(L.shp_frame_rgba(W, H, fr[s]))[2].any():
                    n += 1
            votes.append(n >= 4)
        return votes
    except Exception:
        return None


def pil(a):
    return Image.fromarray(a, "RGBA")


def arr(im):
    return np.array(im.convert("RGBA"))


def run30(ready_im, f):
    if f == 0:
        return E1.make_vertical_run_cycle_24(ready_im, facing_up=True, n_frames=30)
    if f == 4:
        return E1.make_vertical_run_cycle_24(ready_im, facing_up=False, n_frames=30)
    dx, dy, lean, head, rx, ry, heel, knee, armsw, bounce = RUN_PARAMS[f]
    return E1.make_run_cycle_24(ready_im, dx, dy, lean_deg=lean, head_lead_x=head, reach_x=rx, reach_y=ry,
                                heel_kick_y=heel, knee_lift_y=knee, arm_swing_deg=armsw, bounce_amp=bounce,
                                n_frames=30)


def shift(im, dx, dy):
    out = Image.new("RGBA", im.size, (0, 0, 0, 0))
    out.alpha_composite(im, (dx, dy))
    return out


def main():
    ap = argparse.ArgumentParser(usage="py -I complete_frames.py <UNIT> [--mirror-walk]")
    ap.add_argument("unit")
    ap.add_argument("--mirror-walk", action="store_true")
    a = ap.parse_args()
    info = L.unit_info(a.unit)
    img = info["image"]
    grid = json.load(open(L.TOOL + "/inputs/%s/grid.json" % img))
    W, H = grid["canvas"]
    E1.W1, E1.H1, E1.W4, E1.H4 = W, H, W * 4, H * 4
    nbody = info["frame_count"] // 2
    root = L.OUT + "/" + img
    keydir = root + "/keys"
    rep = dict(unit=info["type"], image=img, users=info["users"], frame_count=info["frame_count"],
               sequence=info["sequence_name"], blocks=[], mirrored_keys=[], missing_keys=[], standins=[])

    keys = {}  # row name -> list of 8 PIL images (None if missing)
    for r in grid["rows"]:
        lst = []
        for c, s in enumerate(r["slots"]):
            p = "%s/%03d_4x.png" % (keydir, s)
            lst.append(Image.open(p).convert("RGBA") if os.path.exists(p) else None)
        for c in range(8):
            if lst[c] is None:
                if r["kind"] == "facing" and lst[L.MIRROR_FACING[c]] is not None:
                    lst[c] = lst[L.MIRROR_FACING[c]].transpose(Image.FLIP_LEFT_RIGHT)
                    rep["mirrored_keys"].append("%s col %d from col %d" % (r["row"], c, L.MIRROR_FACING[c]))
                else:
                    near = [d for d in sorted(range(8), key=lambda d: abs(d - c)) if lst[d] is not None]
                    if near:
                        lst[c] = lst[near[0]]
                    rep["missing_keys"].append("%s col %d%s" % (r["row"], c, " (copied col %d)" % near[0] if near else ""))
        keys[r["row"]] = lst
        if r["standin"] != r["row"].split("_k")[0] or r["row"] == "special":
            rep["standins"].append("%s (%s %d,%d,%d): base art from the light infantry's %s row; %s" %
                                   (r["row"], r["entry"], r["start"], r["count"], r["jump"],
                                    "Ready facing down-left" if r["row"] == "special" else r["standin"], r["note"]))
    if "ready" not in keys or any(k is None for k in keys["ready"]):
        raise SystemExit("no Ready keys in %s: cut the part with the ready row first" % keydir)
    ready = keys["ready"]
    crawl = keys.get("crawl")

    frames = {}

    def put(slot, im, how):
        if 0 <= slot < nbody and slot not in frames:
            frames[slot] = (im, how)

    seq = info["sequence"]
    order = ["Ready", "Guard", "Walk", "FireUp", "FireProne", "Crawl", "Prone", "Down", "Up", "Idle1", "Idle2",
             "Die1", "Die2", "Die3", "Die4", "Die5", "Fly", "Hover", "FireFly", "Tumble"]
    order += [e for e in seq if e not in order]
    walk_cache = {}
    for entry in order:
        if entry not in seq:
            continue
        start, count, jump, facing = seq[entry]
        if count <= 0 or start >= nbody:
            continue
        before = len(frames)
        how = ""
        block = [start + f * jump + k for f in range(8 if jump else 1) for k in range(count)]
        if all(b in frames or b >= nbody for b in block):
            rep["blocks"].append(dict(entry=entry, start=start, count=count, jump=jump, facing=facing,
                                      filled=0, method="same frames as an earlier block"))
            continue
        if entry in ("Ready", "Guard"):
            for f in range(8):
                put(start + f * jump, ready[f], "drawn Ready")
            how = "drawn Ready keys"
        elif entry in ("Walk",) or (entry == "Crawl" and start == seq.get("Walk", (-1,))[0]):
            for f in range(8):
                if a.mirror_walk and f in (3, 6, 7):
                    src = {3: 5, 6: 2, 7: 1}[f]
                    if src not in walk_cache:
                        walk_cache[src] = run30(ready[src], src)
                    cyc = [im.transpose(Image.FLIP_LEFT_RIGHT) for im in walk_cache[src]]
                else:
                    if f not in walk_cache:
                        walk_cache[f] = run30(ready[f], f)
                    cyc = walk_cache[f]
                for k in range(count):
                    put(start + f * jump + k, cyc[int(k * 30 / count) % 30], "run cycle from Ready")
            how = "30-frame run cycle warped from Ready, sampled to %d frames%s" % (count, " (E1 mirroring)" if a.mirror_walk else "")
        elif entry in ("FireUp", "FireProne", "FireFly") and jump > 0:
            rows = [r for r in grid["rows"] if r["entry"] == entry and r["start"] == start]
            if not rows:
                fallback = crawl if (entry == "FireProne" and crawl) else ready
                for f in range(8):
                    for k in range(count):
                        put(start + f * jump + k, fallback[f], "no weapon: copy")
                how = "unit has no weapon: copies of %s" % ("Crawl" if fallback is crawl else "Ready")
            else:
                flash_on = original_flash_frames(info, start, count, jump)
                for f in range(8):
                    for kk in range(count):
                        r = min(rows, key=lambda r: (abs(kk - r["key_offset"]), r["key_offset"]))
                        im = keys[r["row"]][f]
                        if flash_on is None:
                            strip = kk != r["key_offset"] and (kk - r["key_offset"]) % 2 == 1
                        else:
                            strip = not flash_on[kk]
                        if strip:
                            im = strip_flash_clean(im)
                        if entry == "FireFly":
                            im = shift(im, 0, int(round(-1.5 + 1.5 * math.cos(2 * math.pi * kk / count))))
                        put(start + f * jump + kk, im, "fire key %s" % r["row"])
                if flash_on is None:
                    how = "drawn key(s) %s, flash stripped on alternate frames" % ",".join(r["row"] for r in rows)
                else:
                    how = "drawn key(s) %s, flash kept on frames %s as in the original, stripped on the others" % (
                        ",".join(r["row"] for r in rows),
                        ",".join(str(k + 1) for k in range(count) if flash_on[k]) or "none")
        elif entry in ("Crawl", "Prone"):
            if not crawl:
                for f in range(8):
                    for k in range(count):
                        put(start + f * jump + k, ready[f], "no crawl key")
                how = "no Crawl row: Ready copies"
            else:
                for f in range(8):
                    for k in range(count):
                        dy = -int(round(2 * math.sin(math.pi * k / max(1, count - 1)))) if count > 1 else 0
                        put(start + f * jump + k, shift(crawl[f], 0, dy), "crawl key + bob")
                how = "drawn Crawl key with the E1 bob (0,-1,-2,-2,-1,0 for 6 frames)"
        elif entry in ("Down", "Up") and jump > 0 and start > 0:
            for f in range(8):
                for k in range(count):
                    t = 0.35 + (0.68 - 0.35) * (k / max(1, count - 1))
                    if entry == "Up":
                        t = 0.68 - (0.68 - 0.35) * (k / max(1, count - 1))
                    im = E1.make_crouch(ready[f], crawl[f], t) if crawl else ready[f]
                    put(start + f * jump + k, im, "crouch")
            how = "make_crouch between Ready and Crawl"
        elif entry in ("Idle1", "Idle2"):
            fc = L.COMPASS_FACING.get((facing or "S").upper(), 4)
            base = ready[fc]
            for k in range(count):
                t = k / float(count) * 2.0 * math.pi
                sgn = 1 if entry == "Idle1" else -1
                mid = count // 5 <= k <= count - count // 3
                put(start + k, E1.make_idle_frame(base, int(round(sgn * 2 * math.sin(t))), -1 if mid else 0), "idle")
            how = "make_idle_frame on Ready facing %d (%s)" % (fc, facing)
        elif entry in ("Fly", "Hover") and jump > 0:
            row = entry.lower()
            src = keys.get(row) or ready
            for f in range(8):
                for k in range(count):
                    dy = int(round(-1.5 + 1.5 * math.cos(2 * math.pi * k / count)))
                    put(start + f * jump + k, shift(src[f], 0, dy), "%s key + bob" % row)
            how = "drawn %s key with a vertical bob" % row
        elif jump == 0:
            rowname = {"Die1": "die1", "Die2": "die2", "Die5": "die5", "Tumble": "tumble"}.get(entry)
            if entry == "FireUp" or entry == "FireProne":
                rowname = "special"
            r = next((r for r in grid["rows"] if r["row"] == rowname), None)
            if r is None:
                r = next((r for r in grid["rows"] if r["start"] == start and r["kind"] == "frames"), None)
            if r is None:
                how = "no drawn frames: left to the original"
            else:
                lst = keys[r["row"]]
                for k in range(count):
                    s = start + k
                    best = max([c for c in range(8) if r["slots"][c] <= s] or [0])
                    put(s, lst[best], "%s frame %d" % (r["row"], best))
                how = "drawn %s frames, later frames hold the last one before them" % r["row"]
        else:
            how = "not handled: left to the original"
        rep["blocks"].append(dict(entry=entry, start=start, count=count, jump=jump, facing=facing,
                                  filled=len(frames) - before, method=how))

    os.makedirs(root + "/frames4x", exist_ok=True)
    os.makedirs(root + "/frames", exist_ok=True)
    for fn in os.listdir(root + "/frames4x"):
        os.remove(root + "/frames4x/" + fn)
    for fn in os.listdir(root + "/frames"):
        os.remove(root + "/frames/" + fn)
    for s, (im, how) in sorted(frames.items()):
        a4 = arr(im)
        a4[..., 3] = np.where(a4[..., 3] >= 128, 255, 0)
        a4[a4[..., 3] == 0, :3] = 0
        L.save_png(a4, "%s/frames4x/%s_%03d_4x.png" % (root, img, s))
        L.save_png(L.downsample_4x_to_1x(a4), "%s/frames/%s_%03d.png" % (root, img, s))
    legacy = [s for s in range(nbody) if s not in frames]
    rep["slots_new"] = len(frames)
    rep["slots_legacy"] = legacy

    # palette SHP: new frames quantised the E1 way, original frames where nothing was drawn
    _, _, orig = L.read_shp(info["sprite"])
    pal = L.load_pal(L.UNITTEM)
    body_indices = [i for i in range(1, 240) if not (16 <= i <= 31)]
    remap_lums = [0.299 * pal[i][0] + 0.587 * pal[i][1] + 0.114 * pal[i][2] for i in range(16, 32)]
    remap_sorted = [i for _, i in sorted(zip(remap_lums, range(16, 32)))]
    cache = {}
    out_frames = [None] * (2 * nbody)
    for s in range(nbody):
        if s in frames:
            im1 = Image.open("%s/frames/%s_%03d.png" % (root, img, s)).convert("RGBA")
            fb = E1.rgba_to_shp_frame(im1, pal, body_indices, remap_sorted, cache)
            fs = E1.make_shadow_shp_frame(im1)
            fb["color"] = tuple(orig[s]["color"])
            fs["color"] = tuple(orig[s + nbody]["color"])
            out_frames[s], out_frames[s + nbody] = fb, fs
        else:
            out_frames[s] = dict(orig[s], pix=bytearray(orig[s]["pix"]))
            out_frames[s + nbody] = dict(orig[s + nbody], pix=bytearray(orig[s + nbody]["pix"]))
    shp_path = "%s/%s.SHP" % (root, img)
    L.write_shp(shp_path, W, H, out_frames)
    W2, H2, chk = L.read_shp(shp_path)
    assert (W2, H2, len(chk)) == (W, H, info["frame_count"]), "SHP re-read mismatch"

    res = tc32_write.write_all(root, img, shp_path, root)
    rep["files"] = dict(shp=shp_path, tc32={str(S): dict(path=p, bytes=n, stats=st) for S, (p, n, st) in res.items()})
    json.dump(rep, open(root + "/report.json", "w"), indent=1)
    lines = ["# %s (%s): completion report" % (img, ", ".join(info["users"])), "",
             "Sequence %s, %d frames (%d body + %d shadow). New body frames: %d. Original frames kept: %d." %
             (info["sequence_name"], info["frame_count"], nbody, nbody, len(frames), len(legacy)), "",
             "| Block | Start, count, jump | Filled | Method |", "|---|---|---|---|"]
    for b in rep["blocks"]:
        lines.append("| %s | %d, %d, %d | %d | %s |" % (b["entry"], b["start"], b["count"], b["jump"], b["filled"], b["method"]))
    lines += ["", "Stand-ins (sequences the light infantry has no art for):", ""]
    lines += ["- " + s for s in rep["standins"]] or ["- none"]
    lines += ["", "Mirrored keys: " + (", ".join(rep["mirrored_keys"]) or "none"),
              "Missing keys: " + (", ".join(rep["missing_keys"]) or "none"),
              "Slots left to the original SHP frame: " + (compact(legacy) or "none"), "",
              "Files: %s, %s, %s" % (shp_path, res[4][0], res[1][0])]
    open(root + "/report.md", "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
    print("%s: %d new body frames, %d kept from the original; wrote %s, %s (%d bytes), %s" %
          (img, len(frames), len(legacy), shp_path, res[4][0], res[4][1], res[1][0]))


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

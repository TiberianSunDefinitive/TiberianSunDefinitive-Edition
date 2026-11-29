"""Compose the image agent's inputs for one infantry unit.

usage: py -I make_inputs.py <UNIT> [--cell 300]
  UNIT is a rules type (E3, MEDIC, CTECH) or a sprite image (CIV3). Writes into inputs/<IMAGE>/:
    base_partN.png      the light infantry's finished 4x frames (GDI or Nod set) on the grid
    original_partN.png  the same grid with the unit's original SHP frames, enlarged without smoothing
    cameo.png           HD cameo when installed, else the original cameo enlarged 8x without smoothing
    prompt_partN.txt    the prompt for that part
    grid.json           the grid, the slot map and every cell's source and foot anchor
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
import infantry_lib as L  # noqa: E402

WEAPON_WORDS = {
    "minigun": "an assault rifle",
    "grenade": "a disc launcher worn on the arm, thrown overarm",
    "bazooka": "a rocket launcher carried on the shoulder",
    "heal": "a medical kit; the medic kneels to heal and fires no weapon",
    "chemspray": "a chemical sprayer with a hose and tanks on the back",
    "jumpcannon": "a jumpjet pack on the back and a heavy rifle",
    "cycannon": "a plasma cannon built into the right arm",
    "sniper": "a long sniper rifle",
    "ltrail": "a railgun rifle and a backpack power unit",
    "vulcan": "an assault rifle",
    "vulcan3": "a chaingun built into the arm",
    "pistola": "a pistol",
    "fiendshard": "claws and shards (not a soldier)",
    "none": "no weapon",
}

ROW_WORDS = {
    "ready": "standing at rest",
    "walk": "walking (the stride shown)",
    "fireup": "standing and firing, weapon at the same angle",
    "fireprone": "lying prone and firing",
    "crawl": "lying prone, crawling",
    "die1": "first death animation, one frame per column, left to right in time",
    "die2": "second death animation (explosion), one frame per column, left to right in time",
    "fly": "flying on the jumpjet",
    "hover": "hovering on the jumpjet",
    "firefly": "firing while flying",
    "tumble": "tumbling out of the air, one frame per column in time",
    "die5": "death by fire, one frame per column in time",
    "special": "the unit's special action, one frame per column in time",
}


def crop_region(info, rows, side, base4x, orig):
    """Square crop (in 1x canvas pixels) that holds every base and original frame of the grid."""
    W, H = info["canvas"]
    x0, y0, x1, y1 = W, H, 0, 0
    for (r, c), a in list(base4x.items()) + list(orig.items()):
        scale = 4 if a.shape[0] == H * 4 else 1
        b = L.bbox(a[..., 3] > 0)
        if not b:
            continue
        bx0, by0, bx1, by1 = (b[0] // scale, b[1] // scale, -(-b[2] // scale), -(-b[3] // scale))
        x0, y0, x1, y1 = min(x0, bx0), min(y0, by0), max(x1, bx1), max(y1, by1)
    pad = 3
    x0, y0, x1, y1 = x0 - pad, y0 - pad, x1 + pad, y1 + pad
    size = max(x1 - x0, y1 - y0)
    cx, cy = (x0 + x1) / 2.0, (y0 + y1) / 2.0
    sx = int(round(cx - size / 2.0))
    sy = int(round(cy - size / 2.0))
    return sx, sy, size


def on_bg(rgba_img):
    bg = Image.new("RGB", rgba_img.size, L.BG)
    bg.paste(rgba_img.convert("RGB"), (0, 0), rgba_img.split()[3])
    return bg


def part_layout(rows):
    n = len(rows)
    groups = max(1, math.ceil(n / 5.0))
    per = math.ceil(n / float(groups))
    rgroups = [list(range(i, min(n, i + per))) for i in range(0, n, per)]
    parts = []
    for g in rgroups:
        for cols in ([0, 1, 2, 3], [4, 5, 6, 7]):
            parts.append((g, cols))
    return parts


def describe(info, rows, armed):
    R = L.rules()
    weapons = []
    for t in info["users"]:
        p = R.get(t, {}).get("Primary", "none")
        w = WEAPON_WORDS.get(p.lower(), p)
        if (t, w) not in weapons:
            weapons.append((t, w))
    return weapons


def prompt_text(info, part_no, nparts, grow, cols, rows, cell, armed, side):
    R = L.rules()
    names = sorted({R.get(t, {}).get("Name", t) for t in info["users"]})
    weapons = describe(info, rows, armed)
    if len({w for _, w in weapons}) == 1:
        wtxt = weapons[0][1]
    else:
        wtxt = "; ".join("%s: %s" % (R.get(t, {}).get("Name", t), w) for t, w in weapons)
    row_lines = []
    for n, ri in enumerate(grow):
        r = rows[ri]
        base = r["row"].split("_k")[0]
        words = ROW_WORDS.get(base, base)
        if "_k" in r["row"]:
            words = "the same shot a moment later (frame %d of %d)" % (r["key_offset"] + 1, r["count"])
        if r["row"] == "special":
            heals = any(R.get(t, {}).get("Primary", "").lower() == "heal" for t in info["users"])
            words = ("kneeling over the medical kit to heal, one frame per column in time" if heals
                     else ROW_WORDS["special"])
        if r["kind"] == "facing":
            colw = "facings " + ", ".join(L.FACING_NAMES[c] for c in cols)
        else:
            colw = "frames %s of the animation" % ", ".join(str(c + 1) for c in cols)
            if r["row"] == "special":
                colw = "key frames %s of 8, spread evenly over its %d frames" % (", ".join(str(c + 1) for c in cols), r["count"])
        extra = ""
        if r["standin"] != base and r["row"] not in ("special",) and "_k" not in r["row"]:
            extra = " Image 1 only gives the size and style here; take the pose from Image 2."
        if r["row"] == "special":
            extra = " Image 1 only gives the size and style here; take the pose from Image 2."
        if "_k" in r["row"]:
            extra = " Take the pose from Image 2 (it differs from the row above)."
        row_lines.append("Row %d: %s, %s.%s" % (n + 1, words, colw, extra))
    if not info["cameo_path"]:
        cameo_kind = None
    elif info["cameo_kind"].startswith("HD"):
        cameo_kind = "the high-definition build icon"
    else:
        cameo_kind = "the original build icon (enlarged with hard pixels)"
    side_word = {"gdi": "GDI", "nod": "Nod"}[side]
    if not armed or all(w in (WEAPON_WORDS["none"], WEAPON_WORDS["heal"]) for _, w in weapons):
        gun_rule = "No gun in the hands in any cell%s: this unit fires no weapon. " % (
            ", even where Image 3 shows one" if cameo_kind else "")
    else:
        gun_rule = ""
    names_txt = ", ".join(n for n in names if n != info["name"])
    names_txt = " (also used for: %s)" % names_txt if names_txt else ""
    if cameo_kind:
        cameo_line = "Image 3 is %s of the %s." % (cameo_kind, info["name"])
        dress = "Dress and equip the figure as Image 3 shows: armour, helmet, face, colours and gear."
    else:
        cameo_line = "There is no build icon for this unit; there is no Image 3."
        dress = "Dress the figure as Image 2 suggests, in the style and level of detail of Image 1."
    body = (
        "Image 1 is a sprite sheet of a {side} light infantry soldier on a flat background, colour RGB {bg}: "
        "{nrows} rows by 4 columns of equal square cells, {cell} pixels each at this size, with no lines between them. "
        "Image 2 is the same grid filled with the original game sprite of the {unit}{names}, enlarged with hard pixels; "
        "its grey parts are where the old game put the team colour, so ignore its colours. "
        "{cameo_line}\n\n"
        "Redraw every cell of Image 1 as the {unit}. In every cell keep the same pose, the same facing, the same size, "
        "the same place in the cell and the same feet position as Image 1, so the grid lines up exactly. "
        "{dress} "
        "The soldier in Image 1 carries an assault rifle; the {unit} does not unless it is named here. "
        "Weapon: {weapons}. Wherever Image 1 shows the rifle, draw this instead, held and used as Image 2 shows in "
        "the same cell (weapon size, angle, which hand, and any special pose); the arms and hands may change to hold "
        "it, the body, legs, feet and facing stay as in Image 1. {gun_rule}"
        "Keep the style of Image 1: the same pixel-art-like detail level, lighting from the "
        "top left, dark outline, same colour depth. Draw every limb solid and filled, also where Image 1 shows a leg "
        "only as an outline. Keep the bright pink-magenta accent colour of Image 1 "
        "(about RGB 225,90,170) on small trim parts such as shoulder pads, arm bands and knee pads: it marks the "
        "team colour. The uniform itself is not pink. Use no other pink or magenta anywhere. "
        "Where Image 1 shows a muzzle flash, draw the flash of the {unit}'s own weapon at that weapon's muzzle, in "
        "yellow and orange; a weapon without a flash gets its own effect there, or nothing. "
        "Keep blood where Image 1 has it.\n\n"
        "{rowlines}\n\n"
        "Background: the same single flat colour RGB {bg} everywhere, no shadows on the ground, no gradient, no texture. "
        "No text, no numbers, no labels, no extra figures, no frame lines or borders, nothing crossing into a neighbouring "
        "cell. Output the whole sheet at the same aspect ratio as Image 1."
    ).format(gun_rule=gun_rule, side=side_word, bg="%d,%d,%d" % L.BG, nrows=len(grow), cell=cell, unit=info["name"],
             names=names_txt, cameo_line=cameo_line, dress=dress, weapons=wtxt, rowlines="\n".join(row_lines))
    head = "Prompt for %s part %d of %d (attach base_part%d.png as Image 1, original_part%d.png as Image 2, cameo.png as Image 3)\n\n" % (
        info["image"], part_no, nparts, part_no, part_no)
    return head + body + "\n"


def main():
    ap = argparse.ArgumentParser(usage="py -I make_inputs.py <UNIT> [--cell 300]")
    ap.add_argument("unit")
    ap.add_argument("--cell", type=int, default=300, help="target cell size in pixels")
    a = ap.parse_args()
    info = L.unit_info(a.unit)
    if not info["sprite"]:
        raise SystemExit("%s: no sprite file (%s.SHP) on this machine" % (info["type"], info["image"]))
    side = L.base_side(info)
    W, H = info["canvas"]
    rows, armed = L.unit_rows(info)
    _, _, fr = L.read_shp(info["sprite"])
    grey = L.grey_ramp()
    base4x, orig = {}, {}
    for ri, r in enumerate(rows):
        for c in range(8):
            base4x[(ri, c)] = L.load_base4x(side, r["e1_slots"][c], W, H)
            orig[(ri, c)] = L.shp_frame_rgba(W, H, fr[r["slots"][c]], remap=grey)
    sx, sy, size = crop_region(info, rows, side, base4x, orig)
    k = max(4, int(round(a.cell / float(size))))
    cell = size * k
    outdir = L.TOOL + "/inputs/" + info["image"]
    os.makedirs(outdir, exist_ok=True)
    parts = part_layout(rows)
    grid = dict(unit=info["type"], image=info["image"], users=info["users"], name=info["name"], side=side,
                armed=armed, canvas=[W, H], frame_count=info["frame_count"], sequence=info["sequence_name"],
                sprite=info["sprite"], cameo=info["cameo"], cameo_source=info["cameo_path"],
                cameo_kind=info["cameo_kind"], bg=list(L.BG),
                crop_1x=dict(x=sx, y=sy, size=size), px_per_game_px=k, cell_px=cell,
                base_frames=L.E1_NOD_4X if side == "nod" else L.E1_GDI_4X,
                rows=rows, parts=[])
    for pn, (grow, cols) in enumerate(parts, 1):
        pw, ph = cell * len(cols), cell * len(grow)
        bimg = Image.new("RGB", (pw, ph), L.BG)
        oimg = Image.new("RGB", (pw, ph), L.BG)
        cells = []
        for rr, ri in enumerate(grow):
            r = rows[ri]
            for cc, c in enumerate(cols):
                b = L.crop_canvas(base4x[(ri, c)], sx, sy, size, 4)
                bi = Image.fromarray(b, "RGBA").resize((cell, cell), Image.LANCZOS)
                bimg.paste(on_bg(bi), (cc * cell, rr * cell))
                o = L.crop_canvas(orig[(ri, c)], sx, sy, size, 1)
                oi = Image.fromarray(o, "RGBA").resize((cell, cell), Image.NEAREST)
                oimg.paste(on_bg(oi), (cc * cell, rr * cell))
                ofoot = L.foot_anchor(L.shp_frame_rgba(W, H, fr[r["slots"][c]]), 1)
                bfoot = L.foot_anchor(base4x[(ri, c)], 4)
                cells.append(dict(row=r["row"], row_index=ri, col=c, x=cc * cell, y=rr * cell, w=cell, h=cell,
                                  slot=r["slots"][c], e1_slot=r["e1_slots"][c],
                                  foot_original_1x=ofoot,
                                  foot_base_4x=bfoot))
        names = dict(base="base_part%d.png" % pn, original="original_part%d.png" % pn,
                     prompt="prompt_part%d.txt" % pn)
        bimg.save(outdir + "/" + names["base"])
        oimg.save(outdir + "/" + names["original"])
        ptxt = prompt_text(info, pn, len(parts), grow, cols, rows, cell, armed, side)
        open(outdir + "/" + names["prompt"], "w", encoding="utf-8", newline="\n").write(ptxt)
        cols_after = 1200 // len(cols)
        grid["parts"].append(dict(part=pn, files=names, size=[pw, ph], rows=[rows[i]["row"] for i in grow],
                                  cols=cols, cells=cells,
                                  cell_px_at_1200_wide=cols_after,
                                  cell_px_at_1_megapixel=int(cell * math.sqrt(1.0e6 / (pw * ph)))))
    cam = L.cameo_image(info["cameo_path"]) if info["cameo_path"] else None
    if cam is not None:
        if not info["cameo_kind"].startswith("HD"):
            cam = cam.resize((cam.width * 8, cam.height * 8), Image.NEAREST)
        cam.save(outdir + "/cameo.png")
    else:
        print("note: %s has no cameo; the prompt then relies on Image 2 and the text" % info["type"])
    grid["cameo_file"] = "cameo.png" if cam is not None else None
    json.dump(grid, open(outdir + "/grid.json", "w"), indent=1)
    print("%s (%s): %d rows, %d parts, crop %d px at 1x, %d px per game pixel, cell %d px -> %s" %
          (info["type"], info["image"], len(rows), len(parts), size, k, cell, outdir))
    for p in grid["parts"]:
        print("  part %d: %dx%d, rows %s, cell after generation ~%d px at 1200 wide, ~%d px at 1 MP" %
              (p["part"], p["size"][0], p["size"][1], ",".join(p["rows"]), p["cell_px_at_1200_wide"],
               p["cell_px_at_1_megapixel"]))


if __name__ == "__main__":
    main()

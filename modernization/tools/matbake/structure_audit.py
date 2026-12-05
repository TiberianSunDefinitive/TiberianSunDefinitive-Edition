"""Audit of the baked material maps ("light maps", MatMaps\\*.MATP) of every structure the game can place.

For every [BuildingTypes] entry of the rules the game reads (rules.ini, firestrm.ini in the game folder, the
project rule files of game-src\\EXPAND99) it resolves the art the engine loads (rules Image=, art.ini
NewTheater= for the temperate and snow names, Buildup=, BibShape=, the animation keys builtype.cpp reads,
DoorAnim, UnderDoorAnim, DeployingAnim, rules TurretAnim=) and compares each SHP with its pack entry the way
code/gpumaterial.cpp does: same name, same canvas, same frame count, else the engine uses no map for it.

    py -I structure_audit.py [--packs DIR ...] [--json OUT.json] [--md OUT.md]

--packs: folders of *.MATP, later ones win as the loader's later packs do (default: <GAME>\\MatMaps).
Reads only. Art comes from modernization\\graphics (the MIX export) and game-src\\PCACHE, SUNFIRST (project art).
"""
import argparse
import collections
import glob
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(HERE, "..", "graphics"))
from sunpaths import GAME, DEV  # noqa: E402
import gcommon  # noqa: E402
import matbake  # noqa: E402

GFX = os.path.join(DEV, "modernization", "graphics")
GAME_SRC = os.path.join(DEV, "game-src")
STOCK_INI = os.path.join(DEV, "modernization", "tools", "mix", "ini")

ANIM_KEYS = []
for base in ("ActiveAnim", "ActiveAnimTwo", "ActiveAnimThree", "ActiveAnimFour", "SpecialAnim", "SpecialAnimTwo",
             "SpecialAnimThree", "ProductionAnim", "PreProductionAnim"):
    ANIM_KEYS += [base, base + "Damaged"]
SHAPE_KEYS = ["DoorAnim", "UnderDoorAnim", "DeployingAnim"]
THEATRE_PREFIX = ("GA", "NA", "GT", "NT", "CA", "CT")


def ini_merge(paths):
    d = collections.OrderedDict()
    for p in paths:
        if os.path.exists(p):
            gcommon.parse_ini(p, d)
    return d


def ci(section, key, default=""):
    """Case-insensitive key read."""
    if section is None:
        return default
    for k, v in section.items():
        if k.lower() == key.lower():
            return v
    return default


def sec(ini, name):
    for k in ini:
        if k.upper() == name.upper():
            return ini[k]
    return None


def yes(v):
    return v.strip().lower() in ("yes", "true", "1")


def theatre_names(image, new_theater, theater=False):
    """The file names the engine asks for in the temperate and the snow theatre (objtype.cpp Fetch_Normal_Image)."""
    image = image.upper()
    if theater:
        return [image + ".TEM", image + ".SNO"]
    if new_theater and image[:2] in THEATRE_PREFIX:
        return [image[0] + "T" + image[2:] + ".SHP", image[0] + "A" + image[2:] + ".SHP"]
    return [image + ".SHP"]


def art_index():
    """NAME.SHP -> dict(src, W, H, frames, opaque0) for the stock export and the project art (project art wins: it is mounted first)."""
    idx = {}
    for cat in sorted(os.listdir(GFX)):
        base = os.path.join(GFX, cat)
        if not os.path.isdir(base) or cat.startswith("_"):
            continue
        for mp in glob.glob(os.path.join(base, "*", "*", "meta.json")):
            try:
                meta = json.load(open(mp))
            except (OSError, ValueError):
                continue
            if meta.get("kind", "SHP") != "SHP" or not meta.get("name"):
                continue
            name = meta["name"].upper()
            if not name.endswith((".SHP", ".TEM", ".SNO")):
                continue
            idx.setdefault(name, dict(src="stock:" + cat, W=meta["canvas"][0], H=meta["canvas"][1],
                                      frames=meta.get("frame_count", len(meta.get("frames", []))), dir=os.path.dirname(mp)))
    for folder in ("PCACHE", "SUNFIRST"):
        for p in glob.glob(os.path.join(GAME_SRC, folder, "*.SHP")):
            try:
                W, H, fr = gcommon.read_shp(open(p, "rb").read())
            except Exception:
                continue
            idx[os.path.basename(p).upper()] = dict(src="project:" + folder, W=W, H=H, frames=len(fr), path=p)
    return idx


def pack_index(dirs):
    """NAME.SHP -> dict(pack, W, H, frames, data, emissive0); later packs win as in gpumaterial.cpp Index_Dir."""
    out = {}
    for d in dirs:
        for p in sorted(glob.glob(os.path.join(d, "*.MATP"))):
            pack = matbake.read_pack(p)
            for name, e in pack.items():
                have = [f for f in e["frames"] if f is not None]
                em = int(((have[0][2][..., 3] & 31) >= 8).sum()) if have else 0
                out[name.upper()] = dict(pack=os.path.basename(p), W=e["W"], H=e["H"], frames=len(e["frames"]),
                                         data=len(have), emissive0=em, cat=e["cat"])
    return out


def verdict(name, art, packs):
    a = art.get(name)
    p = packs.get(name)
    if a is None:
        return "no art", None, p
    if p is None:
        return "MISSING", a, None
    if (p["W"], p["H"], p["frames"]) != (a["W"], a["H"], a["frames"]):
        return "MISMATCH", a, p
    if p["data"] == 0:
        return "EMPTY", a, p
    return "ok", a, p


def audit(pack_dirs, art=None):
    """(rows, faults): one row per structure type with its art parts and their verdicts; faults = (file, verdict, role) of every art file without a usable map."""
    rule_files = [os.path.join(GAME, "rules.ini"), os.path.join(GAME, "firestrm.ini")]
    rule_files += sorted(glob.glob(os.path.join(GAME_SRC, "EXPAND99", "*.INI")))
    rules = ini_merge(rule_files)
    art_ini = ini_merge([os.path.join(GAME_SRC, "SUNFIRST", "art.ini"), os.path.join(STOCK_INI, "EXPAND01.MIX__ARTFS.INI")]
                        + sorted(glob.glob(os.path.join(GAME_SRC, "EXPAND99", "*.INI"))))
    types = []
    for f in rule_files:
        if not os.path.exists(f):
            continue
        d = gcommon.parse_ini(f)
        for v in (sec(d, "BuildingTypes") or {}).values():
            if v.upper() not in [t.upper() for t in types]:
                types.append(v)
    art = art if art is not None else art_index()
    packs = pack_index(pack_dirs)

    rows = []
    for t in types:
        r = sec(rules, t)
        if r is None:
            rows.append(dict(type=t, name="", image="", parts=[], note="no rules section"))
            continue
        image = ci(r, "Image", t)
        a = sec(art_ini, image)
        new_theater = yes(ci(a, "NewTheater"))
        parts = []

        def add(role, img, nt, th=False):
            if not img or img.lower() == "none":
                return
            names = theatre_names(img, nt, th)
            found = [n for n in names if n in art]
            for n in (found or names[:1]):
                v, ar, pk = verdict(n, art, packs)
                parts.append(dict(role=role, shp=n, verdict=v, art=ar and dict(src=ar["src"], W=ar["W"], H=ar["H"], frames=ar["frames"]),
                                  pack=pk and dict(pack=pk["pack"], W=pk["W"], H=pk["H"], frames=pk["frames"], data=pk["data"], emissive0=pk["emissive0"])))

        add("body", ci(a, "Image", image), new_theater, yes(ci(a, "Theater")))
        add("buildup", ci(a, "Buildup"), new_theater)
        add("bib", ci(a, "BibShape"), new_theater)
        for k in ANIM_KEYS:
            an = ci(a, k)
            if an:
                add(k, an, yes(ci(sec(art_ini, an), "NewTheater")))
        for k in SHAPE_KEYS:
            add(k, ci(a, k), new_theater)
        ta = ci(r, "TurretAnim")
        if ta and not yes(ci(r, "TurretAnimIsVoxel")):
            add("TurretAnim", ta, yes(ci(sec(art_ini, ta), "NewTheater")) or new_theater)
        rows.append(dict(type=t, name=ci(r, "Name"), image=image, parts=parts, note="" if a is not None else "no art.ini section"))

    count = collections.Counter()
    for row in rows:
        body = [p for p in row["parts"] if p["role"] == "body"]
        row["body"] = "no art" if not body else ("ok" if all(p["verdict"] == "ok" for p in body) else ",".join(sorted(set(p["verdict"] for p in body if p["verdict"] != "ok"))))
        count[row["body"]] += 1
    faults = sorted(set((p["shp"], p["verdict"], p["role"] if p["role"] in ("body", "buildup", "bib") else "anim") for row in rows for p in row["parts"] if p["verdict"] not in ("ok", "no art")))
    return rows, faults


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--packs", nargs="*", default=[os.path.join(GAME, "MatMaps")])
    ap.add_argument("--json", default="")
    ap.add_argument("--md", default="")
    args = ap.parse_args()
    rows, faults = audit(args.packs)
    count = collections.Counter(row["body"] for row in rows)
    print("structures: %d; body maps: %s" % (len(rows), dict(count)))
    print("art files without a usable map: %d" % len(faults))
    for f in faults:
        print("  %-14s %-8s %s" % f)
    if args.json:
        json.dump(dict(packs=args.packs, rows=rows, faults=faults), open(args.json, "w"), indent=1)
    if args.md:
        with open(args.md, "w", encoding="utf-8") as f:
            f.write("| Structure | Name | Body art | Body light map | Other art of the structure without a usable map |\n|---|---|---|---|---|\n")
            for row in rows:
                body = [p for p in row["parts"] if p["role"] == "body"]
                bt = ", ".join("%s (%s, %d frames with data, %s)" % (p["shp"], p["pack"]["pack"], p["pack"]["data"], p["art"]["src"]) if p["pack"] and p["art"] else
                               "%s (%s)" % (p["shp"], p["art"]["src"] if p["art"] else "no art") for p in body) or "none"
                other = ", ".join("%s %s (%s)" % (p["shp"], p["verdict"], p["role"]) for p in row["parts"] if p["role"] != "body" and p["verdict"] not in ("ok", "no art")) or "none"
                f.write("| %s | %s | %s | %s | %s |\n" % (row["type"], row["name"] or row["note"], bt, "yes" if row["body"] == "ok" else row["body"], other))


if __name__ == "__main__":
    main()

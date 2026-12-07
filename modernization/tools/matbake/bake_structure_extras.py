"""Bake the structure art that has no material map yet into a pack of its own, STRUCTX.MATP, with matbake.py's rules.

structure_audit.py lists it: build-up files and turret animations that the MIX export files under `anims` or
`other_shp` (matbake.py bakes an anim only when an art.ini *Anim key names it; Buildup= and the rules' TurretAnim=
are not such keys), and project structures whose art is in game-src\\PCACHE. Each SHP is written in
modernization\\graphics' layout with the unit palette, as extract_all.py writes a building (a build-up and a turret
are drawn by the building's house drawer, like its body), then baked by matbake.bake_shp as a building and given
the lamp pass of emissive_extra.py (add_lamp_emissive), the two steps the installed STRUCT.MATP went through.

The installed packs are not touched. The loader reads every *.MATP in MatMaps in name order, so the new pack is
picked up beside STRUCT.MATP; the release step copies it into <GAME>\\MatMaps.

    py -I bake_structure_extras.py --out DIR            bake what the audit of <GAME>\\MatMaps reports as MISSING
    py -I bake_structure_extras.py --out DIR --check    first prove the path: re-extract GTCNST.SHP (the Construction Yard),
                                                        GAPOWRMK.SHP (a build-up) and DJUGG.SHP (a body the lamp pass changed)
                                                        from modernization\\graphics and bake them; the result must equal
                                                        STRUCT.MATP's entries byte for byte
"""
import argparse
import glob
import os
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(HERE, "..", "graphics"))
try:
    import Crypto.Cipher.Blowfish  # noqa: F401
except ImportError:
    _c = types.ModuleType("Crypto")
    _cc = types.ModuleType("Crypto.Cipher")
    _cb = types.ModuleType("Crypto.Cipher.Blowfish")
    _cc.Blowfish = _cb
    _c.Cipher = _cc
    sys.modules.setdefault("Crypto", _c)
    sys.modules.setdefault("Crypto.Cipher", _cc)
    sys.modules.setdefault("Crypto.Cipher.Blowfish", _cb)
from sunpaths import GAME, DEV  # noqa: E402
import matbake  # noqa: E402
import ntcompress  # noqa: E402
import bake_loose  # noqa: E402
import structure_audit  # noqa: E402
import emissive_extra  # noqa: E402
import gcommon  # noqa: E402

WORK = os.path.join(DEV, "modernization", "graphics_loose", "structure_extras")
PAL = "UNITTEM.PAL"


def raw_bytes_of(art):
    """Raw SHP bytes of an art entry (raw_bytes, project path, or stock export file)."""
    if "bytes" in art:
        return art["bytes"]
    return open(raw_shp(art), "rb").read()


def raw_shp(art):
    """The SHP file path of an art index entry, or raw bytes if mix-backed."""
    if "bytes" in art:
        return art["bytes"]
    if "path" in art:
        return art["path"]
    name = os.path.basename(art["dir"])
    return os.path.join(art["dir"], name + "." + name.rsplit(".", 1)[1])


def frames_of(e):
    """A baked entry's frames in read_pack's layout, arrays writable."""
    import struct
    import numpy as np
    raw = ntcompress.decompress(e["codec"], e["comp"], e["raw"])
    frames, p = [], 0
    for _ in range(e["frames"]):
        x, y, w, h = struct.unpack_from("<hhHH", raw, p)
        p += 8
        if w and h:
            frames.append((x, y, np.frombuffer(raw, np.uint8, w * h * 4, p).reshape(h, w, 4).copy()))
            p += w * h * 4
        else:
            frames.append(None)
    return frames


def has_visible_rgb(art_entry):
    """True when at least one non-empty frame has visible pixels that are not purely palette shadow index 1."""
    _w, _h, shp = gcommon.read_shp(raw_bytes_of(art_entry))
    for sf in shp:
        if not sf["w"] or not sf["h"]:
            continue
        idxs = set(sf["pix"]) - {0, 1}
        if idxs:
            return True
    return False


def base_pack_coverage(matmaps_dir):
    """Read all *.MATP packs in matmaps_dir except STRUCTX.MATP; returns NAME.SHP -> (W, H, frames, data)."""
    out = {}
    for p in sorted(glob.glob(os.path.join(matmaps_dir, "*.MATP"))):
        if os.path.basename(p).upper() == "STRUCTX.MATP":
            continue
        pack = matbake.read_pack(p)
        for name, e in pack.items():
            have = sum(1 for f in e["frames"] if f is not None)
            out[name.upper()] = (e["W"], e["H"], len(e["frames"]), have)
    return out


def collect_missing_names(art, matmaps_dir):
    """All structure bodies, buildups, bibs, turrets, overlays and structure anims not validly covered by base packs."""
    base = base_pack_coverage(matmaps_dir)

    # Discover rules & art entries including EXPAND99 (HTOL.INI, DROPSHIP.INI), SUNFIRST, and EXPAND01/TIBSUN MIX INIs.
    rule_files = [os.path.join(GAME, "rules.ini"), os.path.join(GAME, "firestrm.ini"),
                  os.path.join(structure_audit.STOCK_INI, "TIBSUN.MIX_A8548FD9__RULES.INI"),
                  os.path.join(structure_audit.STOCK_INI, "EXPAND01.MIX__RULESFS.INI")]
    rule_files += sorted(glob.glob(os.path.join(structure_audit.GAME_SRC, "EXPAND99", "*.INI")))
    rules = structure_audit.ini_merge(rule_files)
    art_ini = structure_audit.ini_merge(
        [os.path.join(structure_audit.GAME_SRC, "SUNFIRST", "art.ini"),
         os.path.join(structure_audit.STOCK_INI, "TIBSUN.MIX_A8548FD9__ART.INI"),
         os.path.join(structure_audit.STOCK_INI, "EXPAND01.MIX__ARTFS.INI")]
        + sorted(glob.glob(os.path.join(structure_audit.GAME_SRC, "EXPAND99", "*.INI")))
    )

    candidates = set()
    # Audit against a non-STRUCTX view by checking every rule row directly with structure_audit helpers.
    types = []
    building_stems = set()
    building_nt = {}
    expand99_stems = set()
    e99_files = sorted(glob.glob(os.path.join(structure_audit.GAME_SRC, "EXPAND99", "*.INI")))
    e99_types = set()
    for f in e99_files:
        d = gcommon.parse_ini(f)
        for v in (structure_audit.sec(d, "BuildingTypes") or {}).values():
            e99_types.add(v.upper())

    for f in rule_files:
        if not os.path.exists(f):
            continue
        d = gcommon.parse_ini(f)
        for v in (structure_audit.sec(d, "BuildingTypes") or {}).values():
            if v.upper() not in [t.upper() for t in types]:
                types.append(v)

    def register_img(img, nt, th=False):
        if not img or img.lower() == "none":
            return
        names = structure_audit.theatre_names(img, nt, th)
        for n in names:
            if n not in art:
                raw = bake_loose._mix_bytes(n)
                if raw is not None:
                    W, H, fr = gcommon.read_shp(raw)
                    art[n] = dict(src="mix", W=W, H=H, frames=len(fr), bytes=raw)
        found = [n for n in names if n in art]
        for n in found:
            candidates.add(n)

    for t in types:
        r = structure_audit.sec(rules, t)
        if r is None:
            continue
        image = structure_audit.ci(r, "Image", t)
        a = structure_audit.sec(art_ini, image)
        nt = structure_audit.yes(structure_audit.ci(a, "NewTheater"))
        img_name = structure_audit.ci(a, "Image", image).upper()
        building_stems.add(t.upper())
        building_nt[t.upper()] = building_nt.get(t.upper(), False) or nt
        if img_name:
            building_stems.add(img_name)
            building_nt[img_name] = building_nt.get(img_name, False) or nt
        if t.upper() in e99_types or image.upper() in e99_types:
            expand99_stems.add(t.upper())
            if img_name:
                expand99_stems.add(img_name)

        register_img(img_name or image, nt, structure_audit.yes(structure_audit.ci(a, "Theater")))
        register_img(structure_audit.ci(a, "Buildup"), nt)
        register_img(structure_audit.ci(a, "BibShape"), nt)
        for k in structure_audit.ANIM_KEYS + ["SpecialZOverlay"]:
            an = structure_audit.ci(a, k)
            if an:
                an_sec = structure_audit.sec(art_ini, an)
                an_img = structure_audit.ci(an_sec, "Image", an)
                an_nt = structure_audit.yes(structure_audit.ci(an_sec, "NewTheater")) or (k == "SpecialZOverlay" and nt)
                register_img(an_img, an_nt)
        for k in structure_audit.SHAPE_KEYS:
            register_img(structure_audit.ci(a, k), nt)
        ta = structure_audit.ci(r, "TurretAnim")
        if ta and not structure_audit.yes(structure_audit.ci(r, "TurretAnimIsVoxel")):
            ta_sec = structure_audit.sec(art_ini, ta)
            register_img(structure_audit.ci(ta_sec, "Image", ta), structure_audit.yes(structure_audit.ci(ta_sec, "NewTheater")) or nt)

    # FirestormActiveAnim and building-owned [Animations] (e.g. NAPULS_A, NAMISL_A, GAFIRE_A).
    av = structure_audit.sec(rules, "AudioVisual")
    fs_anim = structure_audit.ci(av, "FirestormActiveAnim")
    if fs_anim:
        fs_sec = structure_audit.sec(art_ini, fs_anim)
        register_img(structure_audit.ci(fs_sec, "Image", fs_anim), structure_audit.yes(structure_audit.ci(fs_sec, "NewTheater")))

    for anim_name in (structure_audit.sec(rules, "Animations") or {}).values():
        stem = anim_name.split("_")[0].upper()
        if stem in building_stems and anim_name.upper().endswith(("_A", "_B", "_C", "_D")):
            an_sec = structure_audit.sec(art_ini, anim_name)
            an_img = structure_audit.ci(an_sec, "Image", anim_name)
            an_nt = structure_audit.yes(structure_audit.ci(an_sec, "NewTheater")) or building_nt.get(stem, False)
            register_img(an_img, an_nt)

    # EXPAND99 extras lacking art.ini buildup/anim keys (e.g. GTDROP -> GTDROPMK, GTDROP_A, GTDROP_B).
    for stem in sorted(expand99_stems):
        for nt_prefix in ({stem[:2], stem[0] + "T" + stem[2:]} if stem[:2] in structure_audit.THEATRE_PREFIX else {stem}):
            base_stem = stem[0] + "T" + stem[2:] if len(nt_prefix) >= 2 and stem[:2] in structure_audit.THEATRE_PREFIX else stem
            for pfx in {stem, base_stem}:
                for suf in ("MK.SHP", "_A.SHP", "_B.SHP", "_C.SHP"):
                    n = (pfx + suf).upper()
                    if n in art:
                        candidates.add(n)

    missing = []
    for n in sorted(candidates):
        if n not in art:
            continue
        a = art[n]
        b = base.get(n)
        if b is not None and b[:3] == (a["W"], a["H"], a["frames"]) and b[3] > 0:
            continue
        if b is None and has_visible_rgb(a):
            missing.append(n)
    return missing


def bake(name, art):
    """matbake's building bake, then the lamp pass (not on the names matbake never lets glow, build-ups among them)."""
    src = raw_shp(art)
    sdir, meta = bake_loose.extract(src, os.path.join(WORK, name), name, "buildings", PAL)
    e = matbake.bake_shp(("buildings", sdir, meta))
    e["lamp_px"] = 0
    if not matbake.EM_NEVER.search(os.path.splitext(name)[0]):
        if emissive_extra.lampscan.UNIT is None:
            emissive_extra.lampscan.UNIT = bake_loose.pal(PAL)
        frames = frames_of(e)
        _w, _h, shp = gcommon.read_shp(raw_bytes_of(art))
        half = e["frames"] // 2 if meta.get("shadow_second_half") else e["frames"]
        added, _already = emissive_extra.add_lamp_emissive(frames, shp, half)
        if added:
            lit = emissive_extra.encode_entry(e["name"], dict(frames=frames, cat=e["cat"], W=e["W"], H=e["H"]))
            e.update(codec=lit["codec"], comp=lit["comp"], raw=lit["raw"], lamp_px=sum(added.values()))
    return e


def check(art):
    ok = True
    for nm in ("GTCNST.SHP", "GAPOWRMK.SHP", "DJUGG.SHP"):
        got = bake(nm, art[nm])
        mine = ntcompress.decompress(got["codec"], got["comp"], got["raw"])
        ref, cat = bake_loose.pack_raw(os.path.join(GAME, "MatMaps", "STRUCT.MATP"), nm)
        same = ref == mine and cat == got["cat"]
        ok = ok and same
        print("check %s: %s (%d bytes)" % (nm, "identical to STRUCT.MATP" if same else "DIFFERS", len(mine)), flush=True)
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--verify", action="store_true")
    args = ap.parse_args()
    art = structure_audit.art_index()
    if args.check and not check(art):
        print("check failed: nothing written", flush=True)
        sys.exit(1)
    names = collect_missing_names(art, os.path.join(GAME, "MatMaps"))
    entries = []
    for name in names:
        e = bake(name, art[name])
        entries.append(e)
        print("%-14s %3d frames, %3d with data, %3d lamp pixels raised" % (name, e["frames"], e["have"], e["lamp_px"]), flush=True)
    os.makedirs(args.out, exist_ok=True)
    path = os.path.join(args.out, "STRUCTX.MATP")
    matbake.write_pack(path, entries)
    d = matbake.read_pack(path)
    if args.verify:
        for name in names:
            assert name in d, "missing from STRUCTX: " + name
            e = d[name]
            a = art[name]
            assert (e["W"], e["H"], len(e["frames"])) == (a["W"], a["H"], a["frames"]), name
            assert any(f is not None for f in e["frames"]), "empty frames in " + name
        print("verified %s: all %d entries match canvas/frame_count" % (path, len(d)), flush=True)
    print("%s: %d entries, %d frames with data, raw %.2f MB, file %.2f MB, decodes %d" % (
        path, len(entries), sum(e["have"] for e in entries), sum(e["raw"] for e in entries) / 1048576.0,
        os.path.getsize(path) / 1048576.0, len(d)), flush=True)


if __name__ == "__main__":
    main()

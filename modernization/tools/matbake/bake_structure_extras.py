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
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(HERE, "..", "graphics"))
from sunpaths import GAME, DEV  # noqa: E402
import matbake  # noqa: E402
import ntcompress  # noqa: E402
import bake_loose  # noqa: E402
import structure_audit  # noqa: E402
import emissive_extra  # noqa: E402
import gcommon  # noqa: E402

WORK = os.path.join(DEV, "modernization", "graphics_loose", "structure_extras")
PAL = "UNITTEM.PAL"


def raw_shp(art):
    """The SHP file of an art index entry: the copy inside the export folder, or the project file."""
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
        _w, _h, shp = gcommon.read_shp(open(src, "rb").read())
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
    args = ap.parse_args()
    art = structure_audit.art_index()
    if args.check and not check(art):
        print("check failed: nothing written", flush=True)
        sys.exit(1)
    rows, faults = structure_audit.audit([os.path.join(GAME, "MatMaps")], art)
    names = sorted(set(shp for shp, verdict, _role in faults if verdict == "MISSING"))
    entries = []
    for name in names:
        e = bake(name, art[name])
        entries.append(e)
        print("%-14s %3d frames, %3d with data, %3d lamp pixels raised" % (name, e["frames"], e["have"], e["lamp_px"]), flush=True)
    os.makedirs(args.out, exist_ok=True)
    path = os.path.join(args.out, "STRUCTX.MATP")
    matbake.write_pack(path, entries)
    d = matbake.read_pack(path)
    print("%s: %d entries, %d frames with data, raw %.2f MB, file %.2f MB, decodes %d" % (
        path, len(entries), sum(e["have"] for e in entries), sum(e["raw"] for e in entries) / 1048576.0,
        os.path.getsize(path) / 1048576.0, len(d)), flush=True)


if __name__ == "__main__":
    main()

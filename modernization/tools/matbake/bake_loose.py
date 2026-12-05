"""Bake material maps for the project's own art (art the MIX extraction never saw: game-src\\PCACHE, or loose beside
Game.exe) into LOOSE.MATP with matbake.py's own rules. The other packs are not touched.

Covered: WEEDGUY.SHP (Chem Spray infantry), the Nod sensor array NADPSA/NTDPSA and their buildups, the
Tiberium-mutated trees TREEnnTC/TREEnnTI (.TEM/.SNO), the garrison barricade GARBARR.SHP and flag GARFLAG.SHP.
Each loose SHP is first written in modernization\\graphics' layout (frame PNGs, house masks, meta.json) under
modernization\\graphics_loose, exactly as extract_all.py writes it, then baked by matbake.bake_shp.

    py bake_loose.py [--out DIR]   bake and write DIR\\LOOSE.MATP (default: the installed game's MatMaps)
    py bake_loose.py --check       first prove the path: re-extract SLAV.SHP and E1.SHP from modernization\\graphics
                                and bake them; the result must equal INFANTRY.MATP's entries byte for byte.
"""
import os, sys, json, glob, struct, re

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "graphics"))
sys.path.insert(0, os.path.join(HERE, ".."))
from sunpaths import GAME as _GAME, DEV as _DEV  # noqa: E402
import matbake  # noqa: E402
import ntcompress  # noqa: E402
from gcommon import read_shp, shp_frame_rgba_mask, write_png, pal_from_bytes  # noqa: E402

GAME = os.path.normpath(_GAME)
MOD = os.path.join(os.path.normpath(_DEV), "modernization")
SOURCES = [os.path.join(os.path.normpath(_DEV), "game-src", "PCACHE"), GAME]     # Project art: the packed source first, then a loose copy.
OUT_GFX = os.path.join(MOD, "graphics_loose")
PALDIR = os.path.join(MOD, "graphics", "palettes")
PACK = os.path.join(GAME, "MatMaps", "LOOSE.MATP")

# Barricade and flag: structures for the normal, AO and spec, but never glowing (a flag is cloth in house colour).
matbake.PARAMS["buildings_noem"] = dict(matbake.PARAMS["buildings"], no_emissive=True)


def pal(name):
    return pal_from_bytes(open(os.path.join(PALDIR, name), "rb").read())


def extract(src, out_dir, name, cat, palname):
    """One SHP in extract_all.py's layout; returns (sdir, meta)."""
    d = open(src, "rb").read()
    p = pal(palname)
    want_mask = cat in ("buildings", "infantry", "units", "aircraft")
    W, H, fr = read_shp(d)
    half = len(fr) // 2
    shadow_half = cat in ("infantry", "units", "aircraft")
    os.makedirs(out_dir, exist_ok=True)
    fl = []
    for k, f in enumerate(fr):
        if not f["w"] or not f["h"]:
            fl.append(dict(i=k, empty=True))
            continue
        rgba, mask = shp_frame_rgba_mask(f, p, want_mask)
        shadow = shadow_half and k >= half
        if shadow:
            fl.append(dict(i=k, x=f["x"], y=f["y"], w=f["w"], h=f["h"], shadow=True, mask=False, ok=f["ok"]))
            continue        # Never baked; extract_all.py writes them to shadow\.
        fp = os.path.join(out_dir, "frame_%04d.png" % k)
        write_png(fp, f["w"], f["h"], rgba, 6)
        has_mask = False
        if mask is not None and any(mask):
            write_png(fp[:-4] + "_mask.png", f["w"], f["h"], mask, 0)
            has_mask = True
        fl.append(dict(i=k, x=f["x"], y=f["y"], w=f["w"], h=f["h"], shadow=False, mask=has_mask, ok=f["ok"]))
    meta = dict(name=name, source="loose:" + os.path.basename(src), kind="SHP", category=cat, palette=palname,
                canvas=[W, H], frame_count=len(fr), shadow_second_half=shadow_half, frames=fl)
    json.dump(meta, open(os.path.join(out_dir, "meta.json"), "w"), indent=1)
    return out_dir, meta


def pack_raw(path, name):
    data = open(path, "rb").read()
    magic, ver, count, index_at = struct.unpack_from(matbake.HEADER_FMT, data, 0)
    for k in range(count):
        nm, off, csz, rsz, W, H, nf, cat, codec, _fl = struct.unpack_from(matbake.ENTRY_FMT, data, index_at + k * matbake.ENTRY_SIZE)
        if nm.rstrip(b"\0").decode() == name:
            return ntcompress.decompress(codec, data[off:off + csz], rsz), cat
    return None, None


def check():
    scratch = os.path.join(OUT_GFX, "_check")
    ok = True
    for nm in ("SLAV.SHP", "E1.SHP"):
        g = nm.split(".")[0]
        src = os.path.join(MOD, "graphics", "infantry", g, nm, nm + ".SHP")
        sdir, meta = extract(src, os.path.join(scratch, nm), nm, "infantry", "UNITTEM.PAL")
        got = matbake.bake_shp(("infantry", sdir, meta))
        mine = ntcompress.decompress(got["codec"], got["comp"], got["raw"])
        ref, cat = pack_raw(os.path.join(GAME, "MatMaps", "INFANTRY.MATP"), nm)
        same = ref == mine and cat == got["cat"]
        ok = ok and same
        print("check %s: %s (%d bytes)" % (nm, "identical to INFANTRY.MATP" if same else "DIFFERS", len(mine)), flush=True)
    return ok


def jobs():
    out = []
    def add(file, cat, group, palname, bake_cat=None):
        for folder in SOURCES:
            src = os.path.join(folder, file)
            if os.path.exists(src):
                out.append((src, file.upper(), cat, group, palname, bake_cat or cat))
                break
    add("WEEDGUY.SHP", "infantry", "WEEDGUY", "UNITTEM.PAL")
    for f in ("NADPSA.SHP", "NTDPSA.SHP", "NADPSAMK.SHP", "NTDPSAMK.SHP"):
        add(f, "buildings", "NADPSA", "UNITTEM.PAL")
    add("GARBARR.SHP", "buildings", "GARBARR", "UNITTEM.PAL", "buildings_noem")
    add("GARFLAG.SHP", "buildings", "GARFLAG", "UNITTEM.PAL", "buildings_noem")
    trees = set()
    for folder in SOURCES:
        trees.update(os.path.basename(p).upper() for p in glob.glob(os.path.join(folder, "TREE[0-9][0-9]T[CI].*")))
    for f in sorted(trees):
        ext = f.rsplit(".", 1)[1].upper()
        if ext in ("TEM", "SNO"):
            add(f, "terrain_objects", f.split(".")[0].upper(), "ISOSNO.PAL" if ext == "SNO" else "ISOTEM.PAL", "objects")
    return out


def main():
    if "--check" in sys.argv and not check():
        print("check failed: nothing written", flush=True)
        sys.exit(1)
    entries = []
    for src, name, cat, group, palname, bake_cat in jobs():
        sdir, meta = extract(src, os.path.join(OUT_GFX, cat, group, name), name, cat, palname)
        e = matbake.bake_shp((bake_cat, sdir, meta))
        entries.append(e)
        print("%-14s %-15s %3d frames, %3d with data" % (name, bake_cat, e["frames"], e["have"]), flush=True)
    pack = PACK
    if "--out" in sys.argv:
        out_dir = sys.argv[sys.argv.index("--out") + 1]
        os.makedirs(out_dir, exist_ok=True)
        pack = os.path.join(out_dir, "LOOSE.MATP")
    matbake.write_pack(pack, entries)
    d = matbake.read_pack(pack)
    print("%s: %d entries, %d frames with data, raw %.2f MB, file %.2f MB, decodes %d" % (
        pack, len(entries), sum(e["have"] for e in entries), sum(e["raw"] for e in entries) / 1048576.0,
        os.path.getsize(pack) / 1048576.0, len(d)), flush=True)
    rp = os.path.join(os.path.dirname(pack), "bake_report.json")
    try:
        rep = json.load(open(rp))
    except (OSError, ValueError):
        rep = {}
    rep.setdefault("report", {})["LOOSE"] = dict(entries=len(entries), frames_with_data=sum(e["have"] for e in entries),
                                                  raw=sum(e["raw"] for e in entries), packed=os.path.getsize(pack))
    json.dump(rep, open(rp, "w"), indent=1)


if __name__ == "__main__":
    main()

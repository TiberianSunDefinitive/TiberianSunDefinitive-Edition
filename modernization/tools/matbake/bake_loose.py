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
import argparse, glob, json, os, pickle, re, struct, sys, types, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "graphics"))
sys.path.insert(0, os.path.join(HERE, ".."))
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
from sunpaths import GAME as _GAME, DEV as _DEV  # noqa: E402
import matbake  # noqa: E402
import ntcompress  # noqa: E402
from gcommon import read_shp, shp_frame_rgba_mask, write_png, pal_from_bytes  # noqa: E402

GAME = os.path.normpath(_GAME)
MOD = os.path.join(os.path.normpath(_DEV), "modernization")
SOURCES = [os.path.join(os.path.normpath(_DEV), "game-src", "PCACHE"), GAME,     # Project art: the packed source first, then a loose copy.
           os.path.join(os.path.normpath(_DEV), "modernization", "graphics", "onelane_bridge", "stage", "PCACHE")]     # OLOBRDG before its release step.
ANIM_GFX = os.path.join(MOD, "graphics", "anims")
MIX_INDEX = os.path.join(MOD, "tools", "mix", "index.pkl")
OUT_GFX = os.path.join(MOD, "graphics_loose")
PALDIR = os.path.join(MOD, "graphics", "palettes")
PACK = os.path.join(GAME, "MatMaps", "LOOSE.MATP")

# Barricade and flag: structures for the normal, AO and spec, but never glowing (a flag is cloth in house colour).
matbake.PARAMS["buildings_noem"] = dict(matbake.PARAMS["buildings"], no_emissive=True)
# Tunnel roofs (TUNTOP01..04): dirt/rock/snow terrain props using ISO palette, no fake emissive glow.
matbake.PARAMS["objects_noem"] = dict(matbake.PARAMS["objects"], no_emissive=True)
# Wood low bridges of 2 lanes (NLOBRDG01..28, NLOBRDGE1..4) and 1 lane (OLOBRDG, the same numbers): matte wood & stone overlays, no emissive glow.
matbake.PARAMS["overlays_noem"] = dict(matbake.PARAMS["overlays"], no_emissive=True)
_MIX_STORE = None


def _tsid(name):
    b = name.upper().encode()
    l = len(b)
    a = l >> 2 << 2
    if l & 3:
        b += bytes([l - a]) + bytes([b[a]]) * (3 - (l & 3))
    return zlib.crc32(b) & 0xFFFFFFFF


def _mix_bytes(filename):
    global _MIX_STORE
    if _MIX_STORE is None and os.path.exists(MIX_INDEX):
        _, _MIX_STORE = pickle.load(open(MIX_INDEX, "rb"))
    if not _MIX_STORE:
        return None
    key = _tsid(filename)
    for ents in _MIX_STORE.values():
        if key in ents:
            return ents[key]
    return None


def pal(name):
    return pal_from_bytes(open(os.path.join(PALDIR, name), "rb").read())


def extract(src, out_dir, name, cat, palname):
    """One SHP (path or raw bytes) in extract_all.py's layout; returns (sdir, meta)."""
    if isinstance(src, (bytes, bytearray)):
        d = bytes(src)
        src_label = "mix:" + name
    else:
        d = open(src, "rb").read()
        src_label = "loose:" + os.path.basename(src)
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
    meta = dict(name=name, source=src_label, kind="SHP", category=cat, palette=palname,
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
    seen = set()
    def add(file, cat, group, palname, bake_cat=None):
        up = file.upper()
        if up in seen:
            return
        for folder in SOURCES:
            src = os.path.join(folder, up)
            if os.path.exists(src):
                seen.add(up)
                out.append((src, up, cat, group, palname, bake_cat or cat))
                return
        anim_shp = os.path.join(ANIM_GFX, group, up, up + ".SHP")
        if os.path.exists(anim_shp):
            seen.add(up)
            out.append((anim_shp, up, cat, group, palname, bake_cat or cat))
            return
        raw = _mix_bytes(up)
        if raw is not None:
            seen.add(up)
            out.append((raw, up, cat, group, palname, bake_cat or cat))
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
    for ext in ("TEM", "SNO"):
        add("BIGBLUE." + ext, "terrain_objects", "BIGBLUE", "ANIM.PAL", "objects")
    for idx in range(1, 5):
        for ext in ("TEM", "SNO"):
            add("CRYSTAL%d.%s" % (idx, ext), "terrain_objects", "CRYSTAL%d" % idx, "ANIM.PAL", "objects")
    for idx in range(1, 5):
        for ext in ("TEM", "SNO"):
            add("TUNTOP0%d.%s" % (idx, ext), "terrain_objects", "TUNTOP0%d" % idx,
                "ISOSNO.PAL" if ext == "SNO" else "ISOTEM.PAL", "objects_noem")
    add("DROPPOD.SHP", "terrain_objects", "DROPPOD", "ANIM.PAL", "objects")
    add("DROPPOD2.SHP", "terrain_objects", "DROPPOD2", "ANIM.PAL", "objects")
    for idx in range(1, 29):
        for ext in ("TEM", "SNO"):
            add("NLOBRDG%02d.%s" % (idx, ext), "overlays", "NLOBRDG%02d" % idx,
                "ISOSNO.PAL" if ext == "SNO" else "ISOTEM.PAL", "overlays_noem")
    for idx in range(1, 5):
        for ext in ("TEM", "SNO"):
            add("NLOBRDGE%d.%s" % (idx, ext), "overlays", "NLOBRDGE%d" % idx,
                "ISOSNO.PAL" if ext == "SNO" else "ISOTEM.PAL", "overlays_noem")
    for idx in range(1, 29):
        for ext in ("TEM", "SNO"):
            add("OLOBRDG%02d.%s" % (idx, ext), "overlays", "OLOBRDG%02d" % idx,
                "ISOSNO.PAL" if ext == "SNO" else "ISOTEM.PAL", "overlays_noem")
    for idx in range(1, 5):
        for ext in ("TEM", "SNO"):
            add("OLOBRDGE%d.%s" % (idx, ext), "overlays", "OLOBRDGE%d" % idx,
                "ISOSNO.PAL" if ext == "SNO" else "ISOTEM.PAL", "overlays_noem")
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.dirname(PACK))
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--verify", action="store_true")
    args = ap.parse_args()
    if args.check and not check():
        print("check failed: nothing written", flush=True)
        sys.exit(1)
    entries = []
    srcs = []
    for src, name, cat, group, palname, bake_cat in jobs():
        sdir, meta = extract(src, os.path.join(OUT_GFX, cat, group, name), name, cat, palname)
        e = matbake.bake_shp((bake_cat, sdir, meta))
        entries.append(e)
        srcs.append((name, meta))
        print("%-14s %-15s %3d frames, %3d with data" % (name, bake_cat, e["frames"], e["have"]), flush=True)
    os.makedirs(args.out, exist_ok=True)
    pack = os.path.join(args.out, "LOOSE.MATP")
    matbake.write_pack(pack, entries)
    d = matbake.read_pack(pack)
    if args.verify:
        for name, meta in srcs:
            assert name in d, "missing from pack: " + name
            e = d[name]
            assert (e["W"], e["H"], len(e["frames"])) == (meta["canvas"][0], meta["canvas"][1], meta["frame_count"]), name
        print("verified %s: all %d entries match canvas/frame_count" % (pack, len(d)), flush=True)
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

r"""Extract the GDI / Nod unit voice lines of Command & Conquer 3: Tiberium Wars (read only on the install).

Run:  py -I cnc3_extract.py [--game "C:/Program Files/EA Games/Command Conquer 3 Tiberium Wars"]
                            [--out C:/Westwood/SUN/Reference/Voices/CNC3] [--work C:/Westwood/SUN/modernization/work_cnc3]

What it does (format notes are in Reference/Voices/CNC3/README.md):
  1. reads the BIG4 indexes of Core/*/ and EnglishAudio/*/ (base archive first, patches after);
  2. takes the newest English manifest (EnglishAudio/1.7/patch7.big: global_english_7.manifest) - every patch
     manifest is a complete manifest, so applying the patches means "use the newest one, and for every asset take
     the streamed-data file that this manifest names, from whichever archive holds it (newest archive first)";
  3. selects the unit voice events  AudioEvent:<GDI|NOD>_<Unit>_Voice<Event>  and the AudioFile assets they
     reference (plus AudioFile assets named like unit voices that no event references: reported as unreferenced);
  4. copies each .cdata out (decompressing it when it is RefPack packed), decodes it with ffmpeg (ea_cdata demuxer,
     EA XAS ADPCM) to 16 bit PCM WAV, and writes  voice/<SIDE>_<Unit>/<AudioFile name>.wav  plus voice_index.csv.
Nothing is written inside the game folder. No network access.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV, WORK as _SUN_WORK
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import argparse, collections, csv, glob, os, re, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cnc3_big, cnc3_refpack, cnc3_manifest

FFMPEG = r"C:/Program Files/Topaz Labs LLC/Topaz Video/ffmpeg.exe"
GAME = r"C:/Program Files/EA Games/Command Conquer 3 Tiberium Wars"
OUT = (_SUN_WORK + '/Reference/Voices/CNC3')
WORK = (_SUN_DEV + '/modernization/work_cnc3')

VOICE_EVENT = re.compile(r"^AudioEvent:(GDI|NOD)_(.+?)_Voice(.*)$", re.I)
UNIT_ALIAS = {"emmisary": "Emissary", "firehawk": "Firehawk"}      # game typos / case variants merged
ORPHAN_NAME = re.compile(r"^(GU|NU)[A-Za-z0-9]+_Voi", re.I)         # unit voice file names (G/N + U + unit + _Voi...)
ORPHAN_UNIT = {"gucomma": "GDI_Commando", "guengin": "GDI_Engineer", "gugrena": "GDI_GrenadierSoldier",
               "guharve": "GDI_Harvester", "gujugge": "GDI_Juggernaught", "gumammo": "GDI_MammothTank",
               "gumcv": "GDI_MCV", "gumissi": "GDI_MissileSoldier", "guorca": "GDI_Orca", "gupitbu": "GDI_Pitbull",
               "gupreda": "GDI_PredatorTank", "gurifle": "GDI_RifleSoldier", "gusurve": "GDI_Surveyor",
               "guzonet": "GDI_ZoneTrooper", "guapc": "GDI_GuardianAPC",
               "nuavata": "NOD_Avatar", "nublack": "NOD_BlackHand", "nucarry": "NOD_Carryall",
               "nucomma": "NOD_Commando", "nufanat": "NOD_Fanatic", "numcv": "NOD_MCV", "numilit": "NOD_RifleMilitant",
               "nuscorp": "NOD_ScorpionTank"}


def version_key(path):
    m = re.search(r"[\\/](\d+)\.(\d+)[\\/]", path)
    return (int(m.group(1)), int(m.group(2))) if m else (0, 0)


def scan_archives(game):
    """cdata name (no extension) -> (archive path, offset, size) newest archive first; manifests per archive."""
    cdata, manifests = {}, []
    paths = []
    for d in ("Core", "EnglishAudio"):
        paths += glob.glob(os.path.join(game, d, "*", "*.big"))
    paths.sort(key=lambda p: (version_key(p), p))
    for p in paths:
        for name, off, size in cnc3_big.read_index(p):
            base = name.replace("\\", "/").rsplit("/", 1)[-1]
            if base.endswith(".cdata"):
                cdata[base[:-6]] = (p, off, size)               # later (newer) archive overwrites
            elif base.endswith(".manifest"):
                manifests.append((p, off, size, base))
    return cdata, manifests


def read_blob(p, off, size):
    with open(p, "rb") as f:
        f.seek(off)
        return f.read(size)


def newest_manifest(manifests, game):
    best = None
    for p, off, size, base in manifests:
        if os.sep + "EnglishAudio" + os.sep not in p.replace("/", os.sep):
            continue
        k = (version_key(p), p)
        if best is None or k > best[0]:
            best = (k, p, off, size, base)
    return best


def base_manifest(manifests):
    cands = [(version_key(p), p, off, size, base) for p, off, size, base in manifests
             if "EnglishAudio" in p and version_key(p) == (1, 0)]
    return cands[0]


def decode(args):
    blob, wav, tmpdir, tag = args
    src = os.path.join(tmpdir, tag + ".cdata")
    if blob[:2] == b"\x10\xfb":
        blob = cnc3_refpack.decompress(blob)
    with open(src, "wb") as f:
        f.write(blob)
    nsamp = struct.unpack(">I", blob[4:8])[0]            # header: sample count (the XAS blocks are padded to 128)
    # the format is forced: ffmpeg's probe rejects a few valid streams (e.g. NUFlame_VoiMoved)
    r = subprocess.run([FFMPEG, "-hide_banner", "-loglevel", "error", "-y", "-f", "ea_cdata", "-i", src,
                        "-af", "atrim=end_sample=%d" % nsamp, "-c:a", "pcm_s16le", wav],
                       capture_output=True, text=True)
    os.remove(src)
    ok = r.returncode == 0 and os.path.exists(wav) and os.path.getsize(wav) > 44
    return ok, (r.stderr.strip()[:300] if not ok else ""), blob[:4].hex()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", default=GAME)
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--work", default=WORK)
    ap.add_argument("--limit", type=int, default=0)
    a = ap.parse_args()

    cdata, manifests = scan_archives(a.game)
    print("cdata files found in Core + EnglishAudio archives:", len(cdata))
    nk, np_, noff, nsize, nbase = newest_manifest(manifests, a.game)
    print("newest English manifest:", os.path.relpath(np_, a.game), nbase)
    new = cnc3_manifest.load(read_blob(np_, noff, nsize))
    bp, boff, bsize, bbase = base_manifest(manifests)[1:]
    old = cnc3_manifest.load(read_blob(bp, boff, bsize))
    by_id = {(x.type_id, x.instance_id): x for x in new}
    old_id = {(x.type_id, x.instance_id): x for x in old}

    # ---- voice events and the audio files they reference
    files = collections.OrderedDict()                # id -> dict(asset, events[(side, unit, event, full)])
    for ev in new:
        m = VOICE_EVENT.match(ev.name)
        if not m:
            continue
        side, unit, event = m.group(1).upper(), m.group(2), m.group(3)
        unit = UNIT_ALIAS.get(unit.lower(), unit)
        for r in ev.refs:
            af = by_id.get(r)
            if af is None or not af.name.startswith("AudioFile:"):
                continue
            d = files.setdefault(r, {"asset": af, "events": []})
            d["events"].append((side, unit, event, ev.name[len("AudioEvent:"):]))
    referenced = len(files)
    for x in new:                                   # unit voice files that no event references
        if x.name.startswith("AudioFile:") and (x.type_id, x.instance_id) not in files:
            n = x.name[len("AudioFile:"):]
            if ORPHAN_NAME.match(n):
                pre = n.split("_")[0].lower()
                full = ORPHAN_UNIT.get(pre)
                if not full:
                    print("orphan with unknown unit:", n)
                    continue
                side, unit = full.split("_", 1)
                ab = re.sub(r"[a-z]$", "", n.split("_Voi", 1)[1])
                ab = {"SelBat": "SelectBattle", "MovAtt": "MoveAttack"}.get(ab, ab)
                files[(x.type_id, x.instance_id)] = {"asset": x, "events": [(side, unit, ab, "")], "orphan": True}
    print("voice files: %d referenced by events + %d unreferenced" % (referenced, len(files) - referenced))

    # ---- changes the patches made to voice lines
    changed = [x["asset"].name for k, x in files.items() if k in old_id and old_id[k].instance_hash != x["asset"].instance_hash]
    added = [x["asset"].name for k, x in files.items() if k not in old_id]
    old_ev = {(e.type_id, e.instance_id): e for e in old if VOICE_EVENT.match(e.name)}
    new_ev = {(e.type_id, e.instance_id): e for e in new if VOICE_EVENT.match(e.name)}
    print("patch effect on voice lines: %d replaced files, %d new files, %d new voice events, %d voice events changed"
          % (len(changed), len(added), len(set(new_ev) - set(old_ev)),
             sum(1 for k in new_ev if k in old_ev and old_ev[k].refs != new_ev[k].refs)))

    # ---- extract + decode
    jobs, rows, missing = [], [], []
    tmpdir = tempfile.mkdtemp(prefix="cnc3_", dir=a.work)
    os.makedirs(a.work, exist_ok=True)
    used_paths = set()
    items = list(files.items())
    if a.limit:
        items = items[:a.limit]
    for k, x in items:
        af = x["asset"]
        n = af.name[len("AudioFile:"):]
        ev = x["events"]
        side, unit = ev[0][0], ev[0][1]
        cname = af.cdata_name()
        if cname not in cdata:
            missing.append(n)
            continue
        folder = "%s_%s" % (side, unit)
        rel = "voice/%s/%s.wav" % (folder, n)
        if rel.lower() in used_paths:
            rel = "voice/%s/%s_%s.wav" % (folder, n, "%08x" % af.instance_id)
        used_paths.add(rel.lower())
        wav = os.path.join(a.out, rel.replace("/", os.sep))
        os.makedirs(os.path.dirname(wav), exist_ok=True)
        p, off, size = cdata[cname]
        blob = read_blob(p, off, size)
        jobs.append(((blob, wav, tmpdir, "%08x" % af.instance_id), dict(
            rel_path=rel, asset_name=n, side=side, unit=unit,
            event=ev[0][2], audio_event=ev[0][3],
            also_events=";".join(e[3] for e in ev[1:]) if not x.get("orphan") else "",
            referenced="no" if x.get("orphan") else "yes",
            cdata=cname + ".cdata", archive=os.path.relpath(p, a.game).replace("\\", "/"))))
    print("decoding %d files with ffmpeg ..." % len(jobs))
    with ThreadPoolExecutor(max_workers=8) as ex:
        results = list(ex.map(lambda j: decode(j[0]), jobs))
    fail, hdrs = [], collections.Counter()
    for (j, row), (ok, err, hdr) in zip(jobs, results):
        row["decoded"] = "yes" if ok else "no"
        hdrs[hdr[:4]] += 1
        if ok:
            rows.append(row)
        else:
            fail.append((row["asset_name"], err))
            rows.append(row)
    try:
        os.rmdir(tmpdir)
    except OSError:
        pass
    # ---- write the index
    idx = os.path.join(a.out, "voice_index.csv")
    cols = ["rel_path", "asset_name", "side", "unit", "event", "audio_event", "also_events", "referenced", "cdata",
            "archive", "decoded"]
    rows.sort(key=lambda r: (r["side"], r["unit"].lower(), r["event"], r["asset_name"]))
    with open(idx, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, cols)
        w.writeheader()
        w.writerows(rows)
    print("wrote", idx, len(rows), "rows")
    print("first bytes of the decompressed streams (hex of 2 bytes):", dict(hdrs.most_common(8)))
    print("referenced files with no .cdata anywhere:", len(missing), missing[:10])
    print("decode failures:", len(fail))
    for n, e in fail[:20]:
        print("  FAIL", n, e)
    with open(os.path.join(a.work, "extract_report.txt"), "w") as f:
        f.write("manifest %s\nmissing %s\nfail %s\nchanged %s\nadded %s\n" % (nbase, missing, fail, changed, added))


if __name__ == "__main__":
    main()

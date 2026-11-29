"""Generated EVA lines delivered RAW, in the manner of the CABAL lines (cabal_cutscenes/cc_raw.py, f22-cabal-raw.md).

The user (20 November): "EVA voice lines should probably be "raw" like CABAL's too, compression is noticeable."
Each generated EVA line gets the model take that was chosen for it before (pass 1, pass 2 or h22; no new generation), delivered
with cc_raw.deliver(): trim (pass2_dsp.clean24), soxr VHQ 24000 -> 22050 Hz, ONE gain, mono 16-bit PCM. No EQ, no low-pass,
no compressor, no limiter. The gain aims at -20.9 LUFS (the median of the original EVA announcer lines, original_profile.json,
which is also where the finished EVA lines sit today) and never lifts the highest sample above -0.5 dBFS.
The owner-made clips (pass "user") and every original Westwood file are left alone.

Run with the OmniVoice venv, -I:  build | install | verify | page | all
Writes under modernization/audio_library/eva_raw (and, for install only, Speech/EVA, Speech/lines.csv and the backup folder).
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
import base64, csv, hashlib, html, json, os, shutil, sys
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"; os.environ["HF_HUB_OFFLINE"] = "1"
os.environ["TRANSFORMERS_OFFLINE"] = "1"
import numpy as np, soundfile as sf
TOOLS = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\audio')
sys.path.insert(0, os.path.join(TOOLS, "voicegen")); sys.path.insert(0, os.path.join(TOOLS, "cabal_cutscenes"))
import cc_raw

SUN = r"C:\Westwood\SUN"; SPEECH = os.path.join(SUN, "Speech"); WORK = os.path.join(SPEECH, "_work")
OUT = os.path.join(SUN, "modernization", "audio_library", "eva_raw")
BACKUP = os.path.join(SPEECH, "EVA_backup_2026-11-20_before_raw")
TARGET_LUFS = -20.9; CEIL_DB = cc_raw.CEIL_DB; SR = cc_raw.SR; BUFFER = cc_raw.BUFFER; HARD = cc_raw.HARD
cc_raw.TARGET_LUFS = TARGET_LUFS          # deliver() reads this module constant; everything else in it is unchanged

def md5(p): return hashlib.md5(open(p, "rb").read()).hexdigest()

def lines():
    """every generated EVA line in Speech/lines.csv, with the raw take it was finished from"""
    f2 = {v["id"]: v for v in json.load(open(os.path.join(WORK, "pass2", "final.json"))).values() if v["voice"] == "EVA"}
    fh = json.load(open(os.path.join(WORK, "h22_eva", "final.json"))); out = []
    for r in csv.DictReader(open(os.path.join(SPEECH, "lines.csv"), encoding="utf-8")):
        if r["voice"] != "EVA" or r["pass"] == "user": continue
        i = r["id"]
        if i == "VOX_CRATE_INVULN": src, take, raw = "pass 1", "VOX_CRATE_INVULN_t1", os.path.join(WORK, "raw", "EVA", "VOX_CRATE_INVULN_t1.wav")
        elif r["pass"] in ("2", "raw_eva") and i in f2: src, take, raw = "pass 2", f2[i]["take"], os.path.join(WORK, "pass2", "raw", "EVA", f2[i]["take"] + ".wav")
        elif r["pass"] in ("h22", "raw_eva") and i in fh: src, take, raw = "h22", fh[i]["take"], os.path.join(WORK, "h22_eva", "raw", fh[i]["take"] + ".wav")
        else: raise SystemExit(f"no raw take known for {i} (pass {r['pass']})")
        assert os.path.isfile(raw), raw
        out.append(dict(id=i, text=r["text"], source=src, take=take, raw=raw, old_status=r["status"]))
    return out

def one(L, pass2_asr, edge_info, longest_silence, lufs):
    """deliver one take raw, write it and measure it"""
    raw, sr = sf.read(L["raw"], dtype="float32"); assert sr == 24000, L["raw"]
    y, info = cc_raw.deliver(raw, L["text"]); y = np.clip(y, -1, 1)
    fn = os.path.join(OUT, "installed", L["id"] + ".wav"); sf.write(fn, y, SR, subtype="PCM_16")
    q, _ = sf.read(fn, dtype="float32"); i = sf.info(fn)
    heard = pass2_asr.transcribe(q, SR); heard_u = pass2_asr.transcribe_unpadded(q, SR); want = cc_raw.norm(L["text"])
    old = os.path.join(BACKUP if os.path.isfile(os.path.join(BACKUP, L["id"] + ".wav")) else os.path.join(SPEECH, "EVA"), L["id"] + ".wav")
    o, osr = sf.read(old, dtype="float64")
    e = edge_info(q, SR)
    m = dict(L, seconds=round(len(q) / SR, 3), bytes=os.path.getsize(fn), format_ok=(i.samplerate, i.channels, i.subtype, i.format) == (22050, 1, "PCM_16", "WAV"),
             lufs=round(float(lufs(q.astype(np.float64), SR)), 2), peak_db=round(float(20 * np.log10(np.abs(q).max() + 1e-12)), 2), gain_db=info["gain_db"],
             lufs_short=info["lufs_short"], model_peak_db=info["model_peak_db"], raw_full_scale=int((np.abs(raw) >= 0.99997).sum()),
             clipped_samples=int((np.abs(q) >= 0.99997).sum()), onset=round(info["onset"], 3), truncated=bool(info["truncated"]), tail_after=round(e["tail_after"], 3),
             silence=round(float(longest_silence(q, SR)), 2), heard=heard, heard_unpadded=heard_u, exact=cc_raw.norm(heard) == want,
             exact_unpadded=cc_raw.norm(heard_u) == want, homophone=cc_raw.norm(heard) == want and pass2_asr.norm(heard) != pass2_asr.norm(L["text"]),
             old_seconds=round(len(o) / osr, 3), old_lufs=round(float(lufs(o, osr)), 2), old_peak_db=round(float(20 * np.log10(np.abs(o).max() + 1e-12)), 2),
             crest_db=round(float(20 * np.log10(np.abs(q).max() / np.sqrt(np.mean(q.astype(np.float64) ** 2)))), 1),
             old_crest_db=round(float(20 * np.log10(np.abs(o).max() / np.sqrt(np.mean(o ** 2)))), 1), wav="installed/" + L["id"] + ".wav")
    m["fails"] = [x for x in [
        None if m["format_ok"] else "format", None if m["bytes"] <= BUFFER and m["seconds"] <= HARD else f'{m["seconds"]} s / {m["bytes"]} bytes over the engine limit',
        None if m["clipped_samples"] == 0 and m["peak_db"] <= CEIL_DB + 0.05 else "clipped", None if m["exact"] else f'heard "{heard.strip()}"',
        None if m["silence"] <= 0.5 else f'{m["silence"]} s silence inside', "model output ends while the last word sounds" if m["truncated"] else None] if x]
    return m

def build():
    import pass2_asr
    from pass2_metrics import edge_info
    from dsp import longest_silence
    from measure import lufs
    os.makedirs(os.path.join(OUT, "installed"), exist_ok=True); man = []
    import pass2_run
    SC = {"pass 2": (os.path.join(WORK, "pass2", "scores_EVA.json"), os.path.join(WORK, "pass2", "raw", "EVA")),
          "h22": (os.path.join(WORK, "h22_eva", "scores.json"), os.path.join(WORK, "h22_eva", "raw"))}
    for L in lines():
        m = one(L, pass2_asr, edge_info, longest_silence, lufs)
        if any(f.startswith("heard") for f in m["fails"]) and L["source"] in SC:
            # the take finished before is not heard right once raw: the next take of the same line in pass 2's own rank order that passes raw
            sc = json.load(open(SC[L["source"]][0])); first = m
            alts = sorted([(k, v) for k, v in sc.items() if k.split("__")[0] == L["id"] and k != L["take"] and v["within_len"] and not v["truncated"]], key=lambda kv: pass2_run.rank(kv[1]))
            tried = 0; padded_only = None
            for k, v in alts:
                fn = os.path.join(SC[L["source"]][1], k + ".wav")
                if not os.path.isfile(fn): continue
                m2 = one(dict(L, take=k, raw=fn, source=L["source"] + ", other take"), pass2_asr, edge_info, longest_silence, lufs); tried += 1
                print("  try", k, m2["fails"], m2["heard_unpadded"], flush=True)
                if not m2["fails"] and m2["exact_unpadded"]: m = m2; break
                if not m2["fails"] and padded_only is None: padded_only = m2
            if m is first:      # none heard right both ways: as cc_raw's gate, the padded hearing decides; else the first take stays. Its file is written again
                m = one(dict(L, take=padded_only["take"], raw=padded_only["raw"], source=padded_only["source"]) if padded_only else L, pass2_asr, edge_info, longest_silence, lufs)
            m["first_take"] = dict(take=first["take"], heard=first["heard"], heard_unpadded=first["heard_unpadded"], other_takes_tried=tried)
        man.append(m); print(L["id"], m["seconds"], m["lufs"], m["peak_db"], m["exact"], m["heard"], flush=True)
    json.dump(dict(target_lufs=TARGET_LUFS, ceiling_db=CEIL_DB, lines=man), open(os.path.join(OUT, "manifest.json"), "w", encoding="utf-8"), indent=1)
    cols = ["id", "text", "source", "take", "seconds", "bytes", "lufs", "lufs_short", "peak_db", "gain_db", "crest_db", "old_lufs", "old_peak_db", "old_crest_db",
            "old_seconds", "heard", "heard_unpadded", "exact", "exact_unpadded", "homophone", "onset", "truncated", "silence", "raw_full_scale", "fails"]
    with open(os.path.join(OUT, "manifest.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, cols, extrasaction="ignore"); w.writeheader()
        for m in man: w.writerow(dict(m, fails="; ".join(m["fails"])))
    print(len(man), "lines,", sum(not m["fails"] for m in man), "pass every check")

TOOL = ("SYNTHETIC: OmniVoice (k2-fsa, Apache-2.0 code) fine-tuned checkpoint of the Tiberian Sun EVA/CABAL announcer voices, inference only; "
        "generated locally at the user's request; RAW delivery, no finishing chain (eva_raw/eva_raw.py, same steps as cabal_cutscenes/cc_raw.py)")
def install():
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8"))["lines"]; todo = [m for m in man if not m["fails"]]
    os.makedirs(BACKUP, exist_ok=True); csvp = os.path.join(SPEECH, "lines.csv"); rec = {}
    if not os.path.isfile(os.path.join(BACKUP, "lines.csv")): shutil.copy2(csvp, os.path.join(BACKUP, "lines.csv"))
    for m in todo:                                              # back up all of them first, before anything is replaced
        src = os.path.join(SPEECH, "EVA", m["id"] + ".wav"); dst = os.path.join(BACKUP, m["id"] + ".wav")
        if not os.path.isfile(dst): shutil.copy2(src, dst)
        assert md5(dst) == md5(src) or os.path.isfile(os.path.join(OUT, "install.json")), dst
    rows = list(csv.DictReader(open(csvp, encoding="utf-8"))); cols = list(rows[0].keys()); by = {(r["voice"], r["id"]): r for r in rows}
    for m in todo:
        assert by[("EVA", m["id"])]["pass"] != "user"
        dst = os.path.join(SPEECH, "EVA", m["id"] + ".wav"); shutil.copyfile(os.path.join(OUT, m["wav"]), dst); rec[m["id"]] = md5(dst)
        r = by[("EVA", m["id"])]
        settings = r["settings"].split("; RAW:")[0]
        r.update(duration_s=round(m["seconds"], 2), source_tool=TOOL,
                 settings=settings + f"; RAW: take {m['take']} ({m['source']}), start and end trim only, soxr VHQ 24000->22050 Hz, one gain of {m['gain_db']} dB "
                          f"(target {TARGET_LUFS} LUFS, peak ceiling {CEIL_DB} dBFS), no EQ, low-pass, compressor or limiter",
                 notes=f"ASR '{m['heard'].strip()}'; {m['lufs']} LUFS; peak {m['peak_db']} dBFS; finished file kept in Speech/{os.path.basename(BACKUP)}",
                 checks="all checks passed")
        r["pass"] = "raw_eva"
    with open(csvp, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, cols); w.writeheader(); w.writerows(rows)
    json.dump(dict(installed=rec, not_installed=[m["id"] for m in man if m["fails"]], backup=BACKUP), open(os.path.join(OUT, "install.json"), "w"), indent=1)
    print("installed", len(todo), "of", len(man), "backup", BACKUP)

def verify():
    """re-read Speech/EVA as installed: format, size, clipping, words, and that the backup holds the finished file"""
    import pass2_asr
    from measure import lufs
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8"))["lines"]; res = []
    for m in man:
        fn = os.path.join(SPEECH, "EVA", m["id"] + ".wav"); i = sf.info(fn); y, sr = sf.read(fn, dtype="float32")
        heard = pass2_asr.transcribe(y, sr)
        r = dict(id=m["id"], bytes=os.path.getsize(fn), format_ok=(i.samplerate, i.channels, i.subtype, i.format) == (22050, 1, "PCM_16", "WAV"),
                 same_as_built=md5(fn) == md5(os.path.join(OUT, m["wav"])), backup_differs=md5(os.path.join(BACKUP, m["id"] + ".wav")) != md5(fn),
                 peak_db=round(float(20 * np.log10(np.abs(y).max())), 2), clipped=int((np.abs(y) >= 0.99997).sum()), lufs=round(float(lufs(y.astype(np.float64), sr)), 2),
                 heard=heard, exact=cc_raw.norm(heard) == cc_raw.norm(m["text"]))
        r["ok"] = r["format_ok"] and r["bytes"] <= BUFFER and r["same_as_built"] and r["backup_differs"] and r["clipped"] == 0 and r["exact"]
        res.append(r)
        if not r["ok"]: print("FAIL", r)
    json.dump(res, open(os.path.join(OUT, "verify_installed.json"), "w"), indent=1)
    print(len(res), "checked,", sum(r["ok"] for r in res), "ok; max bytes", max(r["bytes"] for r in res), "; max peak", max(r["peak_db"] for r in res))

def page():
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8"))["lines"]; clips = {}; esc = html.escape
    def btn(path, key, label):
        clips.setdefault(key, base64.b64encode(open(path, "rb").read()).decode())
        return f'<button class="pl" data-f="{esc(key)}">&#9654; {esc(label)}</button>'
    def row(m):
        mark = '<span class="ok">heard exactly</span>' if m["exact"] else f'<span class="bad">heard "{esc(m["heard"].strip())}"</span>'
        if m["homophone"]: mark += f' (written "{esc(m["heard"].strip())}", the same sound)'
        c1 = (f'<div class="cell"><span class="lab">Raw (installed now), {m["source"]} take</span>{btn(os.path.join(OUT, m["wav"]), "raw/" + m["id"], "Play raw")}'
              f'<br>{m["seconds"]:.2f} s, {m["lufs"]} LUFS, peak {m["peak_db"]} dBFS, {mark}</div>')
        c2 = (f'<div class="cell"><span class="lab">Finished (installed until now)</span>{btn(os.path.join(BACKUP, m["id"] + ".wav"), "fin/" + m["id"], "Play finished")}'
              f'<br>{m["old_seconds"]:.2f} s, {m["old_lufs"]} LUFS, peak {m["old_peak_db"]} dBFS</div>')
        return f'<div class="row"><div><b>{esc(m["text"])}</b><div class="id">{esc(m["id"])}</div></div>{c1}{c2}</div>'
    groups = [("Pass 2 and pass 1 lines", [m for m in man if m["source"] != "h22"]), ("Lines added in h22", [m for m in man if m["source"] == "h22"])]
    h = [f'<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>EVA Raw Lines</title><style>{cc_raw.CSS}</style></head><body><main>',
         '<h1>EVA raw lines</h1>',
         '<p>Each generated EVA line: the raw take now in the game beside the finished version that was in the game until now. "Raw" is the model\'s output with only a trim of the silence at both ends, '
         f'a high-quality sample-rate change to 22,050 Hz and one volume setting for the whole file (towards {TARGET_LUFS} LUFS, peak at most {CEIL_DB} dBFS). No EQ, no low-pass, no compressor, no limiter. '
         'The marks come from a speech recogniser and from measurements. Nobody has listened to these yet.</p>',
         f'<p>{len(man)} lines. The two owner-made EVA clips and the original Westwood lines are not changed and not shown.</p>',
         '<div id="bar"><audio id="P" controls></audio><div id="now">Press a Play button.</div></div>']
    for title, ms in groups: h.append(f"<h2>{title} ({len(ms)})</h2>"); h += [row(m) for m in ms]
    h.append("</main><script>var CLIPS=" + json.dumps(clips) + ";\n" + cc_raw.JS + "</script></body></html>")
    t = "\n".join(h); open(os.path.join(OUT, "index.html"), "w", encoding="utf-8").write(t)
    print(len(clips), "clips", len(t) // 1024, "KB", t.count('class="pl"'), "buttons")

if __name__ == "__main__":
    st = sys.argv[1]
    for s in (["build", "install", "verify", "page"] if st == "all" else [st]): globals()[s]()

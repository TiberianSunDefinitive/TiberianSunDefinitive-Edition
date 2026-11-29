"""Copies the finished EVA h22 lines that passed every check from Speech/_work/h22_eva/final/ to Speech/EVA/<id>.wav (a file already there goes to
Speech/EVA_backup_<date>_h22/ first; the owner-made clips are never written) and appends one lines.csv row per new file in both voices (lines.csv is backed up first)."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import csv, datetime, json, os, shutil, sys, wave
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from lines_h22 import ROWS
SPEECH = r"C:\Westwood\SUN\Speech"; W = os.path.join(SPEECH, "_work", "h22_eva"); DAY = datetime.date.today().isoformat()
OWNER = {"VOX_STRUCTURE_GARRISONED", "VOX_KOTH_KING_OF_THE_HILL"}
fin = json.load(open(os.path.join(W, "final.json"))); cab = {d["id"]: d for d in json.load(open(os.path.join(HERE, "install_cabal.json")))}
man = {r["id"]: r for r in csv.DictReader(open((_SUN_DEV.replace("/", "\\") + '\\modernization\\audio_library\\cabal_raw_v3\\manifest.csv'), encoding="utf-8"))}
done = []
for take, vid, text, stem in ROWS:
    e = fin.get(vid)
    if not e or not e["status"].startswith("passed"): continue
    assert vid not in OWNER
    src = os.path.join(W, "final", vid + ".wav"); dst = os.path.join(SPEECH, "EVA", vid + ".wav")
    w = wave.open(src); assert (w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, 22050); w.close(); assert os.path.getsize(src) <= 126000
    if os.path.exists(dst):
        b = os.path.join(SPEECH, f"EVA_backup_{DAY}_h22"); os.makedirs(b, exist_ok=True); shutil.move(dst, os.path.join(b, vid + ".wav"))
    shutil.copy2(src, dst); done.append(vid)
# lines.csv
lc = os.path.join(SPEECH, "lines.csv"); bk = os.path.join(SPEECH, f"lines.csv.bak-{DAY}-h22")
if not os.path.exists(bk): shutil.copy2(lc, bk)
rows = list(csv.DictReader(open(lc, encoding="utf-8"))); fields = list(rows[0].keys()); have = {(r["id"], r["voice"]) for r in rows}
TOOL_E = ("SYNTHETIC: OmniVoice (k2-fsa, Apache-2.0 code) fine-tuned checkpoint of the Tiberian Sun EVA/CABAL announcer voices, inference only; generated locally at the user's request; "
          "pass 2 route (h22_voice/eva_h22.py over voicegen pass2_gen + pass2_dsp.finish2)")
TOOL_C = ("SYNTHETIC: OmniVoice (k2-fsa, Apache-2.0 code) fine-tuned checkpoint of the Tiberian Sun CABAL announcer voice plus separated cutscene lines (cabal_full_v3), inference only; "
          "generated locally at the user's request; RAW delivery, no finishing chain (cabal_cutscenes/cc_raw.py)")
add = []
for take, vid, text, stem in ROWS:
    if (vid, "CABAL") not in have and vid in cab:
        m = man[take]
        add.append(dict(id=vid, voice="CABAL", text=text, status="generated", duration_s=cab[vid]["seconds"], source_tool=TOOL_C,
                        settings=f"checkpoint exp/cabal_full_v3/checkpoint-{m['checkpoint']}; reference 'ann2'; seed {m['seed']}; trim, soxr VHQ resample to 22050 Hz, one gain ({m['gain_db']} dB); no EQ, compressor or limiter; f22 take {take}",
                        notes=f"h22 line, stem {stem}; ASR '{m['transcript'].strip()}'; {m['lufs']} LUFS; peak {m['peak_db']} dBFS", pass_="raw_v3", takes=f"{m['takes_scored']} scored, {m['takes_ok']} passed", checks="all checks passed"))
    if (vid, "EVA") not in have and vid in done:
        e = fin[vid]; c = e["checks"]
        add.append(dict(id=vid, voice="EVA", text=text, status="generated", duration_s=c["dur"], source_tool=TOOL_E,
                        settings=f"checkpoint exp/eva_full_v2/checkpoint-200 (inference only); reference clip 'ann'; steps 64, guidance 2.0, t_shift 0.1, pos_temp 5.0, class_temp 0.0, denoise True; take {e['take'].split('__')[1]} speed {e['speed']} seed {e['seed']}; gen text '{e['gen_text']}'; own start trim and protected tail; tone EQ + low-pass 8500 Hz; -20.9 LUFS",
                        notes=f"h22 line, stem {stem}; ASR '{c['asr']}'; gap {c['gap']} s; {c['wps']} words/s; peak {c['peak']} dBFS; {c['lufs']} LUFS", pass_="h22", takes=f"{e['takes']} scored, {e['takes_good']} passed the take checks",
                        checks="all checks passed" if e["status"] == "passed" else e["status"]))
for a in add: a["pass"] = a.pop("pass_")
with open(lc, "a", encoding="utf-8", newline="") as f:
    wr = csv.DictWriter(f, fieldnames=fields); [wr.writerow({k: a.get(k, "") for k in fields}) for a in add]
print(len(done), "EVA installed;", len(add), "lines.csv rows added")

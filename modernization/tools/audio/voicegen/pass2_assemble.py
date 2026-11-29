"""Pass 2: rewrite Speech/lines.csv from the pass-1 rows that were not regenerated plus the pass-2 results (Speech/_work/pass2/final.json).
Columns: id, voice, text, status, duration_s, source_tool, settings, notes (as in pass 1) + pass (1 untouched / 2 regenerated / user), takes, checks.
Run: OmniVoice venv python -I pass2_assemble.py"""
import csv, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import soundfile as sf
from common import WORK, SPEECH, PRESETS, OMNI
from pass2_gen import REFS
HERE = os.path.dirname(os.path.abspath(__file__)); P2 = os.path.join(WORK, "pass2")
S = json.load(open(os.path.join(HERE, "pass2_settings.json")))
TOOL = ("SYNTHETIC: OmniVoice (k2-fsa, Apache-2.0 code) fine-tuned checkpoint of the Tiberian Sun EVA/CABAL announcer voices, inference only; generated locally at the user's request; "
        "pass 2 (voicegen/pass2_run.py + pass2_build.py)")
USER_TOOL = "SYNTHETIC: OmniVoice Studio, made by the user (voice_studio.py UI); pass 2 only level-matched and start-trimmed (their original in Reference/ untouched)"

VER = json.load(open(os.path.join(P2, "verify.json"))) if os.path.exists(os.path.join(P2, "verify.json")) else {}
VLG = json.load(open(os.path.join(P2, "verify_large.json"))) if os.path.exists(os.path.join(P2, "verify_large.json")) else {}
old = list(csv.DictReader(open(os.path.join(SPEECH, "lines.csv"), encoding="utf-8")))
fin = json.load(open(os.path.join(P2, "final.json")))
rows = {}
for r in old: rows[(r["voice"], r["id"])] = dict(r, **{"pass": r.get("pass", "1"), "takes": r.get("takes", ""), "checks": r.get("checks", "")})
for key, x in fin.items():
    v, vid = x["voice"], x["id"]; fn = os.path.join(SPEECH, v, vid + ".wav")
    if not os.path.exists(fn): continue
    dur = round(sf.info(fn).duration, 2); c = x["checks"]
    if x.get("user_clip"):
        rows[(v, vid)] = {"id": vid, "voice": v, "text": rows.get((v, vid), {}).get("text", ""), "status": "generated", "duration_s": dur, "source_tool": USER_TOOL,
                          "settings": f"user's own clip; source {x['source']}; unknown studio settings; pass 2: start trimmed to first speech (8 ms fade-in), at most 150 ms tail kept, gain to {c['lufs']} LUFS with peak ceiling, no tone change",
                          "notes": f"{c['lufs']} LUFS, peak {round(float(c['peak']), 1)} dBFS, roll-off {c['roll']} Hz, lead {c['soft_on']} s, ASR '{c['asr']}'", "pass": "user", "takes": "1 (the user's clip)", "checks": "level matched; start trimmed"}
        continue
    P = S[v]; ck = os.path.relpath(PRESETS[v]["base"], OMNI).replace("\\", "/")
    rname = x.get("ref") or P["ref"]; refids = "+".join(REFS[v][rname]) if REFS[v].get(rname) else "studio_refs super (the user's stitched EVA/CABAL clip)"
    settings = (f"checkpoint {ck} (as given, inference only); reference clip: {'stitched original announcer lines ' if REFS[v].get(rname) else ''}{refids} ('{rname}'); steps {P['steps']}, guidance {P['guidance']}, t_shift {P['t_shift']}, "
                f"pos_temp {P['pos_temp']}, class_temp {P['class_temp']}, denoise {P['denoise']}; library silence-removal/fade/pad off; take {x['take'].split('__')[1]} speed {x['speed']}{' duration ' + str(x['duration']) if x.get('duration') else ''} seed {x['seed']}; "
                f"gen text '{x['gen_text']}'; own start trim and protected tail; tone EQ + low-pass {x['lp_hz']} Hz; {c['lufs']} LUFS")
    notes = (f"ASR '{c['asr']}'; gap {c['gap']} s; {c['wps']} words/s; peak {round(float(c['peak']), 1)} dBFS; roll-off {c['roll']} Hz; lead {c['soft_on']} s; tail {c['tail_after']} s" + ("; " + x["notes"] if x["notes"] else ""))[:700]
    extra = ""
    ver = VER.get(f"{v}/{vid}")
    if ver and ver["why"] and not x.get("relaxed"): extra += "; recogniser re-check (small.en, a later run) disagreed: " + "; ".join(ver["why"])[:160]
    lg = VLG.get(f"{v}/{vid}")
    if lg and not lg["ok"]:
        if x["text"].lower().startswith("warning") and lg["padded"].lower().startswith("enemy") or lg["padded"].lower().startswith("funds"): extra += "; large-v3 does not hear the word 'Warning' (it omits it on the raw model output and on pass 1 too; the word is in the file at full level)"
        else: extra += f"; large-v3 heard '{lg['padded']}'"
    notes = notes[:540] + extra
    rows[(v, vid)] = {"id": vid, "voice": v, "text": x["text"], "status": x["status"], "duration_s": dur, "source_tool": TOOL, "settings": settings, "notes": notes[:900], "pass": "2",
                      "takes": f"{x['takes_scored']} scored, {x['takes_good']} passed the take checks", "checks": "all checks passed" if x["status"] == "generated" else ("every check passed except: " + x["notes"][:200] if x.get("relaxed") else "FAILED: " + x["notes"][:200])}
cols = ["id", "voice", "text", "status", "duration_s", "source_tool", "settings", "notes", "pass", "takes", "checks"]
order = sorted(rows.values(), key=lambda r: (r["voice"] != "EVA", r["id"]))
with open(os.path.join(SPEECH, "lines.csv"), "w", newline="", encoding="utf-8") as f:
    w = csv.DictWriter(f, cols); w.writeheader(); w.writerows(order)
print(len(order), "rows;", sum(1 for r in order if r["pass"] == "2"), "pass 2;", sum(1 for r in order if r["status"] != "generated"), "needs redo")

"""Copy the user's own generated clips into the Speech convention (resample only) and write Speech/lines.csv.
Run: OmniVoice venv python -I assemble.py"""
import csv, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from scipy.signal import resample_poly
from common import *

TOOL = "SYNTHETIC: OmniVoice (k2-fsa, Apache-2.0 code) via voice_studio.py recipe, fine-tuned checkpoint of Tiberian Sun EVA/CABAL announcer voices; generated locally at the user's request; processed with voicegen/build_final.py"
USER_TOOL = "SYNTHETIC: OmniVoice Studio, made by the user (voice_studio.py UI); copied here resampled to 22050 Hz only (level and tone untouched)"
USER_CLIPS = [  # (voice, proposed id, text, source)
    ("EVA", "VOX_STRUCTURE_GARRISONED", "Structure garrisoned.", os.path.join(OMNI, "exp", "studio_tmp", "20261115_001423_EVA_Structure_Garrisoned.wav")),
    ("CABAL", "VOX_STRUCTURE_GARRISONED", "Structure garrisoned.", os.path.join(VOICES, "NEW", "20261114_232447_CABAL_Structure_garrisoned.wav")),
    ("CABAL", "VOX_STRUCTURE_ABANDONED", "Structure abandoned.", os.path.join(VOICES, "NEW", "20261114_234414_CABAL_Structure_abandoned.wav")),
    ("EVA", "VOX_KOTH_KING_OF_THE_HILL", "King of the hill.", os.path.join(VOICES, "NEW", "20261115_001244_EVA_King_of_the_hill.wav")),
]
gl = {}
for v in ("EVA", "CABAL"):
    for ln in open(os.path.join(WORK, "raw", v, "gen_log.tsv")):
        i, t, seed, speed, d = ln.strip().split("\t"); gl[(v, i, t)] = (seed, speed)
rows = []
for v in ("EVA", "CABAL"):
    fin = json.load(open(os.path.join(WORK, f"final_{v}.json")))
    P = PRESETS[v]; ck = os.path.relpath(P["base"], OMNI).replace("\\", "/")
    for r in [r for r in lines() if r["voice"] == v]:
        x = fin[r["id"]]; seed, speed = gl[(v, r["id"], x["take"])]
        settings = (f"checkpoint {ck}; ref {P['ref']} ({'+'.join(SUPER_REF_IDS[v])}); steps {GEN['num_step']}, guidance {GEN['guidance_scale']}, t_shift {GEN['t_shift']}, "
                    f"pos_temp {GEN['position_temperature']}, class_temp {GEN['class_temperature']}, denoise {P['denoise']}; take {x['take']} seed {seed} speed {speed}"
                    + ("; internal pauses shortened" if x.get("squeezed") else ""))
        notes = x["notes"] if x["status"] != "generated" else ("checks passed; other takes rejected: " + x["notes"] if x["notes"] else "checks passed")
        rows.append([r["id"], v, r["text"], x["status"], x["dur"], TOOL, settings, f"{x['lufs']} LUFS, peak {x['peak']} dBFS, ASR '{x['asr']}'; {notes}"[:700]])
for v, i, text, src in USER_CLIPS:
    y, sr = sf.read(src, dtype="float32"); y = y if y.ndim == 1 else y.mean(1)
    y = resample_poly(y, 22050, sr).astype(np.float32)
    sf.write(os.path.join(SPEECH, v, i + ".wav"), y, 22050, subtype="PCM_16")
    rows.append([i, v, text, "generated", round(len(y) / 22050, 2), USER_TOOL, "unknown (user's own UI session); source " + os.path.relpath(src, r"C:\Westwood\SUN").replace("\\", "/"),
                 "PROPOSED id, not in the master list; louder than the originals (about -18 LUFS-ish, peak -1.5 dBFS); engine may need a level trim"])
with open(os.path.join(SPEECH, "lines.csv"), "w", newline="", encoding="utf-8") as f:
    w = csv.writer(f); w.writerow(["id", "voice", "text", "status", "duration_s", "source_tool", "settings", "notes"]); w.writerows(rows)
print(len(rows), "rows;", sum(1 for r in rows if r[3] != "generated"), "needs redo")

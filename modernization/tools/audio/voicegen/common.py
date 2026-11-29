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
import csv, json, os
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
LIST = (_SUN_DEV.replace("/", "\\") + '\\modernization\\docs\\_triage\\voice-lines-master-list.csv')
SPEECH = r"C:\Westwood\SUN\Speech"
WORK = os.path.join(SPEECH, "_work")          # raw takes, scores, kept raw best takes
OMNI = (_SUN_WORK.replace("/", "\\") + '\\Reference\\OmniVoice')
VOICES = (_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices')
TYPO_FIX = {}   # id/voice -> fixed text (none needed so far)

# Recipe inferred from voice_studio.py + the user's saved clips (see README).
PRESETS = {
    "EVA":   dict(base=os.path.join(OMNI, "exp", "eva_full_v2", "checkpoint-200"),   denoise=True,  ref="EVA_super.wav"),
    "CABAL": dict(base=os.path.join(OMNI, "exp", "cabal_full_v2", "checkpoint-150"), denoise=False, ref="CABAL_super.wav"),
}
SUPER_REF_IDS = {"EVA": ["00-N506", "00-N468"], "CABAL": ["01-N022", "01-N054"]}
GEN = dict(num_step=64, guidance_scale=2.0, t_shift=0.1, position_temperature=5.0, class_temperature=0.0, speed=1.0, language="English")

def lines(priority="must"):
    out = []
    for r in csv.DictReader(open(LIST, encoding="utf-8-sig")):
        if r["priority"] == priority:
            r["text"] = TYPO_FIX.get((r["id"], r["voice"]), r["text"]).strip()
            r["max_length_sec"] = float(r["max_length_sec"])
            out.append(r)
    return out

def super_ref_text(voice):
    rows = json.load(open(os.path.join(VOICES, voice, "transcripts.json"), encoding="utf-8"))
    by = {r["id"]: r for r in rows}
    return " ".join(by[i]["text"].strip() for i in SUPER_REF_IDS[voice])

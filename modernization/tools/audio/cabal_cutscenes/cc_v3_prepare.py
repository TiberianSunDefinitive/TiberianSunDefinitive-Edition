"""Prepare the cabal_v3 fine-tune: the v2 CABAL training list plus the separated cutscene cues that pass cc_separate's rule.

Writes (nothing else is touched; data/cabal and the v2 configs are only read):
  Reference/OmniVoice/data/cabal_v3/train.jsonl   data/cabal/train.jsonl (194 original clips) + the passing cues_sep WAVs
  Reference/OmniVoice/data/cabal_v3/dev.jsonl     data/cabal/dev.jsonl unchanged (21 original clips), so eval loss compares with v2
  Reference/OmniVoice/configs/data_cabal_v3.json  as data_cabal_v2.json, pointing at data/cabal_v3/tokens
  Reference/OmniVoice/configs/train_cabal_full_v3.json  train_cabal_full_v2.json unchanged (full fine-tune from k2-fsa/OmniVoice,
                                                  250 steps, lr 5e-6, bf16, checkpoints every 25 steps)
Run:  C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I cc_v3_prepare.py [--fix-manifests]
      (--fix-manifests, after tokenising: makes the data.lst paths relative, see fix_manifests)
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK
except ImportError:
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import json, os, re, shutil, sys
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cc_extract as X

OMNI = (_SUN_WORK.replace("/", "\\") + '\\Reference\\OmniVoice')

def main():
    J = json.load(open(os.path.join(X.OUT, "separation.json")))
    rows = {d["id"]: d for d in J["cues"]}; ids = J["summary"]["passing"]
    d = os.path.join(OMNI, "data", "cabal_v3"); os.makedirs(d, exist_ok=True)
    train = [json.loads(l) for l in open(os.path.join(OMNI, "data", "cabal", "train.jsonl"), encoding="utf-8") if l.strip()]
    for i in ids:
        text = re.sub(r"\s+", " ", rows[i]["text"]).strip()
        train.append(dict(id="cabalcut_" + i, audio_path=os.path.join(X.OUT, "cues_sep", i + ".wav").replace("\\", "/"), text=text, language_id="en"))
    with open(os.path.join(d, "train.jsonl"), "w", encoding="utf-8") as f:
        for r in train: f.write(json.dumps(r, ensure_ascii=False) + "\n")
    shutil.copy(os.path.join(OMNI, "data", "cabal", "dev.jsonl"), os.path.join(d, "dev.jsonl"))
    dc = {"train": [{"manifest_path": ["data/cabal_v3/tokens/train/data.lst"]}], "dev": [{"manifest_path": ["data/cabal_v3/tokens/dev/data.lst"]}]}
    json.dump(dc, open(os.path.join(OMNI, "configs", "data_cabal_v3.json"), "w"), indent=4)
    shutil.copy(os.path.join(OMNI, "configs", "train_cabal_full_v2.json"), os.path.join(OMNI, "configs", "train_cabal_full_v3.json"))
    print(len(train), "training clips (", len(train) - len(ids), "original +", len(ids), "cutscene ),", J["summary"]["passing_seconds"], "s of cutscene audio")

def fix_manifests():
    """extract_audio_tokens writes data.lst with absolute Windows paths (C:/... with backslashes), which webdataset reads as a
    URL scheme "C:" ("no gopen handler defined"). Rewrite them relative to the OmniVoice folder with forward slashes, as the
    v2 manifests are."""
    for split in ("train", "dev"):
        m = os.path.join(OMNI, "data", "cabal_v3", "tokens", split, "data.lst"); out = []
        for line in open(m, encoding="utf-8"):
            parts = line.split()
            if not parts: continue
            for k in (0, 1): parts[k] = os.path.relpath(parts[k], OMNI).replace("\\", "/")
            out.append(" ".join(parts))
        open(m, "w", encoding="utf-8").write("\n".join(out) + "\n"); print(m, len(out), "shards")

if __name__ == "__main__":
    fix_manifests() if "--fix-manifests" in sys.argv else main()

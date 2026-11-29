"""Generate raw takes with the OmniVoice checkpoints the way voice_studio.py does.
Run with the OmniVoice venv:  C:\Westwood\SUN\Reference\OmniVoice\.venv\Scripts\python.exe -I gen_takes.py --voice EVA [--ids A,B] [--takes 3] [--seed0 1000] [--speed 1.0] [--tag t]
Stops at the first CUDA out-of-memory error."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK
except ImportError:
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import argparse, os, sys, time, gc
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf, torch
from common import *
from omnivoice import OmniVoice, OmniVoiceGenerationConfig

ap = argparse.ArgumentParser()
ap.add_argument("--voice", required=True); ap.add_argument("--ids", default=""); ap.add_argument("--takes", type=int, default=3)
ap.add_argument("--seed0", type=int, default=1000); ap.add_argument("--speed", type=float, default=1.0)
ap.add_argument("--tag", default="t"); ap.add_argument("--batch", type=int, default=12)
a = ap.parse_args()
cfg = PRESETS[a.voice]
rows = [r for r in lines() if r["voice"] == a.voice]
if a.ids: rows = [r for r in rows if r["id"] in a.ids.split(",")]
outdir = os.path.join(WORK, "raw", a.voice); os.makedirs(outdir, exist_ok=True)
dev = "cuda"
model = OmniVoice.from_pretrained(cfg["base"], device_map=dev, dtype=torch.bfloat16); model.eval()
refwav = os.path.join(OMNI, "exp", "studio_refs", cfg["ref"])
with torch.inference_mode():
    prompt = model.create_voice_clone_prompt(ref_audio=refwav, ref_text=super_ref_text(a.voice), preprocess_prompt=True)
gc_ = OmniVoiceGenerationConfig(num_step=GEN["num_step"], guidance_scale=GEN["guidance_scale"], t_shift=GEN["t_shift"],
        denoise=cfg["denoise"], position_temperature=GEN["position_temperature"], class_temperature=GEN["class_temperature"])
n = 0
for i, r in enumerate(rows):
    for k in range(a.takes):
        fn = os.path.join(outdir, f"{r['id']}_{a.tag}{k+1}.wav")
        if os.path.exists(fn): continue
        seed = a.seed0 + 97 * i + k
        torch.manual_seed(seed); torch.cuda.manual_seed_all(seed)
        try:
            with torch.inference_mode():
                out = model.generate(text=r["text"], language="English", speed=a.speed, duration=None,
                                     generation_config=gc_, voice_clone_prompt=prompt)[0]
        except torch.cuda.OutOfMemoryError as e:
            print("OOM - stopping", r["id"], e); sys.exit(3)
        y = out.squeeze().detach().cpu().float().numpy() if torch.is_tensor(out) else np.asarray(out, dtype=np.float32).squeeze()
        sf.write(fn, y, 24000, subtype="PCM_16")
        with open(os.path.join(outdir, "gen_log.tsv"), "a") as f:
            f.write(f"{r['id']}\t{a.tag}{k+1}\t{seed}\t{a.speed}\t{len(y)/24000:.3f}\n")
        n += 1
    if (i + 1) % a.batch == 0:
        gc.collect(); torch.cuda.empty_cache(); print("batch done", i + 1, flush=True)
print("done", n, "takes", flush=True)

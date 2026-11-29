"""Generate the five CABAL test lines with the cabal_full_v3 fine-tune, then rebuild the variants and the A/B page.

Checkpoint: the one with the lowest eval loss in exp/cabal_full_v3/train.log (v2 was chosen the same way: checkpoint-150, 4.73),
or the path given as the first argument. Reference ann2 (read only from Speech/_work/refs), seeds 11/23/37, speed 1.0 and the
pass 2 CABAL settings, exactly as cc_gen. Writes <line>__v3__s<seed>_raw.wav and v3_takes.json in ab_test, then runs
cc_variants (lighter and today's finish, measures, page).
Run (close OmniVoice Studio first):  C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I cc_v3_gen.py [checkpoint]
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
import json, os, re, sys
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
import soundfile as sf
VG = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\audio\\voicegen')
sys.path.insert(0, VG); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cc_gen, cc_variants

OMNI = (_SUN_WORK.replace("/", "\\") + '\\Reference\\OmniVoice'); EXP = os.path.join(OMNI, "exp", "cabal_full_v3")

def best_checkpoint():
    log = open(os.path.join(EXP, "train.log"), encoding="utf-8", errors="replace").read()
    steps = [int(s) for s in re.findall(r"Running evaluation at step (\d+)", log)]; losses = [float(v) for v in re.findall(r"Eval Loss: ([\d.]+)", log)]
    pairs = [(l, s) for s, l in zip(steps, losses) if os.path.isdir(os.path.join(EXP, f"checkpoint-{s}"))]
    l, s = min(pairs); print("eval losses", dict((s, l) for s, l in zip(steps, losses)), "-> checkpoint", s, flush=True)
    return os.path.join(EXP, f"checkpoint-{s}"), dict(zip(steps, losses))

def main():
    ck, losses = (sys.argv[1], None) if len(sys.argv) > 1 else best_checkpoint()
    from pass2_gen import Engine
    S = json.load(open(os.path.join(VG, "pass2_settings.json")))["CABAL"]
    E = Engine("CABAL", ref="super", checkpoint=ck)
    a = json.load(open(r"C:\Westwood\SUN\Speech\_work\refs\CABAL_ann2.json"))
    with E.torch.inference_mode():
        E.prompts["ann2"] = E.model.create_voice_clone_prompt(ref_audio=r"C:\Westwood\SUN\Speech\_work\refs\CABAL_ann2.wav", ref_text=a["text"], preprocess_prompt=True)
    takes = []
    for lid, text in cc_gen.LINES:
        for seed in cc_gen.SEEDS:
            y = E.gen(text, seed=seed, speed=1.0, steps=S["steps"], guidance=S["guidance"], t_shift=S["t_shift"], pos_temp=S["pos_temp"],
                      class_temp=S["class_temp"], denoise=S["denoise"], ref="ann2")
            raw = f"{lid}__v3__s{seed}_raw.wav"; sf.write(os.path.join(cc_variants.AB, raw), y, 24000, subtype="PCM_16")
            takes.append(dict(line=lid, text=text, seed=seed, raw=raw, checkpoint=ck)); print(raw, flush=True)
    json.dump(dict(checkpoint=ck, eval_losses=losses, takes=takes), open(os.path.join(cc_variants.AB, "v3_takes.json"), "w"), indent=1)
    del E
    cc_variants.main()

if __name__ == "__main__":
    main()

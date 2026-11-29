"""Five CABAL test lines, same seeds and settings, with three reference clips, for the user to compare by ear.

  ann2      the reference pass 2 uses today (four original in-game lines; read from Speech/_work/refs/CABAL_ann2.wav, not rebuilt)
  cut       a stitched clip of the best cutscene CABAL cues (raw mid channel)
  cut_clean the same cues after cc_clean's centre + gate
Everything else is pass 2's: checkpoint cabal_full_v2/checkpoint-150, pass2_settings.json CABAL (64 steps, guidance 2.0, ...),
finishing with pass2_dsp.finish2 and the cached CABAL EQ (_work/pass2/eq_CABAL.json, read only). Writes only under
modernization/audio_library/cabal_cutscenes/ab_test. Nothing in Speech is written (the Engine's own build_ref is not called).
Run (close OmniVoice Studio first):
  C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I cc_gen.py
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
import html, json, os, sys
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
import numpy as np, soundfile as sf
from scipy.signal import resample_poly
VG = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\audio\\voicegen')
sys.path.insert(0, VG); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cc_extract as X

OUT = os.path.join(X.OUT, "ab_test")
LINES = [("enemy_units_detected", "Enemy units detected."),
         ("fragment_recovered", "Tacitus fragment recovered."),
         ("ion_charging", "Enemy ion cannon charging."),
         ("queue_full", "Unable to comply. Queue full."),
         ("hill_secured", "Hill secured. You are victorious.")]
SEEDS = (11, 23, 37)
# cutscene reference: terse, flat, report-style cues with the highest cleanliness and an exact transcript
CUT_IDS = ["FSGDIM05_08", "FSGDIM06_11", "FSNODM04_08", "FSGDIM05_07", "FSNODM04_07"]

def stitch(ids, folder, gap=0.25):
    rows = {r["id"]: r for r in json.load(open(os.path.join(X.OUT, "cues.json"), encoding="utf-8"))}
    parts, texts = [], []
    for i in ids:
        y, sr = sf.read(os.path.join(X.OUT, folder, i + ".wav"), dtype="float32")
        y = resample_poly(y, 160, 147).astype(np.float32)                    # 22050 -> 24000
        e = X.frame_db(y); y = y / (10 ** (np.percentile(e, 95) / 20)) * 10 ** (-12 / 20)   # level-match the cues
        parts += [y, np.zeros(int(gap * 24000), np.float32)]; texts.append(rows[i]["text"].strip())
    return np.concatenate(parts[:-1]), " ".join(texts)

def main():
    os.makedirs(OUT, exist_ok=True)
    from pass2_gen import Engine
    from pass2_dsp import finish2
    import pass2_asr
    S = json.load(open(os.path.join(VG, "pass2_settings.json")))["CABAL"]
    prof = json.load(open(os.path.join(VG, "original_profile.json")))
    target = dict(lufs=prof["CABAL"]["lufs"][1], ceil=-0.5)
    c = json.load(open(r"C:\Westwood\SUN\Speech\_work\pass2\eq_CABAL.json")); eq = (np.array(c["f"]), np.array(c["db"])); lp = c["lp_hz"]
    E = Engine("CABAL", ref="super")
    refs = {}
    a = json.load(open(r"C:\Westwood\SUN\Speech\_work\refs\CABAL_ann2.json"))
    refs["ann2"] = (r"C:\Westwood\SUN\Speech\_work\refs\CABAL_ann2.wav", a["text"])
    for name, folder in (("cut", "cues"), ("cut_clean", "cues_clean")):
        y, t = stitch(CUT_IDS, folder); p = os.path.join(OUT, f"ref_{name}.wav"); sf.write(p, y, 24000, subtype="PCM_16"); refs[name] = (p, t)
    import shutil; shutil.copy(refs["ann2"][0], os.path.join(OUT, "ref_ann2.wav"))
    for k, (p, t) in refs.items():
        with E.torch.inference_mode():
            E.prompts[k] = E.model.create_voice_clone_prompt(ref_audio=p, ref_text=t, preprocess_prompt=True)
    res = dict(refs={k: dict(text=t, seconds=round(sf.info(p).duration, 2)) for k, (p, t) in refs.items()}, cut_ids=CUT_IDS, takes=[])
    for lid, text in LINES:
        for k in refs:
            for seed in SEEDS:
                y = E.gen(text, seed=seed, speed=1.0, steps=S["steps"], guidance=S["guidance"], t_shift=S["t_shift"], pos_temp=S["pos_temp"],
                          class_temp=S["class_temp"], denoise=S["denoise"], ref=k)
                base = f"{lid}__{k}__s{seed}"
                sf.write(os.path.join(OUT, base + "_raw.wav"), y, 24000, subtype="PCM_16")
                fin, info = finish2(y, "CABAL", target, eq, None, lp, text)
                sf.write(os.path.join(OUT, base + ".wav"), fin, 22050, subtype="PCM_16")
                hyp = pass2_asr.transcribe(fin, 22050)
                res["takes"].append(dict(line=lid, text=text, ref=k, seed=seed, file=base + ".wav", raw=base + "_raw.wav",
                                         seconds=round(len(fin) / 22050, 2), heard=hyp, exact=bool(pass2_asr.match(text, hyp))))
                print(base, round(len(fin) / 22050, 2), hyp, flush=True)
    json.dump(res, open(os.path.join(OUT, "takes.json"), "w"), indent=1)
    page(res)

def page(res):
    names = {"ann2": "Current reference (ann2, in-game lines)", "cut": "Cutscene reference (raw)", "cut_clean": "Cutscene reference (centre + gate)"}
    refs = list(res["refs"]); h = []
    h.append("""<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>CABAL Reference Test</title><style>
:root{--bg:#f6f6f4;--fg:#1d1d1b;--mut:#6b6b66;--card:#fff;--line:#deded8;--ok:#2f7a3d;--bad:#a33}
@media (prefers-color-scheme:dark){:root:not([data-theme=light]){--bg:#161615;--fg:#e9e9e4;--mut:#9a9a92;--card:#20201e;--line:#34342f;--ok:#7cc48a;--bad:#e08080}}
:root[data-theme=dark]{--bg:#161615;--fg:#e9e9e4;--mut:#9a9a92;--card:#20201e;--line:#34342f;--ok:#7cc48a;--bad:#e08080}
body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.45 system-ui,sans-serif}
main{max-width:1100px;margin:0 auto;padding:24px 16px}
h1{font-size:22px;margin:0 0 4px}h2{font-size:17px;margin:28px 0 8px}p{color:var(--mut);margin:4px 0 12px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:12px}
.card{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:10px 12px}
.card h3{font-size:14px;margin:0 0 6px}
.take{display:flex;align-items:center;gap:8px;margin:4px 0;font-size:13px;color:var(--mut)}
audio{height:32px;width:100%;max-width:230px}
.ok{color:var(--ok)}.bad{color:var(--bad)}
details{margin-top:6px;font-size:13px;color:var(--mut)}
</style></head><body><main>
<h1>CABAL: current reference against cutscene reference</h1>
<p>Same fine-tuned checkpoint (cabal_full_v2 / 150), same settings and the same three seeds in every column; only the reference clip changes.
Each take is finished with the pass 2 CABAL chain (comb, EQ, loudness), as the game would play it. "raw" is the model output before finishing.
The tick says whether Whisper small.en heard exactly the text. Nobody has listened to these yet.</p>
<h2>Reference clips</h2><div class="grid">""")
    for k in refs:
        r = res["refs"][k]
        h.append(f'<div class="card"><h3>{html.escape(names.get(k, k))}</h3><audio controls preload="none" src="ref_{k}.wav"></audio>'
                 f'<p>{r["seconds"]} s: "{html.escape(r["text"])}"</p></div>')
    h.append("</div>")
    for lid in dict.fromkeys(t["line"] for t in res["takes"]):
        tk = [t for t in res["takes"] if t["line"] == lid]
        h.append(f'<h2>"{html.escape(tk[0]["text"])}"</h2><div class="grid">')
        for k in refs:
            h.append(f'<div class="card"><h3>{html.escape(names.get(k, k))}</h3>')
            for t in [t for t in tk if t["ref"] == k]:
                mark = '<span class="ok">heard exactly</span>' if t["exact"] else f'<span class="bad">heard "{html.escape(t["heard"])}"</span>'
                h.append(f'<div class="take">seed {t["seed"]} <audio controls preload="none" src="{t["file"]}"></audio></div><div class="take">{t["seconds"]} s, {mark}</div>')
            h.append('<details><summary>raw model output</summary>')
            for t in [t for t in tk if t["ref"] == k]:
                h.append(f'<div class="take">seed {t["seed"]} <audio controls preload="none" src="{t["raw"]}"></audio></div>')
            h.append("</details></div>")
        h.append("</div>")
    h.append("</main></body></html>")
    open(os.path.join(OUT, "index.html"), "w", encoding="utf-8").write("\n".join(h))

if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--page":
        page(json.load(open(os.path.join(OUT, "takes.json"))))
    else:
        main()

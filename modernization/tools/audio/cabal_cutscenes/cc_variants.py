"""Model and finish variants of the five CABAL test lines, measured, and added to ab_test/index.html.

Variants (all with today's reference ann2 and seeds 11, 23, 37):
  v2_heavy   today's model (cabal_full_v2/checkpoint-150) and today's finish (pass2_dsp.finish2 -> dsp.cabal_chain):
             the existing cc_gen takes, unchanged
  v2_light   the same raw takes, finished with the lighter chain below (no new generation: same raw audio, only the finish differs)
  v3_light   the cutscene fine-tune (cabal_full_v3, made by cc_v3_gen.py) with the lighter chain; shown only when its takes exist
  v3_heavy   the same v3 raw takes with today's finish (folded away on the page)
Lighter chain = dsp.cabal_chain with the comb delays at 4.5 and 6.7 ms (the originals' two strongest cepstral peaks) instead of
4.5 and 8.3 ms, and the robotic mix at 0.15 instead of 0.35. Everything else (high-pass, cached CABAL EQ, low shelf, drive 1.8,
10 kHz low-pass, compressor, pass 2 trimming, low-pass, loudness -13.6 LUFS target and ceiling) is pass 2's.
Measures per variant: comb peaks (cc_compare's cepstrum, plus the heights at 4.5, 6.7 and 8.3 ms), 1/3-octave spectrum distance
to the 216 in-game files, length, integrated loudness, and Whisper small.en (pass2_asr, padded, CPU) on every finished take of every
column in the same run, so all columns are transcribed the same way (the 19 November transcripts of column 1 are kept as heard_19nov).
Writes only under modernization/audio_library/cabal_cutscenes/ab_test.
Run:  C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I cc_variants.py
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
import glob, html, json, os, sys
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
import numpy as np, soundfile as sf
from scipy.signal import resample_poly, butter, sosfilt
VG = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\audio\\voicegen')
sys.path.insert(0, VG); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cc_extract as X
from dsp import hpf, eq_match, lpf, compress, limiter
from pass2_dsp import clean24, lowpass, finish2
from measure import lufs

AB = os.path.join(X.OUT, "ab_test"); SR = 22050
LIGHT = dict(robotic=0.15, d1=0.0045, d2=0.0067, g1=0.45, g2=0.30, drive=1.8)

def cabal_chain_light(y, sr, eq=None, p=LIGHT):
    """dsp.cabal_chain with configurable delays; with LIGHT it differs only in d2 (6.7 ms) and the robotic mix (0.15)"""
    y = hpf(y, sr, 80)
    if eq is not None: y = eq_match(y, sr, *eq)
    m = p["robotic"]; d1, d2 = int(p["d1"] * sr), int(p["d2"] * sr)
    comb = y.copy(); comb[d1:] += p["g1"] * y[:-d1]; comb[d2:] += p["g2"] * y[:-d2]
    t = np.arange(len(y)) / sr
    ring = comb * (0.75 + 0.25 * np.sin(2 * np.pi * 55 * t))
    y = (1 - m) * y + m * ring
    low = sosfilt(butter(2, 220, "low", fs=sr, output="sos"), y); y = y + low * (10 ** (2 / 20) - 1)
    d = p["drive"]; y = np.tanh(y * d) / np.tanh(d)
    y = lpf(y, sr, 10000, 2)
    return compress(y, sr, 4.0, -26)

def finish_light(raw24, target, eq, lp_hz, text):
    """pass2_dsp.finish2 with cabal_chain_light in place of dsp.cabal_chain"""
    z, info = clean24(raw24, 24000, text)
    y = cabal_chain_light(resample_poly(z, 22050, 24000), 22050, eq)
    y = lowpass(y, 22050, lp_hz)
    for _ in range(3):
        g = target["lufs"] - lufs(y, 22050); y = y * 10 ** (g / 20); y = limiter(y, target["ceil"], 22050)
    return np.clip(y, -1, 1).astype(np.float32), info

def finishing():
    prof = json.load(open(os.path.join(VG, "original_profile.json")))
    target = dict(lufs=prof["CABAL"]["lufs"][1], ceil=-0.5)
    c = json.load(open(r"C:\Westwood\SUN\Speech\_work\pass2\eq_CABAL.json"))
    return target, (np.array(c["f"]), np.array(c["db"])), c["lp_hz"]

def comb(ys):
    import cc_compare as P
    S = P.fine_ltas(ys); peaks, at = P.comb_peaks(S)
    f = np.fft.rfftfreq(4096, 1 / SR); band = (f > 150) & (f < 7000)
    L = 10 * np.log10(S + 1e-14); L = L - np.convolve(L, np.ones(41) / 41, "same")
    cep = np.abs(np.fft.irfft(np.where(band, L, 0.0))); q = np.arange(len(cep)) / SR * 1000
    m = (q >= 1.0) & (q <= 15.0); idx = np.where(m)[0]; cc = cep[idx]; med = np.median(cc)
    h = lambda ms: round(float(cc[abs(q[idx] - ms) <= 0.1].max() / med), 1)   # highest point within 0.1 ms of the delay
    return dict(top=peaks, at_4_5=h(4.5), at_6_7=h(6.7), at_8_3=h(8.3))

def ltas_diff(ys, game):
    import cc_compare as P
    band = (P.THIRD_OCT >= 125) & (P.THIRD_OCT <= 6300); lt = np.mean([P.ltas(y, SR) for y in ys], 0)
    return round(float(np.sqrt(np.mean((lt[band] - game[band]) ** 2))), 1)

def whisper():
    try:
        import pass2_asr
        return pass2_asr
    except Exception as e:
        print("Whisper small.en not in the local cache:", type(e).__name__, flush=True); return None

def main():
    import cc_compare as P
    T = json.load(open(os.path.join(AB, "takes.json"))); target, eq, lp = finishing()
    comp = json.load(open(os.path.join(X.OUT, "compare.json")))
    game = np.array([s for s in comp["sets"] if s["set"] == "game_CABAL"][0]["ltas"])
    asr = whisper(); V = {"v2_heavy": [], "v2_light": [], "v3_light": [], "v3_heavy": []}
    for t in [t for t in T["takes"] if t["ref"] == "ann2"]:
        raw, _ = sf.read(os.path.join(AB, t["raw"]), dtype="float32")
        V["v2_heavy"].append(dict(line=t["line"], text=t["text"], seed=t["seed"], file=t["file"], raw=t["raw"], heard_19nov=t["heard"], exact_19nov=t["exact"]))   # transcribed again below, the same way as the other columns
        y, _ = finish_light(raw, target, eq, lp, t["text"]); fn = t["file"][:-4] + "__light.wav"
        sf.write(os.path.join(AB, fn), y, SR, subtype="PCM_16")
        V["v2_light"].append(dict(line=t["line"], text=t["text"], seed=t["seed"], file=fn, raw=t["raw"]))
    v3 = os.path.join(AB, "v3_takes.json")
    if os.path.isfile(v3):
        for t in json.load(open(v3))["takes"]:
            raw, _ = sf.read(os.path.join(AB, t["raw"]), dtype="float32")
            for k, fin in (("v3_light", lambda r: finish_light(r, target, eq, lp, t["text"])), ("v3_heavy", lambda r: finish2(r, "CABAL", target, eq, None, lp, t["text"]))):
                y, _ = fin(raw); fn = f'{t["line"]}__v3__s{t["seed"]}' + ("__light.wav" if k == "v3_light" else ".wav")
                sf.write(os.path.join(AB, fn), y, SR, subtype="PCM_16")
                V[k].append(dict(line=t["line"], text=t["text"], seed=t["seed"], file=fn, raw=t["raw"], checkpoint=t.get("checkpoint")))
    for k, takes in V.items():
        for t in takes:
            y, _ = sf.read(os.path.join(AB, t["file"]), dtype="float32"); t["seconds"] = round(len(y) / SR, 2); t["lufs"] = round(float(lufs(y.astype(np.float64), SR)), 1)
            if asr is not None and "heard" not in t:
                t["heard"] = asr.transcribe(y, SR); t["exact"] = bool(asr.match(t["text"], t["heard"]))
    games = [P.load(p) for p in sorted(glob.glob(os.path.join(P.VOICES, "CABAL", "*.wav")))]
    meas = {"in-game CABAL (216)": dict(comb=comb(games), ltas_diff=0.0)}
    for k, takes in V.items():
        if not takes: continue
        ys = [P.load(os.path.join(AB, t["file"])) for t in takes]
        meas[k] = dict(comb=comb(ys), ltas_diff=ltas_diff(ys, game), mean_seconds=round(float(np.mean([t["seconds"] for t in takes])), 2),
                       over_2_85=sum(t["seconds"] > 2.85 for t in takes), mean_lufs=round(float(np.mean([t["lufs"] for t in takes])), 1),
                       exact=sum(bool(t.get("exact")) for t in takes) if all("exact" in t for t in takes) else None, takes=len(takes))
        print(k, meas[k], flush=True)
    raws = [P.load(os.path.join(AB, t["raw"])) for t in V["v2_light"]]; meas["v2 raw model output"] = dict(comb=comb(raws), ltas_diff=ltas_diff(raws, game))
    if V["v3_light"]:
        r3 = [P.load(os.path.join(AB, t["raw"])) for t in V["v3_light"]]; meas["v3 raw model output"] = dict(comb=comb(r3), ltas_diff=ltas_diff(r3, game))
    print("in-game", meas["in-game CABAL (216)"]); print("v2 raw", meas["v2 raw model output"])
    json.dump(dict(light_chain=LIGHT, variants=V, measures=meas, whisper=asr is not None), open(os.path.join(AB, "variants.json"), "w"), indent=1)
    page(V, meas, asr is not None)

NAMES = {"v2_heavy": "1. Today's model, today's finish",
         "v2_light": "2. Today's model, lighter finish",
         "v3_light": "3. New fine-tune (adds separated cutscene lines), lighter finish"}

def page(V, meas, have_asr):
    import cc_gen
    cc_gen.page(json.load(open(os.path.join(AB, "takes.json"))))
    base = open(os.path.join(AB, "index.html"), encoding="utf-8").read()
    h = ['<h2>Part 1: model and finish variants</h2>',
         '<p>Every column uses today\'s reference clip (ann2) and the same three seeds. Column 1 is what pass 2 makes today. '
         'Column 2 is the very same raw audio as column 1, finished with a lighter CABAL effect (comb delays 4.5 and 6.7 ms instead of 4.5 and 8.3 ms, effect mix 0.15 instead of 0.35), '
         'so any difference between 1 and 2 is the finish alone. Column 3 is a new fine-tune that adds the cleanest separated cutscene lines to the 216 original announcer files, finished the lighter way.'
         ' Every finished take in all three columns was transcribed by the same recogniser in the same run. Nobody has listened to any of these yet.</p>']
    if not V["v3_light"]:
        h.append('<p><b>Column 3 is not here yet.</b> It could not be made on this machine today: the downloaded voice models it needs are missing from the model cache. '
                 'See "Not made yet" in the note cabal-cutscene-voice.md for the one command that makes it and refreshes this page.</p>')
    h.append('<div class="grid">')
    for k in ("v2_heavy", "v2_light", "v3_light"):
        if not V[k]: continue
        m = meas[k]
        h.append(f'<div class="card"><h3>{html.escape(NAMES[k])}</h3><p>mean {m["mean_seconds"]} s, {m["over_2_85"]} of {m["takes"]} over 2.85 s; '
                 f'heard exactly: {m["exact"] if m["exact"] is not None else "not transcribed"} of {m["takes"]}; spectrum distance to the originals {m["ltas_diff"]} dB; '
                 f'comb 4.5 / 6.7 / 8.3 ms: {m["comb"]["at_4_5"]} / {m["comb"]["at_6_7"]} / {m["comb"]["at_8_3"]} (originals {meas["in-game CABAL (216)"]["comb"]["at_4_5"]} / '
                 f'{meas["in-game CABAL (216)"]["comb"]["at_6_7"]} / {meas["in-game CABAL (216)"]["comb"]["at_8_3"]})</p></div>')
    h.append("</div>")
    for lid in dict.fromkeys(t["line"] for t in V["v2_heavy"]):
        text = [t for t in V["v2_heavy"] if t["line"] == lid][0]["text"]
        h.append(f'<h3 style="margin-top:20px">"{html.escape(text)}"</h3><div class="grid">')
        for k in ("v2_heavy", "v2_light", "v3_light"):
            tk = [t for t in V[k] if t["line"] == lid]
            if not tk: continue
            h.append(f'<div class="card"><h3>{html.escape(NAMES[k])}</h3>')
            for t in tk:
                if "exact" in t: mark = '<span class="ok">heard exactly</span>' if t["exact"] else f'<span class="bad">heard "{html.escape(t["heard"])}"</span>'
                else: mark = "not transcribed (Whisper missing)"
                h.append(f'<div class="take">seed {t["seed"]} <audio controls preload="none" src="{t["file"]}"></audio></div><div class="take">{t["seconds"]} s, {mark}</div>')
            if k == "v3_light" and V["v3_heavy"]:
                h.append('<details><summary>same takes with today\'s finish</summary>')
                for t in [t for t in V["v3_heavy"] if t["line"] == lid]:
                    h.append(f'<div class="take">seed {t["seed"]} <audio controls preload="none" src="{t["file"]}"></audio></div>')
                h.append('</details>')
            h.append('<details><summary>raw model output</summary>')
            for t in tk: h.append(f'<div class="take">seed {t["seed"]} <audio controls preload="none" src="{t["raw"]}"></audio></div>')
            h.append("</details></div>")
        h.append("</div>")
    h.append('<h2 style="margin-top:40px">Part 2: reference clip test (19 November)</h2>')
    i0 = base.index("<p>Same fine-tuned checkpoint"); i1 = base.index("</p>", i0) + 4; intro = base[i0:i1]   # cc_gen's intro belongs to part 2
    out = base[:i0] + base[i1:]
    out = out.replace("<h1>CABAL: current reference against cutscene reference</h1>", "<h1>CABAL listening test</h1>", 1)
    out = out.replace("<h2>Reference clips</h2>", "\n".join(h) + "\n" + intro + "\n<h2>Reference clips</h2>", 1)
    open(os.path.join(AB, "index.html"), "w", encoding="utf-8").write(out)

if __name__ == "__main__":
    main()

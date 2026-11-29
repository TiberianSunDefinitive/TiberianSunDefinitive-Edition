"""Does the cutscene CABAL match the in-game announcer CABAL? Numbers only (nobody can listen here).

Sets compared (all resampled to 22050 Hz mono):
  game_CABAL   the 216 original in-game CABAL files, Reference/Voices/CABAL
  game_EVA     the original in-game EVA files (a yardstick: how different a *different* voice measures)
  cut_all      all 99 cutscene CABAL cues (raw mid channel)
  cut_FS       the Firestorm briefings (FS*), cut_TS the base-game ones (NOD_M*, INTR1)
  cut_best     the cleanest cues by cc_extract grade B and asr_wer == 0
  cut_best_cg  the same cues after cc_clean's centre + gate
  ref_ann2     the reference clip pass 2 uses today (Speech/_work/refs/CABAL_ann2.wav)
Per set: pooled pYIN pitch (median, 10th and 90th percentile, mean per-clip spread in semitones), 1/3-octave long-term
spectrum (speech frames, re the loudest band), 99 % roll-off, words per second, and two signatures of CABAL's processing:
  comb   cepstrum of the fine long-term spectrum (4096-point, speech frames, all clips averaged so pitch harmonics smear out):
         the strongest peaks between 1 and 15 ms and their height over the local median. A fixed comb filter or short
         delay leaves a sharp peak at its delay.
  ring   modulation spectrum of the broadband envelope, 20-95 Hz: the strongest peak and its height over the median.
Run:  C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I cc_compare.py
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
import glob, json, os, re, sys
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
import numpy as np, soundfile as sf
from scipy.signal import resample_poly, hilbert
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\audio\\voicegen'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pass2_feat import f0_stats, ltas, THIRD_OCT
from measure import rolloff
import librosa
import cc_extract as X

SR = 22050; VOICES = (_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices'); OUT = X.OUT

def load(p):
    y, sr = sf.read(p, dtype="float32"); y = y if y.ndim == 1 else y.mean(1)
    if sr != SR: g = np.gcd(SR, sr); y = resample_poly(y, SR // g, sr // g).astype(np.float32)
    return y

def speech_frames(y, n):
    k = len(y) // n; fr = y[:k * n].reshape(k, n); e = 10 * np.log10((fr ** 2).mean(1) + 1e-12)
    return fr[e > np.percentile(e, 95) - 25]

def fine_ltas(ys, n=4096):
    acc = np.zeros(n // 2 + 1); c = 0
    for y in ys:
        fr = speech_frames(y, n // 2)
        for f in fr:
            seg = np.zeros(n); seg[:len(f)] = f * np.hanning(len(f)); acc += np.abs(np.fft.rfft(seg)) ** 2; c += 1
    return acc / max(c, 1)

def comb_peaks(S, top=3):
    f = np.fft.rfftfreq(4096, 1 / SR); band = (f > 150) & (f < 7000)
    L = 10 * np.log10(S + 1e-14); L = L - np.convolve(L, np.ones(41) / 41, "same")      # remove the spectral tilt
    x = np.where(band, L, 0.0); cep = np.abs(np.fft.irfft(x)); q = np.arange(len(cep)) / SR * 1000   # ms
    m = (q >= 1.0) & (q <= 15.0); idx = np.where(m)[0]; c = cep[idx]; med = np.median(c)
    order = np.argsort(c)[::-1]; peaks = []
    for i in order:
        if all(abs(q[idx[i]] - p[0]) > 0.4 for p in peaks): peaks.append((round(float(q[idx[i]]), 2), round(float(c[i] / med), 1)))
        if len(peaks) == top: break
    at = lambda ms: round(float(c[np.argmin(abs(q[idx] - ms))] / med), 1)
    return peaks, {"4.5ms": at(4.5), "8.3ms": at(8.3)}

def ring_peak(ys):
    acc = None
    for y in ys:
        env = np.abs(hilbert(y)); env = env - np.convolve(env, np.ones(441) / 441, "same")
        n = 2 ** 14
        for k in range(0, max(1, len(env) - n), n // 2):
            seg = env[k:k + n]
            if len(seg) < n: seg = np.pad(seg, (0, n - len(seg)))
            P = np.abs(np.fft.rfft(seg * np.hanning(n))) ** 2; acc = P if acc is None else acc + P
    f = np.fft.rfftfreq(2 ** 14, 1 / SR); m = (f >= 20) & (f <= 95)
    i = np.argmax(acc[m]); return round(float(f[m][i]), 1), round(float(acc[m][i] / np.median(acc[m])), 1)

def summarise(name, items):
    ys = [y for y, _ in items]; f0s = []; spreads = []; lt = []; ro = []; wps = []
    for y, text in items:
        f0, vf, _ = librosa.pyin(y, fmin=70, fmax=420, sr=SR, frame_length=1024, hop_length=256)
        f = f0[vf & ~np.isnan(f0)]
        if len(f) >= 5: f0s.append(f); spreads.append(np.std(12 * np.log2(f / np.median(f))))
        lt.append(ltas(y, SR)); ro.append(rolloff(y, SR))
        n = len(re.findall(r"[A-Za-z0-9']+", text or ""))
        e = X.frame_db(y); act = (e > np.percentile(e, 95) - 30)
        if n: wps.append(n / (len(y) / SR))
    allf = np.concatenate(f0s) if f0s else np.array([np.nan])
    peaks, at = comb_peaks(fine_ltas(ys)); ring = ring_peak(ys)
    return dict(set=name, clips=len(items), seconds=round(sum(len(y) for y in ys) / SR, 1),
                f0_med=round(float(np.median(allf)), 1), f0_p10=round(float(np.percentile(allf, 10)), 1), f0_p90=round(float(np.percentile(allf, 90)), 1),
                f0_spread_st=round(float(np.mean(spreads)), 2), rolloff_med=round(float(np.median(ro))), words_per_s=round(float(np.median(wps)), 2) if wps else None,
                ltas=[round(float(v), 1) for v in np.mean(lt, 0)], comb_top=peaks, comb_at=at, ring=ring)

def main():
    T = {}
    import csv
    for r in csv.DictReader(open(os.path.join(VOICES, "all_transcripts.csv"), encoding="utf-8-sig")): T[(r["folder"], r["file"])] = r["text"]
    sets = {}
    for v in ("CABAL", "EVA"):
        files = sorted(glob.glob(os.path.join(VOICES, v, "*.wav")))
        sets["game_" + v] = [(load(p), T.get((v, os.path.basename(p)), "")) for p in files]
    rows = json.load(open(os.path.join(OUT, "cues.json"), encoding="utf-8"))
    cue = lambda r, d="cues": (load(os.path.join(OUT, d, r["id"] + ".wav")), r["text"])
    sets["cut_all"] = [cue(r) for r in rows]
    sets["cut_FS"] = [cue(r) for r in rows if r["movie"].startswith("FS")]
    sets["cut_TS"] = [cue(r) for r in rows if not r["movie"].startswith("FS")]
    best = [r for r in rows if r["grade"] in ("A", "B") and r.get("asr_wer", 1) == 0]
    sets["cut_best"] = [cue(r) for r in best]
    if os.path.isdir(os.path.join(OUT, "cues_clean")): sets["cut_best_cg"] = [cue(r, "cues_clean") for r in best]
    ref = r"C:\Westwood\SUN\Speech\_work\refs\CABAL_ann2.wav"
    if os.path.isfile(ref): sets["ref_ann2"] = [(load(ref), json.load(open(ref[:-4] + ".json"))["text"])]
    res = []
    for k, items in sets.items():
        s = summarise(k, items); res.append(s); print({a: b for a, b in s.items() if a != "ltas"}, flush=True)
    base = {s["set"]: np.array(s["ltas"]) for s in res}; band = (THIRD_OCT >= 125) & (THIRD_OCT <= 6300)
    for s in res:
        s["ltas_rms_diff_vs_game_CABAL"] = round(float(np.sqrt(np.mean((base[s["set"]][band] - base["game_CABAL"][band]) ** 2))), 1)
        s["ltas_rms_diff_vs_game_EVA"] = round(float(np.sqrt(np.mean((base[s["set"]][band] - base["game_EVA"][band]) ** 2))), 1)
        print(s["set"], "LTAS rms diff vs game CABAL", s["ltas_rms_diff_vs_game_CABAL"], "vs game EVA", s["ltas_rms_diff_vs_game_EVA"])
    json.dump(dict(bands=THIRD_OCT.tolist(), sets=res, best_ids=[r["id"] for r in best]), open(os.path.join(OUT, "compare.json"), "w"), indent=1)

if __name__ == "__main__":
    main()

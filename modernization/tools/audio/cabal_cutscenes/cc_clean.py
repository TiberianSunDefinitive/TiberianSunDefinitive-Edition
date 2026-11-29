"""Try to clean the CABAL cutscene cues with what is on this machine, and measure what it gains.

No trained music/speech separator is installed (see cabal-cutscene-voice.md), so this uses two plain DSP methods, numpy only:
  center : stereo centre extraction. CABAL's voice is mixed to the centre (L = R); music and effects are partly wide.
           Per STFT bin, a mask from the L/R similarity 2|L R*| / (|L|^2 + |R|^2) (1 for a centred source), raised to a power
           and smoothed, applied to the mid signal.
  gate   : Wiener-style spectral gate after `center`. Noise spectrum = per-bin 20th percentile of power over a window of
           1 s either side of the cue (the bed between and around words); gain floored at -14 dB to limit artefacts.
Measures:
  on the real cues   floor_snr, gap_snr (same definitions as cc_extract.py, recomputed on the processed window) and
                     faster-whisper small.en WER against the caption text, for raw / center / center+gate
  synthetic test     clean in-game CABAL lines (Reference/Voices/CABAL), mixed in the centre over stereo music beds cut from
                     uncaptioned stretches of the same movies, at 15, 10 and 5 dB; SI-SDR of each method against the clean line.
                     This is the honest number for "what the cleaning gains", because the real cues have no clean reference.
Run:  C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I cc_clean.py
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
import glob, json, os, sys
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
import numpy as np, soundfile as sf
from scipy.signal import stft, istft, resample_poly
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cc_extract as X

OUT = X.OUT; SR = X.SR; NF = 1024; HOP = 256

def _stft(x): return stft(x, SR, nperseg=NF, noverlap=NF - HOP)[2]
def _istft(Z, n): return istft(Z, SR, nperseg=NF, noverlap=NF - HOP)[1][:n]

def smooth(M, kt=3, kf=3):
    from scipy.ndimage import uniform_filter
    return uniform_filter(M, size=(kf, kt), mode="nearest")

def center(st, power=6.0):
    L, R = _stft(st[:, 0]), _stft(st[:, 1])
    psi = 2 * np.abs(L * np.conj(R)) / (np.abs(L) ** 2 + np.abs(R) ** 2 + 1e-12)
    m = smooth(psi) ** power
    return _istft(m * (L + R) / 2, len(st)).astype(np.float32)

def gate(x, floor_db=-14.0, over=1.6, pct=20):
    Z = _stft(x); P = np.abs(Z) ** 2
    N = np.percentile(P, pct, axis=1, keepdims=True) * over
    g = np.maximum(1 - N / (P + 1e-12), 0.0); g = smooth(g, 5, 3); g = np.maximum(g, 10 ** (floor_db / 20))
    return _istft(g * Z, len(x)).astype(np.float32)

def methods(st):
    mid = st.mean(1).astype(np.float32); c = center(st)
    return {"raw": mid, "center": c, "center_gate": gate(c), "gate": gate(mid)}

def si_sdr(est, ref):
    n = min(len(est), len(ref)); est, ref = est[:n].astype(np.float64), ref[:n].astype(np.float64)
    a = (est @ ref) / (ref @ ref + 1e-12); t = a * ref; e = est - t
    return 10 * np.log10((t @ t) / (e @ e + 1e-12))

def metrics_window(y, a, b, others, w0):
    """y: processed mono window starting at absolute time w0; returns floor_snr, gap_snr like cc_extract.measure"""
    st = np.stack([y, y], 1); sh = [dict(start=o["start"] - w0, end=o["end"] - w0) for o in others]
    m = X.measure(st, a - w0, b - w0, sh); return m["floor_snr"], m["gap_snr"]

def real_cues(asr):
    rows = json.load(open(os.path.join(OUT, "cues.json"), encoding="utf-8")); src = X.movie_sources()
    os.makedirs(os.path.join(OUT, "cues_clean"), exist_ok=True); res = []; cache = {}
    for r in rows:
        name = r["movie"]
        if name not in cache:
            cache.clear(); cache[name] = (X.decode(name, src[name]), X.parse_vtt(os.path.join(X.CAPS, name + ".vtt")))
        st, cues = cache[name]
        me = [c for c in cues if abs(c["start"] - r["start"]) < 0.02 and c["speaker"] == "CABAL"][0]
        others = [o for o in cues if o is not me]
        w0 = max(0.0, r["start"] - 1.0); w1 = min(len(st) / SR, r["end"] + 1.0)
        out = methods(st[int(w0 * SR):int(w1 * SR)]); d = dict(id=r["id"])
        a0, b0 = max(w0, r["start"] - X.PAD), min(w1, r["end"] + X.PAD)
        prevs = [o["end"] for o in others if o["end"] <= r["start"] + 1e-3]; nexts = [o["start"] for o in others if o["start"] >= r["end"] - 1e-3]
        if prevs: a0 = max(a0, (max(prevs) + r["start"]) / 2)
        if nexts: b0 = min(b0, (min(nexts) + r["end"]) / 2)
        for k, y in out.items():
            d[k + "_floor_snr"], d[k + "_gap_snr"] = metrics_window(y, r["start"], r["end"], others, w0)
            cut = y[int((a0 - w0) * SR):int((b0 - w0) * SR)]
            if k == "center_gate": sf.write(os.path.join(OUT, "cues_clean", r["id"] + ".wav"), cut, SR, subtype="PCM_16")
            if asr is not None:
                g = np.gcd(16000, SR); y16 = resample_poly(cut, 16000 // g, SR // g).astype(np.float32)
                hyp = " ".join(s.text.strip() for s in asr.transcribe(y16, language="en", beam_size=5)[0]); d[k + "_wer"] = round(X.wer(r["text"], hyp), 2)
        res.append(d); print(r["id"], {k: v for k, v in d.items() if k != "id"}, flush=True)
    return res

def music_beds(min_len=4.0, n=8):
    """stereo stretches of >= min_len s with no caption, from CABAL movies, louder than -40 dBFS (music, not silence)"""
    src = X.movie_sources(); beds = []
    for name in ["FSNODM02", "FSNODM04", "FSGDIM06", "NOD_M08", "NOD_M11", "NOD_M02", "FSNODM05", "NOD_M06"]:
        st = X.decode(name, src[name]); cues = X.parse_vtt(os.path.join(X.CAPS, name + ".vtt")); t = 0.5
        edges = sorted([(c["start"], c["end"]) for c in cues]) + [(len(st) / SR, len(st) / SR)]
        for s, e in edges:
            if s - t >= min_len:
                seg = st[int(t * SR):int((t + min_len) * SR)]
                lvl = 10 * np.log10((seg ** 2).mean() + 1e-12)
                if lvl > -40: beds.append((name, round(t, 1), seg)); break
            t = max(t, e + 0.3)
    return beds[:n]

def synthetic():
    files = sorted(glob.glob(os.path.join((_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices\\CABAL'), "00-I*.wav")))[:12]
    beds = music_beds(); out = {"beds": [(b[0], b[1]) for b in beds], "results": {}}
    for snr in (15, 10, 5):
        acc = {k: [] for k in ("raw", "center", "center_gate", "gate")}
        for i, f in enumerate(files):
            x, sr = sf.read(f, dtype="float32"); x = x if x.ndim == 1 else x.mean(1)
            if sr != SR: x = resample_poly(x, SR, sr).astype(np.float32)
            name, t, bed = beds[i % len(beds)]; bed = bed[:len(x)]
            if len(bed) < len(x): x = x[:len(bed)]
            e = X.frame_db(x); sp = np.percentile(e, 95); bl = 10 * np.log10((bed.mean(1) ** 2).mean() + 1e-12)
            # scale the bed so speech (95th pct frame) sits `snr` dB above the bed's mean level, as gap_snr measures it
            g = 10 ** ((sp - snr - bl) / 20); st = np.stack([x, x], 1) + g * bed
            for k, y in methods(st).items(): acc[k].append(si_sdr(y, x))
        out["results"][snr] = {k: round(float(np.mean(v)), 1) for k, v in acc.items()}
        print("synthetic", snr, out["results"][snr], flush=True)
    return out

def main():
    from faster_whisper import WhisperModel
    asr = WhisperModel("small.en", device="cpu", compute_type="int8")
    syn = synthetic()
    res = real_cues(asr)
    json.dump(dict(synthetic=syn, cues=res), open(os.path.join(OUT, "cleaning.json"), "w"), indent=1)

if __name__ == "__main__":
    main()

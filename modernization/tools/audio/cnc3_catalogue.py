r"""Measure + transcribe the extracted Tiberium Wars unit voice lines and write transcripts.csv.

Run with the OmniVoice venv (numpy, scipy, soundfile, librosa, torch, faster-whisper):
  C:\Westwood\SUN\Reference\OmniVoice\.venv\Scripts\python.exe -I cnc3_catalogue.py [--no-asr]

Input : Reference/Voices/CNC3/voice_index.csv + voice/<SIDE>_<Unit>/*.wav   (from cnc3_extract.py)
Output: Reference/Voices/CNC3/transcripts.csv     one row per WAV
        modernization/work_cnc3/asr_cache.json    recogniser results (so a re-run only does what changed)
Columns: rel_path, asset_name, side, unit, event, duration_s, peak (dBFS), rms (dBFS), words, confidence (0..1),
         then audio_event, also_events, referenced, avg_logprob, no_speech_prob, f0_hz, f0_std_hz, centroid_hz,
         hf_ratio (energy above 6 kHz / total), lf_ratio (below 300 Hz / total), noise_floor_db, cdata, archive
confidence = exp(mean avg_logprob of the recogniser's segments, weighted by their length): the recogniser's own
estimate of how sure it is of the words (low for grunts, screams and heavy effects).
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
import argparse, csv, glob, json, math, os, sys, time
import numpy as np, soundfile as sf
from scipy.signal import resample_poly

ROOT = (_SUN_WORK + '/Reference/Voices/CNC3')
WORK = (_SUN_DEV + '/modernization/work_cnc3')
PROMPT = ("Command and Conquer unit voice lines. GDI, Nod, Kane, Tiberium, the Brotherhood, Commander, "
          "Orca, Mammoth, Juggernaut, stealth tank, ion cannon, MCV, Harvester, engineer, sniper.")


def measure(path):
    y, sr = sf.read(path, dtype="float32")
    if y.ndim > 1:
        y = y.mean(1)
    dur = len(y) / sr
    pk = float(np.abs(y).max()) if len(y) else 0.0
    rms = float(np.sqrt(np.mean(y ** 2))) if len(y) else 0.0
    db = lambda v: round(20 * math.log10(max(v, 1e-6)), 2)
    out = dict(duration_s=round(dur, 3), peak=db(pk), rms=db(rms))
    import librosa
    y16 = resample_poly(y, 1, 3).astype(np.float32) if sr == 48000 else librosa.resample(y, orig_sr=sr, target_sr=16000)
    f0m = f0s = 0.0
    if len(y16) > 2048:
        f0 = librosa.yin(y16, fmin=60, fmax=450, sr=16000, frame_length=1024, hop_length=256)
        fr = librosa.feature.rms(y=y16, frame_length=1024, hop_length=256)[0]
        n = min(len(f0), len(fr))
        v = f0[:n][(fr[:n] > max(fr[:n].max() * 0.15, 1e-4)) & (f0[:n] > 65) & (f0[:n] < 430)]
        if len(v) >= 4:
            f0m, f0s = float(np.median(v)), float(np.std(v))
    # spectrum balance on the 48 kHz signal
    n_fft = 2048
    S = np.abs(librosa.stft(y, n_fft=n_fft, hop_length=512)) ** 2
    fq = np.fft.rfftfreq(n_fft, 1 / sr)
    tot = float(S.sum()) + 1e-12
    cent = float((S.sum(1) * fq).sum() / tot)
    out["hf_ratio"] = round(float(S[fq > 6000].sum()) / tot, 5)
    out["lf_ratio"] = round(float(S[fq < 300].sum()) / tot, 4)
    fe = 10 * np.log10(S.sum(0) + 1e-12)                           # frame energies: noise floor = 10th percentile
    out["noise_floor_db"] = round(float(np.percentile(fe, 10) - fe.max()), 1)
    out["f0_hz"], out["f0_std_hz"], out["centroid_hz"] = round(f0m, 1), round(f0s, 1), round(cent, 1)
    return out


def load_asr():
    import torch
    sp = os.path.dirname(os.path.dirname(torch.__file__))
    for sub in (os.path.join(os.path.dirname(torch.__file__), "lib"), os.path.join(sp, "nvidia")):
        if os.path.isdir(sub):
            for r, _, fs in os.walk(sub):
                if any(f.endswith(".dll") for f in fs):
                    os.add_dll_directory(r)
                    os.environ["PATH"] = r + os.pathsep + os.environ["PATH"]
    from faster_whisper import WhisperModel
    return WhisperModel("large-v3", device="cuda", compute_type="float16", local_files_only=True)


HALLU = {"thank you for watching", "thanks for watching", "thank you", "thanks", "to be continued", "you", "bye",
         "the end", "subtitles by the amara.org community"}
KEYS = ("gdi", "nod", "kane", "tiberium", "brotherhood", "commander", "orca", "mammoth", "juggernaut", "sniper",
        "engineer", "stealth tank", "ion cannon", "mcv", "harvester")


def leaked(text):
    t = text.lower()
    return sum(k in t for k in KEYS) >= 4 and t.count(",") >= 3          # the glossary prompt echoed back


def is_hallu(text):
    return text.lower().strip(" .!?,…") in HALLU


def transcribe(model, path, prompt=PROMPT):
    y, sr = sf.read(path, dtype="float32")
    if y.ndim > 1:
        y = y.mean(1)
    g = math.gcd(sr, 16000)
    y = resample_poly(y, 16000 // g, sr // g).astype(np.float32)
    pk = float(np.abs(y).max())
    if pk > 0:
        y = y / pk * 0.7                                             # level-normalised for the recogniser only
    y = np.concatenate([np.zeros(4800, np.float32), y, np.zeros(4800, np.float32)])
    segs, _ = model.transcribe(y, language="en", beam_size=5, temperature=0.0, initial_prompt=prompt,
                               condition_on_previous_text=False, vad_filter=False)
    segs = list(segs)
    text = " ".join(s.text.strip() for s in segs).strip()
    wsum = sum(max(s.end - s.start, 0.05) for s in segs) or 1.0
    lp = sum(s.avg_logprob * max(s.end - s.start, 0.05) for s in segs) / wsum if segs else -9.0
    nsp = max((s.no_speech_prob for s in segs), default=1.0)
    return dict(text=text, avg_logprob=round(lp, 4), confidence=round(math.exp(lp), 4), no_speech_prob=round(nsp, 4))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--no-asr", action="store_true")
    ap.add_argument("--limit", type=int, default=0)
    a = ap.parse_args()
    rows = list(csv.DictReader(open(os.path.join(ROOT, "voice_index.csv"), encoding="utf-8")))
    if a.limit:
        rows = rows[:a.limit]
    cache_p = os.path.join(WORK, "asr_cache.json")
    cache = json.load(open(cache_p)) if os.path.exists(cache_p) else {}
    t0 = time.time()
    for i, r in enumerate(rows):
        r.update(measure(os.path.join(ROOT, r["rel_path"])))
        if i % 300 == 0:
            print("measured", i, "of", len(rows), "%.0fs" % (time.time() - t0), flush=True)
    if not a.no_asr:
        model = load_asr()
        for i, r in enumerate(rows):
            key = r["cdata"]
            if key not in cache:
                cache[key] = transcribe(model, os.path.join(ROOT, r["rel_path"]))
            if leaked(cache[key]["text"]):                              # non-speech clip: redo without the prompt
                cache[key] = transcribe(model, os.path.join(ROOT, r["rel_path"]), prompt=None)
                cache[key]["note"] = "re-run without glossary prompt (prompt echoed)"
            if i % 100 == 0:
                print("transcribed", i, "of", len(rows), "%.0fs" % (time.time() - t0), flush=True)
                json.dump(cache, open(cache_p, "w"), indent=0)
        json.dump(cache, open(cache_p, "w"), indent=0)
    cols = ["rel_path", "asset_name", "side", "unit", "event", "duration_s", "peak", "rms", "words", "confidence",
            "audio_event", "also_events", "referenced", "avg_logprob", "no_speech_prob", "f0_hz", "f0_std_hz",
            "centroid_hz", "hf_ratio", "lf_ratio", "noise_floor_db", "asr_note", "cdata", "archive"]
    with open(os.path.join(ROOT, "transcripts.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, cols)
        w.writeheader()
        for r in rows:
            c = cache.get(r["cdata"], {})
            r["words"] = c.get("text", "")
            for k in ("confidence", "avg_logprob", "no_speech_prob"):
                r[k] = c.get(k, "")
            note = c.get("note", "")
            if is_hallu(r["words"]) and r["event"] in ("Die", "Crash", "Falling", "EffortDelayedLoop", "Suppress",
                                                       "Suppressed", "Retreat"):
                note = (note + "; " if note else "") + "recogniser stock phrase on a non-word vocalisation: ignore the words"
            elif is_hallu(r["words"]):
                note = (note + "; " if note else "") + "stock phrase, check by ear"
            r["asr_note"] = note
            w.writerow({k: r.get(k, "") for k in cols})
    print("wrote transcripts.csv", len(rows))


if __name__ == "__main__":
    main()

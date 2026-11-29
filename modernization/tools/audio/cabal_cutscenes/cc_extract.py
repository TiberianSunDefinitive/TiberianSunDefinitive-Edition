"""Cut every <v CABAL> cue from the Tiberian Sun cutscenes to a WAV, with text and a cleanliness measure.

Read-only on the game: reads Captions/en/*.vtt and cutscenes/lossless/**/*.mkv (FLAC 22050 Hz stereo), writes only to
modernization/audio_library/cabal_cutscenes and a decode cache in %TEMP%/cabal_cc_decode.
Run with the OmniVoice venv (numpy, soundfile, faster-whisper):
  C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I cc_extract.py [--no-asr]

Measures per cue (all on the 22050 Hz decoded movie audio, 20 ms frames):
  speech_db   95th percentile frame level inside the cue (dBFS, mid channel)
  bed_db      median frame level in up to 0.8 s of gap before and after the cue where no other caption (any speaker) falls;
              the louder of the two sides is used; None when neither side has 0.25 s of gap
  gap_snr     speech_db - bed_db   (a lower bound on speech over music/effects, as in the survey)
  floor_snr   speech_db - 10th percentile frame level inside the cue (the bed shows through between words)
  side_db     side (L-R)/2 energy relative to mid (L+R)/2 energy inside the cue: speech is centred, so a high value means
              wide music or effects underneath
  asr_wer     word error rate of faster-whisper small.en on the cut against the caption text (intelligibility)
  grade       A: floor_snr >= 25 and (gap_snr is None or >= 15)  B: floor_snr >= 15  C: otherwise
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK, MEDIA as _SUN_MEDIA
except ImportError:
    _SUN_MEDIA = _sun_os.environ.get("SUN_MEDIA_DIR", "C:/Westwood/SUN-work")
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import argparse, csv, glob, json, os, re, subprocess, sys
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
import numpy as np, soundfile as sf

SUN = r"C:\Westwood\SUN"
FFMPEG = r"C:\Program Files\Topaz Labs LLC\Topaz Video\ffmpeg.exe"
CAPS = os.path.join(SUN, "Captions", "en")
MOVIES = os.path.join(_SUN_MEDIA, "cutscenes", "lossless")
OUT = os.path.join(SUN, "modernization", "audio_library", "cabal_cutscenes")
CACHE = os.path.join(os.environ.get("TEMP", "."), "cabal_cc_decode")
INTRO_NAMES = {"MOVIES01": "INTR0", "MOVIES02": "INTR1"}
SR = 22050
PAD = 0.06   # seconds kept either side of the caption times in the cut WAV

def ts(s):
    h, m, r = s.split(":"); return int(h) * 3600 + int(m) * 60 + float(r)

def parse_vtt(path):
    cues = []; txt = open(path, encoding="utf-8").read().replace("\r", "")
    for block in txt.split("\n\n"):
        lines = [l for l in block.split("\n") if l.strip()]
        for i, l in enumerate(lines):
            m = re.match(r"(\d+:\d+:\d+\.\d+)\s*-->\s*(\d+:\d+:\d+\.\d+)", l)
            if m:
                body = " ".join(lines[i + 1:]); sp = re.match(r"<v ([^>]+)>", body)
                speaker = sp.group(1).strip() if sp else ""
                text = re.sub(r"<[^>]+>", "", body).strip()
                cues.append(dict(start=ts(m.group(1)), end=ts(m.group(2)), speaker=speaker, text=text)); break
    return cues

def movie_sources():
    src = {}
    for p in sorted(glob.glob(os.path.join(MOVIES, "*", "*.mkv"))):
        folder = os.path.basename(os.path.dirname(p)); base = os.path.splitext(os.path.basename(p))[0].upper()
        name = INTRO_NAMES.get(folder, base) if base == "INTRO" else base
        src.setdefault(name, p)
    return src

def decode(name, path):
    os.makedirs(CACHE, exist_ok=True); out = os.path.join(CACHE, name + ".wav")
    if not os.path.isfile(out):
        subprocess.run([FFMPEG, "-hide_banner", "-loglevel", "error", "-y", "-i", path, "-vn", "-ac", "2", "-ar", str(SR),
                        "-c:a", "pcm_f32le", out], check=True)
    y, sr = sf.read(out, dtype="float32"); assert sr == SR
    return y if y.ndim == 2 else np.stack([y, y], 1)

def frame_db(x, w=0.02):
    n = int(w * SR); k = len(x) // n
    if k == 0: return np.array([-120.0])
    f = x[:k * n].reshape(k, n); return 10 * np.log10((f.astype(np.float64) ** 2).mean(1) + 1e-12)

def measure(st, a, b, others):
    mid = st.mean(1); side = (st[:, 0] - st[:, 1]) / 2
    i0, i1 = int(a * SR), int(b * SR); seg = mid[i0:i1]
    e = frame_db(seg); speech = float(np.percentile(e, 95)); floor = float(np.percentile(e, 10))
    sd = float(10 * np.log10((side[i0:i1] ** 2).sum() + 1e-12) - 10 * np.log10((seg ** 2).sum() + 1e-12))
    beds = {}
    # gap before: from max(previous caption end, a-0.8) to a ; gap after: b to min(next caption start, b+0.8)
    prev_end = max([o["end"] for o in others if o["end"] <= a + 1e-3] + [0.0])
    next_start = min([o["start"] for o in others if o["start"] >= b - 1e-3] + [len(mid) / SR])
    for side_name, (g0, g1) in (("before", (max(prev_end + 0.05, a - 0.8), a - 0.03)), ("after", (b + 0.03, min(next_start - 0.05, b + 0.8)))):
        if g1 - g0 >= 0.25:
            beds[side_name] = float(np.median(frame_db(mid[int(g0 * SR):int(g1 * SR)])))
    bed = max(beds.values()) if beds else None
    return dict(speech_db=round(speech, 1), floor_db=round(floor, 1), floor_snr=round(speech - floor, 1),
                bed_before_db=round(beds["before"], 1) if "before" in beds else None,
                bed_after_db=round(beds["after"], 1) if "after" in beds else None,
                gap_snr=round(speech - bed, 1) if bed is not None else None, side_db=round(sd, 1))

def grade(m):
    if m["floor_snr"] >= 25 and (m["gap_snr"] is None or m["gap_snr"] >= 15): return "A"
    if m["floor_snr"] >= 15 and (m["gap_snr"] is None or m["gap_snr"] >= 8): return "B"
    return "C"

def load16(path):
    """16 kHz mono float32 array (faster-whisper's own decoder does not work with the venv's PyAV)"""
    from scipy.signal import resample_poly
    y, sr = sf.read(path, dtype="float32"); y = y if y.ndim == 1 else y.mean(1)
    from math import gcd
    g = gcd(16000, sr); return resample_poly(y, 16000 // g, sr // g).astype(np.float32)

def words(s): return re.findall(r"[a-z0-9']+", s.lower().replace("-", " "))

def wer(ref, hyp):
    r, h = words(ref), words(hyp); d = list(range(len(h) + 1))
    for i in range(1, len(r) + 1):
        prev, d[0] = d[0], i
        for j in range(1, len(h) + 1):
            cur = min(d[j] + 1, d[j - 1] + 1, prev + (r[i - 1] != h[j - 1])); prev, d[j] = d[j], cur
    return d[len(h)] / max(1, len(r))

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--no-asr", action="store_true"); a = ap.parse_args()
    os.makedirs(os.path.join(OUT, "cues"), exist_ok=True)
    src = movie_sources(); rows = []
    for vtt in sorted(glob.glob(os.path.join(CAPS, "*.vtt"))):
        name = os.path.splitext(os.path.basename(vtt))[0].upper(); cues = parse_vtt(vtt)
        mine = [c for c in cues if c["speaker"] == "CABAL"]
        if not mine: continue
        st = decode(name, src[name]); dur = len(st) / SR
        for k, c in enumerate(mine, 1):
            others = [o for o in cues if o is not c]
            m = measure(st, c["start"], c["end"], others)
            a0 = max(0.0, c["start"] - PAD); b0 = min(dur, c["end"] + PAD)
            # do not run into the neighbouring caption: clamp the pad to halfway into any gap
            prevs = [o["end"] for o in others if o["end"] <= c["start"] + 1e-3]; nexts = [o["start"] for o in others if o["start"] >= c["end"] - 1e-3]
            if prevs: a0 = max(a0, (max(prevs) + c["start"]) / 2)
            if nexts: b0 = min(b0, (min(nexts) + c["end"]) / 2)
            cid = f"{name}_{k:02d}"; mid = st[int(a0 * SR):int(b0 * SR)].mean(1)
            sf.write(os.path.join(OUT, "cues", cid + ".wav"), mid, SR, subtype="PCM_16")
            open(os.path.join(OUT, "cues", cid + ".txt"), "w", encoding="utf-8").write(c["text"] + "\n")
            rows.append(dict(id=cid, movie=name, start=round(c["start"], 2), end=round(c["end"], 2), length=round(c["end"] - c["start"], 2),
                             text=c["text"], **m, grade=grade(m)))
        print(name, len(mine), flush=True)
    if not a.no_asr:
        from faster_whisper import WhisperModel
        model = WhisperModel("small.en", device="cpu", compute_type="int8")
        for r in rows:
            segs, _ = model.transcribe(load16(os.path.join(OUT, "cues", r["id"] + ".wav")), language="en", beam_size=5, vad_filter=False)
            hyp = " ".join(s.text.strip() for s in segs); r["asr"] = hyp; r["asr_wer"] = round(wer(r["text"], hyp), 2)
    json.dump(rows, open(os.path.join(OUT, "cues.json"), "w", encoding="utf-8"), indent=1)
    with open(os.path.join(OUT, "cues.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys())); w.writeheader(); w.writerows(rows)
    print(len(rows), "cues,", round(sum(r["length"] for r in rows), 1), "s")

if __name__ == "__main__":
    main()

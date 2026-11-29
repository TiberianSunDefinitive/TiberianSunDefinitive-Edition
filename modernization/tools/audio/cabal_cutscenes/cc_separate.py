"""Separate CABAL's speech from the music under the 99 cutscene cues with a trained separator, and measure what it gains.

Separator: torchaudio's Hybrid Demucs (HDEMUCS_HIGH_MUSDB_PLUS, Meta's Demucs, MIT), weights downloaded once from
download.pytorch.org/torchaudio/models/hdemucs_high_trained.pt to Reference/separator_models/hdemucs (loaded weights_only).
Model code is the torchaudio 2.8 already in the OmniVoice venv; nothing was pip-installed.

Per movie: the decoded 22050 Hz stereo track (cc_extract's cache) -> 44.1 kHz -> Demucs in 10 s chunks with 1 s linear
cross-fades on the GPU -> "vocals" stem -> 22050 Hz, cached in %TEMP%/cabal_cc_sep. Then per cue, exactly as cc_clean:
  floor_snr, gap_snr   cc_extract.measure on the separated vocals mid channel, same window and gaps
  cues_sep/<id>.wav    the same cut as cues/<id>.wav (same pad and clamps), from the separated stem; the caption .txt beside it
Synthetic test (cc_clean's): 12 clean in-game CABAL lines in the centre over the same three music beds at 15/10/5 dB,
SI-SDR of the separated vocals against the clean line.
Processing check: comb peaks and 1/3-octave spectrum (cc_compare) of the passing cues raw and separated, so a separator that
strips CABAL's effect along with the music would show.
Whisper: the transcription check needs faster-whisper small.en from the Hugging Face cache; if it is absent the script
says so and leaves asr fields empty (it does not download it). --asr-only reruns just that part.
Run:  C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I cc_separate.py [--asr-only]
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
import glob, json, os, shutil, sys
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
import numpy as np, soundfile as sf
from scipy.signal import resample_poly
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cc_extract as X
import cc_clean as C

OUT = X.OUT; SR = X.SR
WEIGHTS = (_SUN_WORK.replace("/", "\\") + '\\Reference\\separator_models\\hdemucs\\hdemucs_high_trained.pt')
SEP_CACHE = os.path.join(os.environ.get("TEMP", "."), "cabal_cc_sep")
SEP_DIR = os.path.join(OUT, "cues_sep")
# "clean enough" = grade A on the separated audio: floor SNR >= 25 dB (the in-game files' median is 27.3) and gap SNR >= 15 dB
# where a gap exists. "transcribed exactly" = Whisper small.en WER 0 on the separated cut (or, without Whisper, on the raw cut).
PASS_FLOOR, PASS_GAP = 25.0, 15.0

_M = None
def model():
    global _M
    if _M is None:
        import torch
        from torchaudio.models import hdemucs_high
        m = hdemucs_high(sources=["drums", "bass", "other", "vocals"])
        m.load_state_dict(torch.load(WEIGHTS, map_location="cpu", weights_only=True)); m.eval().cuda()
        _M = m
    return _M

def separate(st22):
    """stereo float32 (n, 2) at 22050 -> vocals stem (n, 2) at 22050"""
    import torch
    m = model(); sr = 44100
    x = torch.from_numpy(resample_poly(st22, 2, 1, axis=0).T.copy()).float().cuda()[None]
    ref = x.mean(1); mu, sd = ref.mean(), ref.std() + 1e-8; x = (x - mu) / sd
    n = x.shape[-1]; seg = int(10 * sr); ov = int(1 * sr); out = torch.zeros(1, 2, n, device=x.device); wsum = torch.zeros(n, device=x.device)
    start = 0
    while True:
        end = min(n, start + seg + ov); chunk = x[..., start:end]
        if chunk.shape[-1] < sr:   # Demucs needs some context; pad a short tail
            chunk = torch.nn.functional.pad(chunk, (0, sr - chunk.shape[-1]))
        with torch.no_grad(): v = m(chunk)[:, 3, :, :end - start]
        w = torch.ones(end - start, device=x.device)
        if start > 0: w[:ov] = torch.linspace(0, 1, ov, device=x.device)
        if end < n: w[-ov:] = torch.linspace(1, 0, ov, device=x.device)
        out[..., start:end] += v * w; wsum[start:end] += w
        if end >= n: break
        start = end - ov
    v = (out / wsum.clamp_min(1e-6)) * sd + mu
    return resample_poly(v[0].cpu().numpy().T, 1, 2, axis=0).astype(np.float32)

def sep_movie(name, src):
    os.makedirs(SEP_CACHE, exist_ok=True); p = os.path.join(SEP_CACHE, name + ".wav")
    if not os.path.isfile(p):
        st = X.decode(name, src[name]); sf.write(p, separate(st), SR, subtype="FLOAT")
    y, sr = sf.read(p, dtype="float32"); assert sr == SR
    return y

def cue_window(r, others, dur):
    a0, b0 = max(0.0, r["start"] - X.PAD), min(dur, r["end"] + X.PAD)
    prevs = [o["end"] for o in others if o["end"] <= r["start"] + 1e-3]; nexts = [o["start"] for o in others if o["start"] >= r["end"] - 1e-3]
    if prevs: a0 = max(a0, (max(prevs) + r["start"]) / 2)
    if nexts: b0 = min(b0, (min(nexts) + r["end"]) / 2)
    return a0, b0

def real_cues():
    rows = json.load(open(os.path.join(OUT, "cues.json"), encoding="utf-8")); src = X.movie_sources()
    os.makedirs(SEP_DIR, exist_ok=True); res = []; cache = {}
    for r in rows:
        name = r["movie"]
        if name not in cache:
            cache.clear(); cache[name] = (sep_movie(name, src), X.parse_vtt(os.path.join(X.CAPS, name + ".vtt")))
        voc, cues = cache[name]
        me = [c for c in cues if abs(c["start"] - r["start"]) < 0.02 and c["speaker"] == "CABAL"][0]
        others = [o for o in cues if o is not me]; dur = len(voc) / SR
        w0 = max(0.0, r["start"] - 1.0); w1 = min(dur, r["end"] + 1.0); y = voc[int(w0 * SR):int(w1 * SR)].mean(1)
        fs, gs = C.metrics_window(y, r["start"], r["end"], others, w0)
        a0, b0 = cue_window(r, others, dur); cut = voc[int(a0 * SR):int(b0 * SR)].mean(1)
        sf.write(os.path.join(SEP_DIR, r["id"] + ".wav"), cut, SR, subtype="PCM_16")
        shutil.copy(os.path.join(OUT, "cues", r["id"] + ".txt"), os.path.join(SEP_DIR, r["id"] + ".txt"))
        e = X.frame_db(cut)
        d = dict(id=r["id"], text=r["text"], length=r["length"], raw_floor_snr=r["floor_snr"], raw_gap_snr=r["gap_snr"], raw_grade=r["grade"],
                 raw_wer=r.get("asr_wer"), sep_floor_snr=fs, sep_gap_snr=gs, sep_speech_db=round(float(np.percentile(e, 95)), 1))
        d["sep_grade"] = X.grade(dict(floor_snr=fs, gap_snr=gs)); res.append(d)
        print(r["id"], d["raw_floor_snr"], "->", fs, "|", d["raw_gap_snr"], "->", gs, d["sep_grade"], flush=True)
    return res

def synthetic():
    files = sorted(glob.glob(os.path.join((_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices\\CABAL'), "00-I*.wav")))[:12]
    beds = C.music_beds(); out = {"beds": [(b[0], b[1]) for b in beds], "results": {}}
    for snr in (15, 10, 5):
        acc = []
        for i, f in enumerate(files):
            x, sr = sf.read(f, dtype="float32"); x = x if x.ndim == 1 else x.mean(1)
            if sr != SR: x = resample_poly(x, SR, sr).astype(np.float32)
            name, t, bed = beds[i % len(beds)]; bed = bed[:len(x)]
            if len(bed) < len(x): x = x[:len(bed)]
            e = X.frame_db(x); sp = np.percentile(e, 95); bl = 10 * np.log10((bed.mean(1) ** 2).mean() + 1e-12)
            g = 10 ** ((sp - snr - bl) / 20); st = (np.stack([x, x], 1) + g * bed).astype(np.float32)
            pad = SR; v = separate(np.pad(st, ((pad, pad), (0, 0))))[pad:pad + len(x)].mean(1)
            acc.append(C.si_sdr(v, x))
        out["results"][snr] = round(float(np.mean(acc)), 1); print("synthetic", snr, out["results"][snr], flush=True)
    return out

def whisper():
    try:
        from faster_whisper import WhisperModel
        return WhisperModel("small.en", device="cpu", compute_type="int8", local_files_only=True)
    except Exception as e:
        print("Whisper small.en not available offline:", type(e).__name__, str(e)[:200], flush=True); return None

def asr(res):
    m = whisper()
    if m is None: return False
    for d in res:
        segs, _ = m.transcribe(X.load16(os.path.join(SEP_DIR, d["id"] + ".wav")), language="en", beam_size=5, vad_filter=False)
        hyp = " ".join(s.text.strip() for s in segs); d["sep_asr"] = hyp; d["sep_wer"] = round(X.wer(d["text"], hyp), 2)
    return True

def processing_check(passing):
    import cc_compare as P
    comp = json.load(open(os.path.join(OUT, "compare.json"))); band = (P.THIRD_OCT >= 125) & (P.THIRD_OCT <= 6300)
    game = np.array([s for s in comp["sets"] if s["set"] == "game_CABAL"][0]["ltas"]); out = {}
    for k, d in (("raw", "cues"), ("separated", "cues_sep")):
        items = [(P.load(os.path.join(OUT, d, i + ".wav")), "") for i in passing]
        if not items: continue
        ys = [y for y, _ in items]; peaks, at = P.comb_peaks(P.fine_ltas(ys))
        lt = np.mean([P.ltas(y, SR) for y in ys], 0)
        out[k] = dict(comb_top=peaks, comb_at=at, ltas_rms_diff_vs_game_CABAL=round(float(np.sqrt(np.mean((lt[band] - game[band]) ** 2))), 1),
                      rolloff_med=round(float(np.median([P.rolloff(y, SR) for y in ys]))))
        print("processing", k, out[k], flush=True)
    return out

def summary(res, have_asr):
    def med(k, rows): v = [d[k] for d in rows if d[k] is not None]; return round(float(np.median(v)), 1) if v else None
    s = dict(cues=len(res), median_floor_raw=med("raw_floor_snr", res), median_floor_sep=med("sep_floor_snr", res),
             gap_rows=[d for d in res if d["raw_gap_snr"] is not None and d["sep_gap_snr"] is not None].__len__(),
             median_gap_raw=med("raw_gap_snr", [d for d in res if d["sep_gap_snr"] is not None]), median_gap_sep=med("sep_gap_snr", res),
             floor25_raw=sum(d["raw_floor_snr"] >= 25 for d in res), floor25_sep=sum(d["sep_floor_snr"] >= 25 for d in res),
             grade_raw={g: sum(d["raw_grade"] == g for d in res) for g in "ABC"}, grade_sep={g: sum(d["sep_grade"] == g for d in res) for g in "ABC"},
             exact_raw=sum(d["raw_wer"] == 0 for d in res))
    if have_asr: s["exact_sep"] = sum(d.get("sep_wer") == 0 for d in res)
    wk = "sep_wer" if have_asr else "raw_wer"
    passing = [d for d in res if d["sep_grade"] == "A" and d.get(wk) == 0]
    s["pass_rule"] = f"separated floor SNR >= {PASS_FLOOR} and gap SNR >= {PASS_GAP} (when a gap exists) and {wk} == 0"
    s["passing"] = [d["id"] for d in passing]; s["passing_seconds"] = round(sum(sf.info(os.path.join(SEP_DIR, d["id"] + ".wav")).duration for d in passing), 1)
    return s

def main():
    path = os.path.join(OUT, "separation.json")
    if "--asr-only" in sys.argv:
        J = json.load(open(path)); J["have_asr"] = asr(J["cues"]); J["summary"] = summary(J["cues"], J["have_asr"])
        J["processing"] = processing_check(J["summary"]["passing"]); json.dump(J, open(path, "w"), indent=1); return
    syn = synthetic()
    res = real_cues(); have = asr(res); s = summary(res, have)
    proc = processing_check(s["passing"])
    json.dump(dict(weights=WEIGHTS, synthetic=syn, summary=s, have_asr=have, processing=proc, cues=res), open(path, "w"), indent=1)
    print(json.dumps(s, indent=1))

if __name__ == "__main__":
    main()

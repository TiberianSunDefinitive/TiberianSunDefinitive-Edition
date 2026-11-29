"""Independent audio review of Speech/EVA and Speech/CABAL (pass 2). Reads only; writes its results next to itself.
Run: OmniVoice venv python -I audiocheck.py [--no-asr]"""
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
import csv, glob, json, os, re, struct, sys
import numpy as np, soundfile as sf
from scipy.signal import lfilter, resample_poly, welch

HERE = os.path.dirname(os.path.abspath(__file__))
SPEECH = r"C:\Westwood\SUN\Speech"
VOICES = (_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices')
PASS2 = (_SUN_DEV.replace("/", "\\") + '\\modernization\\docs\\_triage\\voice-lines-pass2.csv')
BUFFER = 126000; AUDHDR = 12

def parse_wav_like_engine(path):
    """mirror of vox.cpp Read_Loose_Speech: returns dict or raises."""
    d = open(path, "rb").read(); size = len(d)
    if size <= 12 or size > 1024 * 1024: raise ValueError("size")
    if d[:4] != b"RIFF" or d[8:12] != b"WAVE": raise ValueError("not RIFF WAVE")
    at = 12; have = False; fmt = ch = rate = bits = 0
    while at + 8 <= size:
        chunk = struct.unpack_from("<I", d, at + 4)[0]; room = size - (at + 8); tag = d[at:at + 4]
        if tag == b"fmt " and chunk >= 16 and room >= 16:
            fmt, ch, rate = struct.unpack_from("<HHI", d, at + 8); bits = struct.unpack_from("<H", d, at + 8 + 14)[0]; have = True
        elif tag == b"data":
            if not have or fmt != 1 or ch not in (1, 2) or bits not in (8, 16) or rate < 4000 or rate > 65535: raise ValueError("not playable PCM")
            length = min(chunk, room); length -= length % (ch * (bits // 8))
            if length == 0 or AUDHDR + length > BUFFER: raise ValueError("empty or longer than the speech buffer")
            return dict(fmt=fmt, ch=ch, rate=rate, bits=bits, data_bytes=length, file_bytes=size)
        if chunk > room: break
        at += 8 + ((chunk + 1) & ~1)
    raise ValueError("no data chunk")

def kfilter(y, sr):
    def biquad(kind, G, Q, fc):
        A = 10 ** (G / 40); w0 = 2 * np.pi * fc / sr; al = np.sin(w0) / (2 * Q); c = np.cos(w0)
        if kind == "hs":
            b = [A * ((A + 1) + (A - 1) * c + 2 * np.sqrt(A) * al), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - 2 * np.sqrt(A) * al)]
            a = [(A + 1) - (A - 1) * c + 2 * np.sqrt(A) * al, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - 2 * np.sqrt(A) * al]
        else:
            b = [(1 + c) / 2, -(1 + c), (1 + c) / 2]; a = [1 + al, -2 * c, 1 - al]
        return np.array(b) / a[0], np.array(a) / a[0]
    for k in (("hs", 4.0, 1 / np.sqrt(2), 1500.0), ("hp", 0.0, 0.5, 38.0)):
        b, a = biquad(*k); y = lfilter(b, a, y)
    return y

def lufs(y, sr):
    z = kfilter(y.astype(np.float64), sr); n = int(0.4 * sr); h = int(0.1 * sr)
    if len(z) < n: return float("nan")
    p = np.array([np.mean(z[i:i + n] ** 2) for i in range(0, len(z) - n + 1, h)])
    l = -0.691 + 10 * np.log10(p + 1e-12); p1 = p[l > -70]
    if len(p1) == 0: return float("nan")
    rel = -0.691 + 10 * np.log10(p1.mean()) - 10; p2 = p[(l > -70) & (l > rel)]
    return float(-0.691 + 10 * np.log10(p2.mean()))

def frames(y, sr, w=0.005):
    n = int(round(w * sr)); k = len(y) // n
    return 20 * np.log10(np.sqrt((y[:k * n].reshape(k, n) ** 2).mean(1)) + 1e-9), n / sr

def centroid(seg, sr):
    if len(seg) < 32: return 0.0
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) + 1e-12; f = np.fft.rfftfreq(len(seg), 1 / sr)
    return float((S * f).sum() / S.sum())

def rolloff(y, sr, q=0.99):
    f, P = welch(y, sr, nperseg=1024); c = np.cumsum(P); return float(f[np.searchsorted(c, q * c[-1])])

BANDS = [(100, 200), (200, 400), (400, 800), (800, 1600), (1600, 3200), (3200, 6400), (6400, 11000)]
def bands(y, sr):
    f, P = welch(y, sr, nperseg=1024); tot = P.sum() + 1e-20
    return [float(10 * np.log10(P[(f >= a) & (f < b)].sum() / tot + 1e-12)) for a, b in BANDS]

def words_of(t): return re.findall(r"[A-Za-z0-9']+(?:-[A-Za-z0-9']+)*", t)

def analyse(y, sr, text):
    e, w = frames(y, sr); ref = float(np.percentile(e, 95)); n = len(e); dur = len(y) / sr
    act20 = e > ref - 20
    on_i = 0
    for i in range(n):
        if act20[i] and act20[i:i + 6].sum() >= min(4, n - i): on_i = i; break
    loud = np.where(e > ref - 24)[0]; last_i = int(loud[-1]); first20 = int(np.where(act20)[0][0]); last20 = int(np.where(act20)[0][-1])
    # start
    pre = e[:max(on_i - 2, 0)] - ref                       # everything up to 10 ms before the clear onset
    pre_above35 = float((pre > -35).sum() * w); pre_above45 = float((pre > -45).sum() * w)
    pre_max = float(pre.max()) if len(pre) else -120.0
    m = np.where(pre > -35)[0]; nn = int(round(w * sr))
    pre_cent = centroid(np.concatenate([y[i * nn:(i + 1) * nn] for i in m]), sr) if len(m) else 0.0
    onset_cent = centroid(y[on_i * nn:(on_i + 6) * nn], sr)
    # end
    tail_after = dur - (last_i + 1) * w
    end20 = float(e[-4:].mean() - ref); end10 = float(e[-2:].mean() - ref)
    # level 110..70 ms before the end (where a 70 ms fade would start): is live speech being faded?
    k1 = max(n - int(0.11 / w), 0); k2 = max(n - int(0.07 / w), 1); prefade = float(e[k1:k2].max() - ref) if k2 > k1 else -120.0
    # decay shape: level of 20 ms windows over the last 120 ms
    decay = [round(float(e[max(n - j - 4, 0):n - j].mean() - ref), 1) for j in (20, 16, 12, 8, 4, 0)]
    # gaps
    gaps = []; i = first20
    while i <= last20:
        if not act20[i]:
            j = i
            while j <= last20 and not act20[j]: j += 1
            if (j - i) * w >= 0.03: gaps.append((round(i * w, 3), round(j * w, 3)))
            i = j
        else: i += 1
    on30 = np.where(e > ref - 30)[0][0] * w; off35 = (np.where(e > ref - 35)[0][-1] + 1) * w
    span = off35 - on30; nw = len(re.findall(r"[A-Za-z0-9']+", text.replace("-", " ")))
    return dict(dur=round(dur, 3), ref=round(ref, 1), onset=round(on_i * w, 3), pre_max=round(pre_max, 1), pre35=round(pre_above35, 3), pre45=round(pre_above45, 3), pre_cent=round(pre_cent),
                onset_cent=round(onset_cent), first_abs=round(float(abs(y[0])), 5), last_abs=round(float(abs(y[-1])), 5), tail_after=round(tail_after, 3), end20=round(end20, 1), end10=round(end10, 1),
                prefade=round(prefade, 1), decay=decay, gaps=gaps, gap_max=round(max([b - a for a, b in gaps], default=0.0), 3), span=round(span, 3), wps=round(nw / span, 3) if span > 0 else 0, nwords=nw,
                speech_on=round(float(on30), 3), speech_off=round(float(off35), 3),
                peak=round(float(20 * np.log10(np.abs(y).max() + 1e-9)), 2), lufs=round(lufs(y, sr), 2), roll99=round(rolloff(y, sr)), roll95=round(rolloff(y, sr, 0.95)), bands=[round(b, 1) for b in bands(y, sr)],
                floor=round(float(np.percentile(e, 5)), 1))

def pause_spec(row):
    text = row["text"].strip(); note = row["pause_notes"].strip().lower(); w = words_of(text); kind, k = "none", None
    m = re.search(r"[A-Za-z0-9][.:](?=\s+[A-Za-z0-9])", text)
    if "even pacing" in note: kind = "even"
    elif m: k = len(words_of(text[:m.end()])); kind = "warning" if text[m.end() - 1] == ":" else "period"
    else:
        mm = re.search(r"beat after '([^']+)'", note)
        if mm: k = len(words_of(mm.group(1))); kind = "short" if "short beat" in note else "beat"
    frac = None
    if k and k < len(w):
        L = [len(re.sub(r"[^A-Za-z0-9]", "", x)) for x in w]; frac = sum(L[:k]) / sum(L)
    return kind, k, frac

ONES = "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen".split()
TENS = "_ _ twenty thirty forty fifty sixty seventy eighty ninety".split()
def norm(s):
    s = s.lower().replace("&", " and ")
    s = re.sub(r"\d+", lambda m: (ONES[int(m.group())] if int(m.group()) < 20 else TENS[int(m.group()) // 10] + ("" if int(m.group()) % 10 == 0 else ONES[int(m.group()) % 10])) if int(m.group()) < 100 else m.group(), s)
    return re.sub(r"[^a-z]", "", s)

def boundary_gap(a, k, frac, wt, text):
    """longest sub-threshold run at the word boundary after word k. strict: run overlapping [end_k-0.06, start_k+1+0.06] from recogniser word times;
    loose: run whose centre lies within 15 % of the speech span of the letter-fraction position."""
    strict = None; tb = None
    if wt:
        target = norm(" ".join(words_of(text)[:k])); acc = ""
        for i, (s, e_, wd) in enumerate(wt[:-1]):
            acc += norm(wd)
            if acc == target:
                lo, hi = e_ - 0.06, wt[i + 1][0] + 0.06; tb = (round(e_, 2), round(wt[i + 1][0], 2))
                c = [b - g for g, b in a["gaps"] if b > lo and g < hi]; strict = round(max(c), 3) if c else 0.0
                break
    loose = None
    if frac is not None:
        pos = a["speech_on"] + frac * a["span"]
        c = [b - g for g, b in a["gaps"] if abs((g + b) / 2 - pos) <= 0.15 * a["span"]]; loose = round(max(c), 3) if c else 0.0
    return strict, loose, tb

def main():
    do_asr = "--no-asr" not in sys.argv
    rows = {(r["voice"], r["vox_id"]): r for r in csv.DictReader(open(PASS2, encoding="utf-8-sig"))}
    T = list(csv.DictReader(open(os.path.join(VOICES, "all_transcripts.csv"), encoding="utf-8-sig")))
    out = {"files": {}, "orig": {}, "pass1": {}}
    # originals (announcer set 00-I)
    for r in T:
        if r["folder"] in ("EVA", "CABAL") and r["id"].startswith("00-I"):
            p = os.path.join(VOICES, r["folder"], r["file"])
            if not os.path.exists(p): continue
            y, sr = sf.read(p, dtype="float64"); y = y if y.ndim == 1 else y.mean(1)
            if len(y) < sr * 0.4: continue
            a = analyse(y, sr, r["text"]); a["sr"] = sr; a["text"] = r["text"]; out["orig"][f"{r['folder']}/{r['id']}"] = a
    models = {}
    if do_asr:
        tl = (_SUN_WORK + '/Reference/OmniVoice/.venv/Lib/site-packages/torch/lib').replace("/", os.sep)
        os.environ["PATH"] = tl + os.pathsep + os.environ.get("PATH", ""); os.add_dll_directory(tl)
        from faster_whisper import WhisperModel
        snap = lambda n: glob.glob(os.path.join((_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models\\hub'), n, "snapshots", "*"))[0]
        models["small"] = WhisperModel(snap("models--Systran--faster-whisper-small.en"), device="cpu", compute_type="int8")
        try:
            models["large"] = WhisperModel(snap("models--Systran--faster-whisper-large-v3"), device="cuda", compute_type="float16")
            list(models["large"].transcribe(np.zeros(16000, np.float32), language="en")[0])
        except Exception as ex:
            print("large-v3 on cuda failed:", ex, flush=True); models["large"] = WhisperModel(snap("models--Systran--faster-whisper-large-v3"), device="cpu", compute_type="int8")
    def asr(name, y, sr, pad, wordts=False):
        z = resample_poly(y, 16000, sr).astype(np.float32) if sr != 16000 else y.astype(np.float32)
        if pad: z = np.concatenate([np.zeros(int(pad * 16000), np.float32), z, np.zeros(int(pad * 16000), np.float32)])
        segs, _ = models[name].transcribe(z, language="en", beam_size=5, vad_filter=False, temperature=0.0, word_timestamps=wordts, condition_on_previous_text=False)
        segs = list(segs); txt = " ".join(s.text.strip() for s in segs).strip()
        wt = [(w.start - pad, w.end - pad, w.word.strip()) for s in segs for w in (s.words or [])] if wordts else None
        return txt, wt
    for voice in ("EVA", "CABAL"):
        for p in sorted(glob.glob(os.path.join(SPEECH, voice, "*"))):
            vid = os.path.splitext(os.path.basename(p))[0]; key = f"{voice}/{vid}"; row = rows.get((voice, vid)); rec = {"path": p, "row": bool(row)}
            if not p.lower().endswith(".wav"): rec["error"] = "not a .wav"; out["files"][key] = rec; continue
            try: rec["wav"] = parse_wav_like_engine(p)
            except Exception as ex: rec["error"] = "engine parser: " + str(ex); out["files"][key] = rec; continue
            y, sr = sf.read(p, dtype="float64"); info = sf.info(p); rec["subtype"] = info.subtype; rec["channels"] = info.channels; rec["sr"] = sr
            raw16 = sf.read(p, dtype="int16")[0]; rec["clipped"] = int((np.abs(raw16.astype(np.int32)) >= 32767).sum())
            y = y if y.ndim == 1 else y.mean(1); text = row["text"] if row else ""
            a = analyse(y, sr, text); rec.update(a); rec["text"] = text
            if row:
                rec["action"] = row["action"]; rec["max_seconds"] = float(row["max_seconds"]); rec["pause_note"] = row["pause_notes"]
                kind, k, frac = pause_spec(row); rec["kind"] = kind; rec["k"] = k; rec["frac"] = frac
            if do_asr:
                s_pad, wt = asr("small", y, sr, 0.3, True); s_raw, _ = asr("small", y, sr, 0.0); l_pad, wt2 = asr("large", y, sr, 0.3, True)
                rec["asr_small_pad"] = s_pad; rec["asr_small_raw"] = s_raw; rec["asr_large_pad"] = l_pad
                rec["ok_small_pad"] = norm(s_pad) == norm(text); rec["ok_small_raw"] = norm(s_raw) == norm(text); rec["ok_large_pad"] = norm(l_pad) == norm(text)
                rec["words_small"] = [(round(a_, 2), round(b_, 2), c_) for a_, b_, c_ in wt]; rec["words_large"] = [(round(a_, 2), round(b_, 2), c_) for a_, b_, c_ in wt2]
                if row and rec.get("k") and rec["kind"] not in ("none", "even"):
                    s1 = boundary_gap(a, rec["k"], rec["frac"], wt, text); s2 = boundary_gap(a, rec["k"], rec["frac"], wt2, text)
                    rec["gap_strict_small"], rec["gap_loose"], rec["tb_small"] = s1; rec["gap_strict_large"], _, rec["tb_large"] = s2
            elif row and rec.get("k") and rec["kind"] not in ("none", "even"):
                _, rec["gap_loose"], _ = boundary_gap(a, rec["k"], rec["frac"], None, text)
            out["files"][key] = rec; print(key, rec.get("asr_small_pad", ""), "|", rec.get("asr_large_pad", ""), flush=True)
    # pass-1 backups
    for voice in ("EVA", "CABAL"):
        for p in sorted(glob.glob(os.path.join(SPEECH, "_work", "pass1", voice, "*.wav"))):
            vid = os.path.splitext(os.path.basename(p))[0]
            try:
                wv = parse_wav_like_engine(p); y, sr = sf.read(p, dtype="float64"); a = analyse(y, sr, rows.get((voice, vid), {}).get("old_text", "") or "x y")
                a["wav"] = wv; a["mtime"] = os.path.getmtime(p); a["sr"] = sr; out["pass1"][f"{voice}/{vid}"] = a
            except Exception as ex: out["pass1"][f"{voice}/{vid}"] = {"error": str(ex)}
    json.dump(out, open(os.path.join(HERE, "audiocheck.json"), "w"), indent=1)
    print("done", len(out["files"]), len(out["orig"]), len(out["pass1"]))

if __name__ == "__main__": main()

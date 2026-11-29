"""Post-process pause fix for the pass-2 announcer lines (no regeneration, no new takes).

For each file the b21 review lists as failing the pause, re-measure the pause at the named word boundary
(faster-whisper small.en word timings, cut refined to the lowest-energy point inside the gap), and insert room
tone there until the pause reaches the target (0.30 s at a sentence end / after "Warning:", 0.16 s at a beat).
8 ms raised-cosine fades on both sides of the cut. Nothing else in the audio changes (samples outside the
splice are bit-identical). Originals are copied once to Speech/_work/pass2_prepause/<VOICE>/ and a rerun always
starts from that copy, so the script is idempotent.

Run: C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I pass2_pauses.py [--dry] [--ids VOX_A,VOX_B]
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
import argparse, csv, glob, os, re, shutil, sys, zlib
import numpy as np, soundfile as sf
from scipy.signal import resample_poly

ROOT = r"C:\Westwood\SUN"
SPEECH = ROOT + r"\Speech"
BACKUP = SPEECH + r"\_work\pass2_prepause"
TRIAGE = ROOT + r"\modernization\docs\_triage"
LIST_CSV = TRIAGE + r"\voice-lines-pass2.csv"
REVIEW_MD = TRIAGE + r"\done\b21-voice-pass2-review.md"
REVIEW_CSV = TRIAGE + r"\done\b21-voice-pass2-review-measurements.csv"
SR = 22050
MAX_SAMPLES = int(2.85 * SR)       # engine speech buffer limit (125,988 bytes of PCM is the hard cap; 2.85 s per the notes)
FADE = int(round(0.008 * SR))      # 8 ms raised-cosine
TARGET = {"period": 0.30, "warning": 0.30, "beat": 0.16, "short beat": 0.16}
SET_ASIDE = {"VOX_WDT_CAPITAL_SIEGE"}     # text cannot hold a sentence pause in the buffer: largest pause that fits
DIP_DB = -12.5                     # the cut must sit at least this far under the speech level (p95 of 5 ms frames)
SNAP = glob.glob((_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models\\hub\\models--Systran--faster-whisper-small.en\\snapshots\\*'))[0]
_WM = None


def asr(y, words=False):
    global _WM
    from faster_whisper import WhisperModel
    if _WM is None: _WM = WhisperModel(SNAP, device="cpu", compute_type="int8")
    x = resample_poly(np.asarray(y, np.float32) / 32768.0, 16000, SR).astype(np.float32)
    x = np.concatenate([np.zeros(3200, np.float32), x, np.zeros(3200, np.float32)])
    segs, _ = _WM.transcribe(x, language="en", beam_size=5, vad_filter=False, temperature=0.0, word_timestamps=words)
    segs = list(segs)
    text = " ".join(s.text for s in segs).strip()
    if not words: return text
    w = [(re.sub(r"[^a-z]", "", t.word.lower()), t.start - 0.2, t.end - 0.2) for s in segs for t in (s.words or [])]
    return text, [a for a in w if a[0]]


def norm(s):
    s = s.lower().replace("-", " ").replace("m.c.v.", "mcv").replace("m. c. v.", "mcv").replace("m c v", "mcv")
    return re.sub(r"[^a-z]", "", s)


def frame_db(y):
    n = len(y) // 110
    r = np.sqrt((y[:n * 110].astype(np.float64).reshape(n, 110) ** 2).mean(1)) + 1e-9
    return 20 * np.log10(r / np.percentile(r, 95)), r


def pause_in(y, lo, hi):
    """longest run (>=30 ms) of 5 ms frames at <= -20 dB re speech that overlaps [lo, hi] seconds."""
    db, _ = frame_db(y)
    low = db < -20.0
    best, i = 0, 0
    while i < len(low):
        if low[i]:
            j = i
            while j < len(low) and low[j]: j += 1
            if j - i >= 6 and i * 0.005 < hi and j * 0.005 > lo: best = max(best, (j - i) * 0.005)
            i = j
        else: i += 1
    return best


def find_cut(y, words, expected, n_after):
    """sample index of the lowest-energy point in the gap between the words on each side of the named boundary."""
    exp = [norm(w) for w in expected.split()]
    L = sum(len(w) for w in exp[:n_after])
    cum, tot = [], 0
    for w in words:
        tot += len(w[0]); cum.append(tot)
    cands = [(abs(cum[k - 1] - L), k) for k in range(1, len(words))]
    if not cands: return None
    _, k = min(cands)
    a, b = words[k - 1][2], words[k][1]
    lo, hi = min(a, b) - 0.04, max(a, b) + 0.04
    s0, s1 = max(int(lo * SR), FADE * 2), min(int(hi * SR), len(y) - FADE * 2)
    if s1 - s0 < 20: return None
    w = 88
    sq = np.concatenate([[0.0], np.cumsum(y.astype(np.float64) ** 2)])
    idx = np.arange(s0, s1)
    lev = np.sqrt((sq[np.minimum(idx + w // 2, len(y))] - sq[np.maximum(idx - w // 2, 0)]) / w) + 1e-9
    ref = np.percentile(frame_db(y)[1], 95)
    db = 20 * np.log10(lev / ref)
    near = np.where(db <= db.min() + 1.5)[0]
    c = int(idx[int(np.median(near))])
    return c, float(db.min()), (lo, hi), (words[k - 1][0], words[k][0])


def room_tone(y, n, rng):
    """noise matched to the file's own floor: level and spectral shape of its quietest 5 ms frames."""
    nf = len(y) // 110
    fr = y[:nf * 110].reshape(nf, 110).astype(np.float64)
    r = np.sqrt((fr ** 2).mean(1))
    ok = r > 0
    thr = np.percentile(r[ok], 10) if ok.any() else 0
    q = fr[(r <= thr) & ok]
    rms = float(np.sqrt((q ** 2).mean())) if len(q) else 1.0
    rms = max(rms, 0.7)
    white = rng.standard_normal(n + 256)
    if len(q) >= 4:
        P = np.zeros(65)
        for f in q:
            P += np.abs(np.fft.rfft(f[:110] * np.hanning(110), 128)) ** 2
        mag = np.sqrt(P / len(q) + 1e-12)
        h = np.fft.fftshift(np.fft.irfft(mag, 128)) * np.hanning(128)
        white = np.convolve(white, h, mode="same")
    out = white[128:128 + n]
    return out * (rms / (out.std() + 1e-12))


def splice(y, c, n, seed):
    rng = np.random.default_rng(seed)
    out = np.zeros(len(y) + n)
    out[:c] = y[:c]
    out[c + n:] = y[c:]
    ramp = 0.5 - 0.5 * np.cos(np.pi * (np.arange(FADE) + 0.5) / FADE)
    out[c - FADE:c] *= ramp[::-1]
    out[c + n:c + n + FADE] *= ramp
    nz = room_tone(y, n + 2 * FADE, rng)
    env = np.ones(n + 2 * FADE); env[:FADE] = ramp; env[-FADE:] = ramp[::-1]
    out[c - FADE:c + n + FADE] += nz * env
    return np.clip(np.round(out), -32768, 32767).astype(np.int16)


def review_ids():
    ids = []
    for ln in open(REVIEW_MD, encoding="utf-8"):
        m = re.match(r"\| (CABAL|EVA) `(VOX_\w+)` \|", ln)
        if m: ids.append((m.group(1), m.group(2)))
    return ids


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--dry", action="store_true"); ap.add_argument("--ids")
    args = ap.parse_args()
    meas = {(r["voice"], r["id"]): r for r in csv.DictReader(open(REVIEW_CSV, encoding="utf-8"))}
    rows = []
    for voice, vid in review_ids():
        if args.ids and vid not in args.ids.split(","): continue
        rows.append((voice, vid))
    report = []
    for voice, vid in rows:
        m = meas[(voice, vid)]
        kind, nafter, text = m["pause_kind"], int(m["after_word"]), m["text"]
        tgt = TARGET.get(kind, 0.16)
        live = f"{SPEECH}\\{voice}\\{vid}.wav"
        bak = f"{BACKUP}\\{voice}\\{vid}.wav"
        if not os.path.exists(bak) and not args.dry:
            os.makedirs(os.path.dirname(bak), exist_ok=True); shutil.copy2(live, bak)
        src = bak if os.path.exists(bak) else live
        y, sr = sf.read(src, dtype="int16")
        info = sf.info(src)
        assert sr == SR and y.ndim == 1 and info.subtype == "PCM_16", (vid, info)
        text0, words = asr(y, words=True)
        rec = dict(voice=voice, id=vid, kind=kind, target=tgt, before="", after="", status="", note="")
        cut = find_cut(y, words, text, nafter) if len(words) > 1 else None
        if cut is None:
            rec.update(status="left", note=f"no word boundary found in timings ({text0!r})"); report.append(rec); continue
        c, dipdb, (lo, hi), pair = cut
        before = pause_in(y, lo - 0.03, hi + 0.03)
        rec["before"] = round(before, 3)
        if dipdb > DIP_DB:
            rec.update(status="left", note=f"no dip at {pair[0]}|{pair[1]}: lowest level {dipdb:.1f} dB re speech (voiced)"); report.append(rec); continue
        avail = (MAX_SAMPLES - len(y)) / SR - 0.002
        want = tgt if vid not in SET_ASIDE else 9.0
        n_s = max(0.0, want - before)
        note = ""
        cap = max(0.0, avail)
        if n_s > cap:
            n_s = cap; note = f"buffer: {len(y)/SR:.3f} s file, {cap*1000:.0f} ms fits"
        seed = zlib.crc32(f"{voice}{vid}".encode())
        z = y
        for it in range(4):
            n = int(round(n_s * SR))
            if n < 1: break
            z = splice(y, c, n, seed)
            after = pause_in(z, lo - 0.03, hi + 0.03 + n / SR)
            if vid in SET_ASIDE or after >= tgt - 0.002 or n_s >= cap: break
            n_s = min(cap, n_s + (tgt - after) + 0.006)
        if n < 1:
            rec.update(status="left", note=f"no room in the {MAX_SAMPLES/SR:.2f} s buffer ({len(y)/SR:.3f} s file)"); report.append(rec); continue
        # verification
        f = z.astype(np.int64)
        ok, why = True, []
        if len(z) > MAX_SAMPLES: ok = False; why.append("over buffer")
        if int(np.abs(f).max()) > int(np.abs(y.astype(np.int64)).max()): ok = False; why.append("peak grew (clip risk)")
        if int(np.abs(f).max()) >= 32767: ok = False; why.append("clipped")
        d0 = int(np.abs(np.diff(y.astype(np.int64))).max())
        seg = f[max(c - FADE * 2, 0):c + n + FADE * 2]
        d1 = int(np.abs(np.diff(seg)).max())
        if d1 > d0: ok = False; why.append(f"splice step {d1} > file max {d0}")
        text1 = asr(z)
        if norm(text1) != norm(text0): ok = False; why.append(f"transcript changed {text0!r} -> {text1!r}")
        after = pause_in(z, lo - 0.03, hi + 0.03 + n / SR)
        reached = after >= tgt - 0.002
        if vid not in SET_ASIDE and not reached and not note: ok = False; why.append("target not reached")
        rec.update(after=round(after, 3), step=f"{d1}/{d0}", seconds=round(len(z) / SR, 3), at=f"{c/SR:.3f}s {pair[0]}|{pair[1]}")
        if not ok:
            rec.update(status="left", note="verify failed: " + "; ".join(why))
        else:
            if not args.dry: sf.write(live, z, SR, subtype="PCM_16")
            rec.update(status="changed", note=(note + " " if note else "") + ("set aside: largest that fits" if vid in SET_ASIDE else ("" if reached else "target not reached")).strip())
        report.append(rec)
        print(voice, vid, rec["before"], rec["after"], rec["status"], rec["note"], flush=True)
    if not args.dry:
        os.makedirs(BACKUP, exist_ok=True)
        with open(BACKUP + r"\pass2_pauses_report.csv", "w", newline="", encoding="utf-8") as fh:
            keys = ["voice", "id", "kind", "target", "before", "after", "step", "seconds", "at", "status", "note"]
            w = csv.DictWriter(fh, keys, extrasaction="ignore"); w.writeheader(); w.writerows(report)
    print("\nvoice | file | target | before | after | status | note")
    for r in report:
        print(f"{r['voice']} | {r['id']} | {r['target']} | {r['before']} | {r['after']} | {r['status']} | {r['note']}")


if __name__ == "__main__":
    main()

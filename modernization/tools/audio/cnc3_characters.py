r"""Write Reference/Voices/CNC3/CHARACTERS.md (one section per unit voice) from transcripts.csv and the WAVs.

Run with the OmniVoice venv:
  C:\Westwood\SUN\Reference\OmniVoice\.venv\Scripts\python.exe -I cnc3_characters.py

Everything in the file is measured, not heard: pitch (harmonic product spectrum on up to 20 lines per unit), spectrum balance
(hiss / band limit = how much radio-style processing the line carries), speaking rate (recogniser words per second)
and a timbre vector (mean MFCC 1-20 of the voiced frames) for the 'same actor?' comparison.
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
import csv, collections, math, os, re, statistics as st, sys
import numpy as np, soundfile as sf, librosa
from scipy.signal import resample_poly

ROOT = (_SUN_WORK + '/Reference/Voices/CNC3')
VOICE_EVENT = re.compile(r"^(GDI|NOD)_(.+?)_Voice(.*)$", re.I)
ALIAS = {"emmisary": "Emissary", "firehawk": "Firehawk"}
EDGES = [450, 2400, 6400, 10000]


def feat(path):
    y, sr = sf.read(path, dtype="float32")
    if y.ndim > 1:
        y = y.mean(1)
    S = np.abs(librosa.stft(y, n_fft=2048, hop_length=512)) ** 2
    e = S.sum(0)
    keep = e > e.max() * 0.02
    if keep.sum() < 2:
        keep[:] = True
    p = S[:, keep].mean(1)
    fq = np.fft.rfftfreq(2048, 1 / sr)
    core = p[(fq >= 450) & (fq < 2400)].sum()
    hiss = p[(fq >= 6400) & (fq < 10000)].sum()
    mid = p[(fq >= 2400) & (fq < 6400)].sum()
    low = p[fq < 200].sum()
    cs = np.cumsum(p) / p.sum()                       # frequency below which 99.5 % of the speech-frame energy lies
    cut = float(fq[int(np.searchsorted(cs, 0.995))])
    y16 = resample_poly(y, 1, 3).astype(np.float32) if sr == 48000 else librosa.resample(y, orig_sr=sr, target_sr=16000)
    m = librosa.feature.mfcc(y=y16, sr=16000, n_mfcc=21, n_fft=512, hop_length=160, n_mels=40, fmin=100, fmax=5500)[1:]
    fr = librosa.feature.rms(y=y16, frame_length=512, hop_length=160)[0]
    n = min(m.shape[1], len(fr))
    act = fr[:n] > fr[:n].max() * 0.15
    mfcc = m[:, :n][:, act].mean(1) if act.sum() >= 3 else m.mean(1)
    return dict(hiss_db=10 * math.log10(hiss / core + 1e-12), mid_db=10 * math.log10(mid / core + 1e-12),
                low_db=10 * math.log10(low / core + 1e-12), cut_hz=cut, mfcc=mfcc)


def pitch(path):
    """Voiced-frame F0 estimates (Hz) of one line by harmonic product spectrum: robust against the hiss and band
    limiting of the radio-style lines, where pyin/yin return nothing or octave errors."""
    y, sr = sf.read(path, dtype="float32")
    if y.ndim > 1:
        y = y.mean(1)
    y = resample_poly(y, 1, 3).astype(np.float32) if sr == 48000 else librosa.resample(y, orig_sr=sr, target_sr=16000)
    N, H = 1024, 160
    fr = librosa.util.frame(np.pad(y, (N // 2, N // 2)), frame_length=N, hop_length=H) * np.hanning(N)[:, None]
    e = np.sqrt((fr ** 2).mean(0))
    X = np.abs(np.fft.rfft(fr, n=8192, axis=0))
    fq = np.fft.rfftfreq(8192, 1 / 16000)
    lo, hi = int(65 / (16000 / 8192)), int(420 / (16000 / 8192))
    out = []
    for t in range(X.shape[1]):
        if e[t] < e.max() * 0.2:
            continue
        sp = np.log(X[:, t] + 1e-6)
        h = sum(sp[np.arange(lo, hi) * k] for k in range(1, 6))
        i = int(np.argmax(h))
        if (h[i] - np.median(h)) / (np.std(h) + 1e-9) > 2.5:
            out.append(fq[lo + i])
    return np.array(out)


def main():
    rows = list(csv.DictReader(open(os.path.join(ROOT, "transcripts.csv"), encoding="utf-8")))
    units = collections.OrderedDict()
    for r in rows:
        units.setdefault((r["side"], r["unit"]), []).append(r)

    # events per unit: every (unit, event) that references a file counts it, shared files included
    ev_files = collections.defaultdict(lambda: collections.defaultdict(set))
    for r in rows:
        if r["referenced"] == "no":
            continue
        for full in [r["audio_event"]] + [x for x in r["also_events"].split(";") if x]:
            m = VOICE_EVENT.match(full)
            if m:
                u = ALIAS.get(m.group(2).lower(), m.group(2))
                ev_files[(m.group(1).upper(), u)][m.group(3)].add(r["asset_name"])
    orphan = collections.defaultdict(lambda: collections.Counter())
    for r in rows:
        if r["referenced"] == "no":
            orphan[(r["side"], r["unit"])][r["event"]] += 1

    # features
    F = {}
    for i, r in enumerate(rows):
        F[r["rel_path"]] = feat(os.path.join(ROOT, r["rel_path"]))
        if i % 400 == 0:
            print("features", i, len(rows), flush=True)
    # pitch on a spread of up to 14 lines per unit (0.8 s or longer, speech events)
    P = {}
    for k, l in units.items():
        c = [r for r in l if float(r["duration_s"]) >= 0.8 and r["event"] not in ("Die", "Crash", "Falling", "EffortDelayedLoop")]
        c.sort(key=lambda r: r["rel_path"])
        step = max(1, len(c) // 20)
        v = []
        for r in c[::step][:20]:
            v.append(pitch(os.path.join(ROOT, r["rel_path"])))
        v = np.concatenate([x for x in v if len(x)]) if any(len(x) for x in v) else np.array([])
        P[k] = (float(np.median(v)), float(np.percentile(v, 25)), float(np.percentile(v, 75)), len(v)) if len(v) > 20 else (0, 0, 0, 0)
        print("pitch", k, "%.0f Hz" % P[k][0], "hiss %.1f cut %.0f" % (st.median(F[r["rel_path"]]["hiss_db"] for r in l), st.median(F[r["rel_path"]]["cut_hz"] for r in l)), flush=True)

    U = {}
    for k, l in units.items():
        sp = collections.Counter(r["asset_name"].split("_")[0] for r in l)
        spl = collections.Counter(s.lower() for s in sp.elements())
        hs = [F[r["rel_path"]] for r in l]
        words = [r for r in l if r["words"].strip() and not r["asr_note"] and r["event"] not in ("Die", "Crash", "Falling", "EffortDelayedLoop")]
        wps = st.median(len(r["words"].split()) / float(r["duration_s"]) for r in words) if words else 0
        U[k] = dict(n=len(l), dur=sum(float(r["duration_s"]) for r in l), spk=sp,
                    hiss=st.median(h["hiss_db"] for h in hs), cut=st.median(h["cut_hz"] for h in hs),
                    low=st.median(h["low_db"] for h in hs), rms=st.median(float(r["rms"]) for r in l),
                    peak=st.median(float(r["peak"]) for r in l), wps=wps,
                    nf=st.median(float(r["noise_floor_db"]) for r in l),
                    mf=np.mean([h["mfcc"] for h in hs], 0), mfsd=np.std([h["mfcc"] for h in hs], 0) + 1e-6,
                    f0=P[k])

    def processing(u):
        h, c = u["hiss"], u["cut"]
        if h > -15:
            return "radio: strong static bed (noise to ~%.0f kHz)" % (c / 1000)
        if h > -21:
            return "radio: audible static bed (noise to ~%.0f kHz)" % (c / 1000)
        if h > -31:
            return "light: faint noise, energy ends ~%.0f kHz" % (c / 1000)
        return "clean: no static bed, narrow band (energy ends ~%.1f kHz)" % (c / 1000)

    def sex(f0):
        if f0 <= 0:
            return "n/a (screams / efforts only)"
        if f0 < 140:
            return "male, deep (~%.0f Hz)" % f0
        if f0 < 190:
            return "male (~%.0f Hz)" % f0
        if f0 < 250:
            return "ambiguous: high male or low female (~%.0f Hz)" % f0
        return "female (~%.0f Hz)" % f0

    def tone(u):
        t = []
        f0, p10, p90, _ = u["f0"]
        if f0 > 0:
            rng = (p90 - p10) / f0                                         # inter-quartile spread / median
            t.append("wide pitch range (expressive)" if rng > 0.45 else "narrow pitch range (flat / controlled)" if rng < 0.2 else "moderate pitch range")
        if u["wps"]:
            t.append("fast" if u["wps"] > 3.6 else "slow, deliberate" if u["wps"] < 2.2 else "medium pace")
        t.append("loud and compressed" if u["rms"] > -15 else "quiet" if u["rms"] < -22 else "medium level")
        return ", ".join(t)

    # actor similarity: Euclidean distance of mean MFCC vectors scaled by the within-unit spread, plus pitch
    keys = list(units)
    def dist(a, b):
        sd = np.sqrt((U[a]["mfsd"] ** 2 + U[b]["mfsd"] ** 2) / 2)
        return float(np.sqrt(np.mean(((U[a]["mf"] - U[b]["mf"]) / sd) ** 2)))
    pairs = []
    for i, a in enumerate(keys):
        for b in keys[i + 1:]:
            fa, fb = U[a]["f0"][0], U[b]["f0"][0]
            if fa and fb:
                pairs.append((dist(a, b), a, b, fa, fb))
    pairs.sort()
    # calibration: distance between two random halves of the same unit
    rng = np.random.default_rng(1)
    selfd = []
    for k, l in units.items():
        if len(l) < 20:
            continue
        idx = rng.permutation(len(l))
        A = np.array([F[l[j]["rel_path"]]["mfcc"] for j in idx[: len(l) // 2]])
        B = np.array([F[l[j]["rel_path"]]["mfcc"] for j in idx[len(l) // 2:]])
        sd = np.sqrt((A.std(0) ** 2 + B.std(0) ** 2) / 2) + 1e-6
        selfd.append(float(np.sqrt(np.mean(((A.mean(0) - B.mean(0)) / sd) ** 2))))
    thr = float(np.percentile(selfd, 90))

    # shared files between units (same recordings)
    shared = collections.defaultdict(set)
    for r in rows:
        if r["referenced"] == "no" or not r["also_events"]:
            continue
        us = {(VOICE_EVENT.match(e).group(1).upper(), ALIAS.get(VOICE_EVENT.match(e).group(2).lower(), VOICE_EVENT.match(e).group(2)))
              for e in [r["audio_event"]] + r["also_events"].split(";") if VOICE_EVENT.match(e)}
        if len(us) > 1:
            shared[tuple(sorted(us))].add(r["asset_name"])

    alias = {}                                   # unit voices that own no files: all their lines are another unit's recordings
    for k in ev_files:
        if k not in units:
            for us in shared:
                if k in us:
                    alias[k] = [x for x in us if x in units][0]
    allk = sorted(list(units) + list(alias))

    L = []
    w = L.append
    w("# Command & Conquer 3: Tiberium Wars - GDI / Nod unit voices\n")
    w("Source: `EnglishAudio.big` + patches (see README.md). %d lines (GDI %d, Nod %d) in %d unit voices. "
      "Everything below is **measured by script, not heard**: the descriptions are estimates and the radio/clean "
      "call is a spectral measurement (hiss level and band limit), not a listening verdict.\n" %
      (len(rows), sum(1 for r in rows if r["side"] == "GDI"), sum(1 for r in rows if r["side"] == "NOD"), len(units)))
    w("Reading the tables: *Voice* = the unit as the game names it (`<SIDE>_<Unit>_Voice<Event>`); *Speaker code* = "
      "the prefix of the audio file names (the game keeps one recording session per code); *Lines* = WAV files in "
      "`voice/<SIDE>_<Unit>/`; *Sex/pitch* = median F0 of the voiced frames (harmonic product spectrum; interquartile range in the detail table); *Processing* = how much radio-style "
      "noise and band limiting the line carries (hiss = energy 6.4-10 kHz relative to 0.45-2.4 kHz).\n")
    for side in ("GDI", "NOD"):
        w("\n## %s\n" % ("GDI" if side == "GDI" else "Nod"))
        w("| Voice | Speaker code | Lines | Seconds | Sex / pitch | Tone | Processing |")
        w("| --- | --- | ---: | ---: | --- | --- | --- |")
        for k in allk:
            if k[0] != side:
                continue
            if k in alias:
                n_al = len(set().union(*ev_files[k].values()))
                w("| %s | same recordings as %s | %d | - | as %s | as %s | as %s |" % (k[1], alias[k][1], n_al, alias[k][1], alias[k][1], alias[k][1]))
                continue
            u = U[k]
            w("| %s | %s | %d | %.0f | %s | %s | %s |" % (k[1], ", ".join("`%s`(%d)" % (s, n) for s, n in u["spk"].most_common()),
                                                          u["n"], u["dur"], sex(u["f0"][0]), tone(u), processing(u)))
    w("\n## Lines per event\n")
    w("Event names are the game's (`AudioEvent:<SIDE>_<Unit>_Voice<Event>`). A count in brackets is an event "
      "that uses recordings which another unit's events also use (listed under *Shared recordings*).\n")
    for side in ("GDI", "NOD"):
        w("\n### %s\n" % ("GDI" if side == "GDI" else "Nod"))
        for k in allk:
            if k[0] != side:
                continue
            ev = ev_files.get(k, {})
            parts = ["%s %d" % (e or "(base)", len(fs)) for e, fs in sorted(ev.items())]
            if orphan.get(k):
                parts.append("unreferenced: " + ", ".join("%s %d" % (e, n) for e, n in sorted(orphan[k].items())))
            w("- **%s**: %s" % (k[1], "; ".join(parts)))
    w("\n## Shared recordings\n")
    if shared:
        for us, fs in sorted(shared.items()):
            w("- %s share %d recordings (the game's events for both reference the same files; the WAV sits in the "
              "folder of the first unit)." % (" and ".join("%s %s" % u for u in us), len(fs)))
    w("\n## Does one actor voice several units?\n")
    w("Two measures only: the mean MFCC vector of each unit (timbre; scaled by the unit's own spread) and the "
      "median pitch. Radio processing differs between units and changes both, and the timbre distance between "
      "different units is barely larger than the distance between two halves of one unit, so this is a hint at best "
      "and cannot prove or exclude a shared actor. Pitch does separate the voices into classes: low male (~95-145 Hz), "
      "mid male (~150-190 Hz), a middle band (~210-245 Hz) and a high band (~280-325 Hz, almost certainly female). "
      "Reference: two random halves of the same unit differ by %.2f at the 90th percentile (units with 20+ lines); "
      "a pair is listed as a candidate when it is within about 1.3 times that and the pitch differs by under 12%%.\n" % thr)
    w("| Closest pairs | Timbre distance | Pitch Hz | Verdict |")
    w("| --- | ---: | --- | --- |")
    n = 0
    for d, a, b, fa, fb in pairs:
        if n >= 25:
            break
        same = d <= thr * 1.3 and abs(fa - fb) / max(fa, fb) < 0.12
        w("| %s %s / %s %s | %.2f | %.0f / %.0f | %s |" % (a[0], a[1], b[0], b[1], d, fa, fb,
                                                           "candidate: same pitch class and timbre (unverified)" if same else "pitch or timbre differs"))
        n += 1
    w("\nThe only certain sharing is by data: see *Shared recordings* above.\n")
    w("\n## Example lines per unit\n")
    for k in sorted(units):
        l = [r for r in units[k] if r["words"].strip() and not r["asr_note"] and float(r["confidence"]) > 0.6 and r["event"] in ("Select", "Move", "Attack", "Create", "SelectBattle", "MoveAttack")]
        l.sort(key=lambda r: r["rel_path"])
        step = max(1, len(l) // 4)
        w("- **%s %s**: %s" % (k[0], k[1], " / ".join('"%s" (%s)' % (r["words"], r["event"]) for r in l[::step][:4])))
    open(os.path.join(ROOT, "CHARACTERS.md"), "w", encoding="utf-8").write("\n".join(L) + "\n")
    print("wrote CHARACTERS.md; self-split p90 = %.2f" % thr)
    for d, a, b, fa, fb in pairs[:12]:
        print("%.2f %s %s / %s %s  %.0f %.0f" % (d, a[0], a[1], b[0], b[1], fa, fb))


if __name__ == "__main__":
    main()

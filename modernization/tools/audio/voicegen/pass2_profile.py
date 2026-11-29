"""Pass 2: measure the pacing of the ORIGINAL announcer lines (what the generated lines should match).
Run: OmniVoice venv python -I pass2_profile.py   -> pass2_original_pacing.json
Per file: leading/trailing silence, speech span, words per second, internal gaps (with the punctuation that precedes them in the text), noise floor, roll-off."""
import csv, glob, json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from measure import lufs, db, rolloff, VOICES

HERE = os.path.dirname(os.path.abspath(__file__))

def frames(y, sr, w=0.005):
    n = int(w * sr); k = len(y) // n
    return 20 * np.log10(np.sqrt((y[:k * n].reshape(k, n) ** 2).mean(1)) + 1e-9), n / sr

def analyse(y, sr, thr_rel=-35):
    """speech = frames within thr_rel dB of the 95th percentile frame level."""
    e, w = frames(y, sr)
    ref = np.percentile(e, 95); act = e > ref + thr_rel
    idx = np.where(act)[0]
    if len(idx) == 0: return None
    a, b = idx[0], idx[-1]
    lead = a * w; trail = (len(e) - 1 - b) * w
    gaps = []; i = a
    while i <= b:
        if not act[i]:
            j = i
            while j <= b and not act[j]: j += 1
            gaps.append((round(i * w, 3), round((j - i) * w, 3))); i = j
        else: i += 1
    return dict(lead=lead, trail=trail, span=(b - a + 1) * w, gaps=gaps, floor=float(np.percentile(e, 5)), ref=float(ref))

def words(txt): return re.findall(r"[A-Za-z0-9']+", txt)

def main():
    rows = list(csv.DictReader(open(os.path.join(VOICES, "all_transcripts.csv"), encoding="utf-8-sig")))
    out = {}
    for v in ("EVA", "CABAL"):
        res = []
        for r in rows:
            if r["folder"] != v or "-I" not in r["id"]: continue
            fn = os.path.join(VOICES, v, r["file"])
            if not os.path.exists(fn): continue
            y, sr = sf.read(fn, dtype="float32"); y = y if y.ndim == 1 else y.mean(1)
            a = analyse(y, sr)
            if not a: continue
            nw = len(words(r["text"])); txt = r["text"]
            # a punctuation boundary count inside the text (period/comma/colon between words)
            inner = len(re.findall(r"[A-Za-z0-9][.,:;]\s+[A-Za-z0-9]", txt))
            res.append(dict(id=r["id"], text=txt, nwords=nw, inner_punct=inner, dur=len(y) / sr, sr=sr, lufs=lufs(y, sr), peak=db(np.abs(y).max()),
                            roll=rolloff(y, sr), **a))
        out[v] = res
    json.dump(out, open(os.path.join(HERE, "pass2_original_pacing.json"), "w"), indent=1, default=float)
    for v, res in out.items():
        q = lambda k, p: float(np.percentile([x[k] for x in res], p))
        wps = [x["nwords"] / x["span"] for x in res if x["span"] > 0.3]
        print(f"== {v}: {len(res)} lines")
        print(" lead sil  p10/50/90 %.3f %.3f %.3f" % (q("lead", 10), q("lead", 50), q("lead", 90)))
        print(" trail sil p10/50/90 %.3f %.3f %.3f" % (q("trail", 10), q("trail", 50), q("trail", 90)))
        print(" words/s  p10/50/90 %.2f %.2f %.2f" % tuple(np.percentile(wps, [10, 50, 90])))
        print(" noise floor (5th pct frame, dBFS) median %.1f" % np.median([x["floor"] for x in res]))
        print(" rolloff99 median %.0f" % np.median([x["roll"] for x in res]))
        g_p = [g[1] for x in res if x["inner_punct"] > 0 for g in x["gaps"] if g[1] >= 0.06]
        g_n = [g[1] for x in res if x["inner_punct"] == 0 for g in x["gaps"] if g[1] >= 0.06]
        print(" gaps >=60ms in lines WITH internal punctuation: n=%d median %.3f p10/p90 %.3f/%.3f" % (len(g_p), np.median(g_p), *np.percentile(g_p, [10, 90])))
        print(" gaps >=60ms in lines WITHOUT: n=%d median %.3f p90 %.3f" % (len(g_n), np.median(g_n) if g_n else 0, np.percentile(g_n, 90) if g_n else 0))
        # the main gap per punctuated line = the longest gap
        mg = [max(g[1] for g in x["gaps"]) for x in res if x["inner_punct"] > 0 and x["gaps"]]
        print(" longest gap per punctuated line: n=%d median %.3f p10/p90 %.3f/%.3f" % (len(mg), np.median(mg), *np.percentile(mg, [10, 90])))
if __name__ == "__main__": main()

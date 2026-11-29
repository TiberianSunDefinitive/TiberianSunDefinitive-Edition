"""Pass 2 report: measurements of the ORIGINAL announcer lines, the PASS-1 files and the PASS-2 files with the same code.
Run: OmniVoice venv python -I pass2_report.py  [--which orig,pass1,pass2]   -> Speech/_work/pass2/report_<set>.json and a printed table.
pass1 = files in Speech/_work/pass1/<VOICE>/ (moved there by pass2_build.py) or, before the build, the files in Speech/<VOICE>/ that pass 1 wrote."""
import argparse, csv, glob, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf, librosa
from common import WORK, SPEECH, VOICES
from pass2_metrics import pace, edge_info, words, lead_breath
from pass2_feat import ltas
from measure import lufs, db, rolloff
HERE = os.path.dirname(os.path.abspath(__file__))
P2 = os.path.join(WORK, "pass2")
deliv = json.load(open(os.path.join(HERE, "pass2_original_delivery.json")))

def mf(y, sr):
    y = librosa.resample(np.asarray(y, np.float32), orig_sr=sr, target_sr=16000)
    m = librosa.feature.mfcc(y=y, sr=16000, n_mfcc=14, n_fft=512, hop_length=160)[1:]
    e = librosa.feature.rms(y=y, frame_length=512, hop_length=160)[0]; act = e > e.max() * 0.1
    return m[:, act[:m.shape[1]]].mean(1) if act.any() else m.mean(1)

def rd(fn):
    y, sr = sf.read(fn, dtype="float32"); return (y if y.ndim == 1 else y.mean(1)), sr

def items(which, voice):
    if which == "orig":
        T = list(csv.DictReader(open(os.path.join(VOICES, "all_transcripts.csv"), encoding="utf-8-sig")))
        return [(r["id"], r["text"], os.path.join(VOICES, voice, r["file"])) for r in T if r["folder"] == voice and "-I" in r["id"]]
    rows = list(csv.DictReader(open(os.path.join(SPEECH, "lines.csv"), encoding="utf-8")))
    p1 = os.path.join(WORK, "pass1", voice)
    out = []
    for r in rows:
        if r["voice"] != voice or r["source_tool"].startswith("SYNTHETIC: OmniVoice Studio") or r.get("pass", "") == "user": continue
        if which == "pass1":
            fn = os.path.join(p1, r["id"] + ".wav")      # the first-pass file, moved here by pass2_build.py
            if not os.path.exists(fn): continue
        else:
            if r.get("pass", "") != "2": continue
            fn = os.path.join(SPEECH, voice, r["id"] + ".wav")
        out.append((r["id"], r["text"], fn))
    return out

def measure(which, voice):
    ref = np.array(deliv["EVA_I" if voice == "EVA" else "CABAL_I"]["ltas"]); R = []
    Mi = None
    for vid, text, fn in items(which, voice):
        if not os.path.exists(fn): continue
        y, sr = rd(fn); m = pace(y, sr, text); ed = edge_info(y, sr); bd, bc = lead_breath(y, sr)
        if m is None: continue
        l = ltas(y, sr); k = slice(3, 19)
        R.append(dict(id=vid, nwords=m["nwords"], dur=len(y) / sr, wps=m["wps"], lead=ed["strict_on"], tail_after=ed["tail_after"], lead_noise=ed["lead_noise"], breath=bool(bd > 0.03 and bc < 3000), gap_max=m["gap_max"], gap_total=m["gap_total"], ngaps=m["ngaps"],
                      roll=rolloff(y, sr), lufs=lufs(y, sr), peak=db(np.abs(y).max()), ltasdist=float(np.sqrt(np.mean((l[k] - l[k].mean() - (ref[k] - ref[k].mean())) ** 2))), mfcc=mf(y, sr)))
    return R

def summarize(R):
    s = lambda k, sel=None: float(np.median([x[k] for x in R if (sel is None or sel(x))])) if any(sel is None or sel(x) for x in R) else float("nan")
    two6 = lambda x: 2 <= x["nwords"] <= 6
    return dict(n=len(R), dur_med=s("dur"), wps_med=s("wps", two6), lead_med=s("lead"), tail_after_med=s("tail_after"), lead_breath_pct=100 * float(np.mean([x["breath"] for x in R])),
                tail_lt50ms_pct=100 * float(np.mean([x["tail_after"] < 0.05 for x in R])), gap_max_med=s("gap_max", two6), ngaps_med=s("ngaps", two6),
                with_gap_ge_0p15_pct=100 * float(np.mean([x["gap_max"] >= 0.15 for x in R if two6(x)])), roll_med=s("roll"), lufs_med=s("lufs"), peak_med=s("peak"), ltasdist_med=s("ltasdist"))

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--which", default="orig,pass1,pass2"); a = ap.parse_args()
    for w in a.which.split(","):
        out = {}
        for v in ("EVA", "CABAL"):
            R = measure(w, v)
            if not R: continue
            out[v] = summarize(R)
            if w == "orig": out[v]["_mfcc_mean"] = np.mean([x["mfcc"] for x in R], 0).tolist()
        json.dump(out, open(os.path.join(P2, f"report_{w}.json"), "w"), indent=1)
        print("==", w)
        for v, d in out.items(): print(v, {k: (round(x, 3) if isinstance(x, float) else x) for k, x in d.items() if not k.startswith("_")})
if __name__ == "__main__": main()

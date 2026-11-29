"""CABAL grid: per variant also mean-MFCC distance to the original announcer lines (I), to the calm campaign lines (N) and to the hostile Firestorm lines (99-N)."""
import sys, os, json, csv, collections
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np, soundfile as sf, librosa
from pass2_dsp import clean24
from pass2_feat import ltas
from pass2_metrics import edge_info
from measure import rolloff, VOICES
d = sys.argv[1]
def mf(y, sr):
    y = librosa.resample(np.asarray(y, np.float32), orig_sr=sr, target_sr=16000)
    m = librosa.feature.mfcc(y=y, sr=16000, n_mfcc=14, n_fft=512, hop_length=160)[1:]
    e = librosa.feature.rms(y=y, frame_length=512, hop_length=160)[0]; act = e > e.max() * 0.1
    return m[:, act[:m.shape[1]]].mean(1) if act.any() else m.mean(1)
rows = list(csv.DictReader(open(os.path.join(VOICES, "all_transcripts.csv"), encoding="utf-8-sig")))
G = {"I": [r for r in rows if r["folder"] == "CABAL" and "-I" in r["id"]], "N": [r for r in rows if r["folder"] == "CABAL" and r["id"].startswith("01-N") and float(r["duration_s"]) < 4],
     "H": [r for r in rows if r["folder"] == "CABAL" and r["id"].startswith("99-N")]}
M = {}
for g, rs in G.items():
    v = []
    for r in rs:
        y, sr = sf.read(os.path.join(VOICES, "CABAL", r["file"]), dtype="float32"); y = y if y.ndim == 1 else y.mean(1); v.append(mf(y, sr))
    M[g] = np.mean(v, 0); print(g, len(rs), flush=True)
orig = json.load(open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "pass2_original_delivery.json"))); ol = np.array(orig["CABAL_I"]["ltas"])
R = json.load(open(os.path.join(d, "exp3_CABAL"+os.environ.get("EXP_SUFFIX","")+".json"))); V = collections.OrderedDict()
for r in R: V.setdefault(r["variant"], []).append(r)
print("variant       ok    wps  gapmax trunc  ltasdist rolloff  dI   dN   dH   (dH-dI)")
for v, L in V.items():
    dI = []; dN = []; dH = []; ld = []; ro = []; tr = 0
    for r in L:
        y, sr = sf.read(os.path.join(d, r["file"]), dtype="float32"); z, info = clean24(y, sr, r["base"]); tr += info["truncated"]
        m = mf(z, sr); dI.append(np.linalg.norm(m - M["I"])); dN.append(np.linalg.norm(m - M["N"])); dH.append(np.linalg.norm(m - M["H"]))
        l = ltas(z, sr); k = slice(3, 19); ld.append(np.sqrt(np.mean((l[k] - l[k].mean() - (ol[k] - ol[k].mean())) ** 2))); ro.append(rolloff(z.astype(np.float32), sr))
    print(f"{v:13} {sum(x['ok'] for x in L):2}/{len(L)} {np.mean([x['wps'] for x in L]):5.2f} {np.mean([x['gap_max'] for x in L]):6.2f} {tr:4d} {np.mean(ld):8.2f} {np.mean(ro):7.0f} {np.mean(dI):5.1f} {np.mean(dN):5.1f} {np.mean(dH):5.1f} {np.mean(dH)-np.mean(dI):6.1f}")

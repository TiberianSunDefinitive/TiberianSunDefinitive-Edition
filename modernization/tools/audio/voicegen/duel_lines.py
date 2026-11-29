"""Menu duel taunts: generates the EVA and CABAL lines of duel_lines.csv with the pass 2 recipe (inference only, the user's fine-tuned checkpoints,
the pass 2 reference clips and finishing chain) and writes Speech/Duel/<VOICE>/<num>.wav (mono 16-bit 22050 Hz) plus Speech/Duel/lines.csv.
Run with the OmniVoice venv:  C:\\Westwood\\SUN\\Reference\\OmniVoice\\.venv\\Scripts\\python.exe -I duel_lines.py [--voice EVA] [--nums 01,02] [--takes 8]
A take is kept when faster-whisper hears exactly the text, the take is not cut off and holds no silence over 0.5 s; otherwise the closest take is
written and marked "unverified". Close OmniVoice Studio first if it is loaded (it holds the GPU)."""
import argparse, csv, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from common import SPEECH, WORK
import pass2_asr as A
from pass2_gen import Engine
from pass2_dsp import clean24, finish2
from dsp import longest_silence, clip_fraction

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(SPEECH, "Duel")
prof = json.load(open(os.path.join(HERE, "original_profile.json")))
TARGET = {"EVA": dict(lufs=prof["EVA"]["lufs"][1], ceil=-4.5), "CABAL": dict(lufs=prof["CABAL"]["lufs"][1], ceil=-0.5)}

def tone(voice):
    c = json.load(open(os.path.join(WORK, "pass2", f"eq_{voice}.json")))
    return (np.array(c["f"]), np.array(c["db"])), c["lp_hz"]

def score(y24, text):
    z, info = clean24(y24, 24000, text)
    asr = A.transcribe(z, 24000)
    s = dict(asr=asr, ok=bool(A.match(text, asr)), truncated=info["truncated"], silence=float(longest_silence(z.astype(np.float64), 24000, thr_db=-45)),
             clip=float(clip_fraction(z)), dur=len(z) / 24000)
    s["good"] = s["ok"] and not s["truncated"] and s["silence"] <= 0.5 and s["clip"] == 0
    return s

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--voice", default=""); ap.add_argument("--nums", default=""); ap.add_argument("--takes", type=int, default=8)
    a = ap.parse_args()
    rows = list(csv.DictReader(open(os.path.join(HERE, "duel_lines.csv"), encoding="utf-8")))
    S = json.load(open(os.path.join(HERE, "pass2_settings.json")))
    report_path = os.path.join(OUT, "lines.csv"); done = {}
    if os.path.exists(report_path):
        for r in csv.DictReader(open(report_path, encoding="utf-8")): done[(r["voice"], r["num"])] = r
    for voice in ("EVA", "CABAL"):
        if a.voice and voice != a.voice: continue
        mine = [r for r in rows if r["voice"] == voice and (not a.nums or r["num"] in a.nums.split(","))]
        if not mine: continue
        os.makedirs(os.path.join(OUT, voice), exist_ok=True)
        E = Engine(voice, ref=S[voice]["ref"]); eq, lp = tone(voice); P = S[voice]
        for r in mine:
            best = None
            for t in range(a.takes):
                speed = (1.0, 1.05)[t % 2]; seed = 5100 + 37 * int(r["num"]) + 101 * t
                y = E.gen(r["text"], seed=seed, speed=speed, steps=P["steps"], guidance=P["guidance"], t_shift=P.get("t_shift", 0.1), pos_temp=P["pos_temp"],
                          class_temp=P.get("class_temp", 0.0), denoise=P.get("denoise"))
                s = score(y, r["text"]); s.update(seed=seed, speed=speed)
                key = (not s["good"], not s["ok"], s["truncated"], s["silence"])
                if best is None or key < best[0]: best = (key, y, s)
                if s["good"]: break
            _, y, s = best
            out, _ = finish2(y, voice, TARGET[voice], eq, None, lp, r["text"])
            path = os.path.join(OUT, voice, r["num"] + ".wav"); sf.write(path, out, 22050, subtype="PCM_16")
            done[(voice, r["num"])] = dict(voice=voice, num=r["num"], text=r["text"], status="generated" if s["good"] else "unverified", heard=s["asr"],
                                          seconds=round(len(out) / 22050, 2), seed=s["seed"], speed=s["speed"], ref=P["ref"], tool="OmniVoice pass2 recipe (duel_lines.py)")
            print(f"{voice} {r['num']} {done[(voice, r['num'])]['status']}: '{s['asr']}' {len(out) / 22050:.2f}s", flush=True)
            with open(report_path, "w", newline="", encoding="utf-8") as f:
                w = csv.DictWriter(f, fieldnames=list(next(iter(done.values())).keys())); w.writeheader()
                for k in sorted(done): w.writerow(done[k])
        del E
        import torch; torch.cuda.empty_cache()

if __name__ == "__main__": main()

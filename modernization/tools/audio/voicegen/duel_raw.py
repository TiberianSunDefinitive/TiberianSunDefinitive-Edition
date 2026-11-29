"""Menu duel taunts at RAW quality (owner, 2026-11-27: "Rerender the pong ones at raw"). The 30 lines of duel_lines.csv are generated again with the
same checkpoints and reference clips as the other raw lines (EVA exp/eva_full_v2 checkpoint 200, clip ann, delivered at -20.9 LUFS as eva_raw.py;
CABAL exp/cabal_full_v3 checkpoint 75, clip ann2, delivered at -13.6 LUFS as cc_raw.py): trim at both ends, soxr VHQ resample to 22050 Hz, one gain,
no EQ, comb, drive, compressor or limiter (cc_raw.deliver). Inference only, offline, nothing is played. A take is kept when Whisper small.en hears the
text exactly (padded and unpadded; CABAL's own name tolerated), it is not cut off, holds no silence over 0.5 s and is at most 2.85 s.
Before writing, each installed Duel file is copied to <name>.pre-1205.bak (once). Run with the OmniVoice venv and -I:
  python duel_raw.py [--voice EVA] [--nums 01,02] [--dry]
Writes Speech/Duel/<VOICE>/<NN>.wav, refreshes Speech/Duel/lines.csv (pass = raw_duel) and modernization/audio_library/duel_raw/report.json."""
import argparse, csv, importlib.util, json, os, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("fsmap_voice", os.path.join(HERE, "..", "..", "fsmaps", "fsmap_voice.py"))
F = importlib.util.module_from_spec(spec); spec.loader.exec_module(F)
import numpy as np, soundfile as sf
import cc_raw, pass2_asr
from dsp import longest_silence

SUN = F.SUN; DUEL = os.path.join(SUN, "Speech", "Duel"); OUT = os.path.join(SUN, "modernization", "audio_library", "duel_raw")
SEEDS = (11, 23, 37, 53, 71, 89, 101, 113, 127, 139); MAXS = 2.85

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--voice", default=""); ap.add_argument("--nums", default=""); ap.add_argument("--dry", action="store_true")
    a = ap.parse_args()
    rows = list(csv.DictReader(open(os.path.join(HERE, "duel_lines.csv"), encoding="utf-8")))
    cur = os.path.join(DUEL, "lines.csv"); old = {(r["voice"], r["num"]): r for r in csv.DictReader(open(cur, encoding="utf-8"))}
    if a.dry: print(len(rows), "lines"); return
    os.makedirs(OUT, exist_ok=True); report = {}
    for voice in ("EVA", "CABAL"):
        if a.voice and voice != a.voice: continue
        mine = [r for r in rows if r["voice"] == voice and (not a.nums or r["num"] in a.nums.split(","))]
        if not mine: continue
        S = json.load(open(os.path.join(HERE, "pass2_settings.json")))[voice]
        E, ref = F.make_engine(voice)
        for r in mine:
            text, num = r["text"], r["num"]; best = None; log = []
            for speed in F.SPEEDS:
                for seed in SEEDS:
                    raw = E.gen(text, seed=seed, speed=speed, steps=S["steps"], guidance=S["guidance"], t_shift=S["t_shift"], pos_temp=S["pos_temp"],
                                class_temp=S["class_temp"], denoise=S["denoise"], ref=ref)
                    y, info = F.deliver(raw, text, voice); y = np.clip(y, -1, 1)
                    y16 = np.round(y * 32767) / 32767
                    heard = pass2_asr.transcribe(y16.astype(np.float32), 22050); heard_u = pass2_asr.transcribe_unpadded(y16.astype(np.float32), 22050)
                    exact = F.same_words(heard, text); exact_u = F.same_words(heard_u, text)
                    sil = float(longest_silence(y, 22050)); sec = len(y) / 22050
                    ok = exact and not info["truncated"] and sil <= 0.5 and sec <= MAXS
                    log.append(dict(seed=seed, speed=speed, heard=heard, heard_unpadded=heard_u, exact=exact, exact_unpadded=exact_u, truncated=bool(info["truncated"]),
                                    silence=round(sil, 2), seconds=round(sec, 2), ok=ok))
                    cand = (not ok, not exact_u, seed)
                    if best is None or cand < best[0]: best = (cand, y, dict(seed=seed, speed=speed, heard=heard, ok=ok, info=info, sec=sec))
                    if ok and exact_u: break
                else:
                    continue
                break
            _, y, m = best
            dest = os.path.join(DUEL, voice, num + ".wav"); bak = dest + ".pre-1205.bak"
            if not os.path.isfile(bak): shutil.copy2(dest, bak)
            sf.write(dest, y.astype(np.float32), 22050, subtype="PCM_16")
            report[f"{voice}_{num}"] = dict(text=text, chosen=dict(seed=m["seed"], speed=m["speed"], heard=m["heard"], ok=m["ok"], seconds=round(m["sec"], 2),
                                          gain_db=m["info"]["gain_db"], lufs=m["info"]["lufs"], peak_db=m["info"]["peak_db"]), takes=log)
            old[(voice, num)] = dict(voice=voice, num=num, text=text, status="generated" if m["ok"] else "unverified", heard=m["heard"], seconds=round(m["sec"], 2),
                                     seed=m["seed"], speed=m["speed"], ref=ref, tool="OmniVoice raw delivery (duel_raw.py, as eva_raw.py / cc_raw.py)")
            print(voice, num, "ok" if m["ok"] else "UNVERIFIED", repr(m["heard"]), round(m["sec"], 2), flush=True)
            with open(cur, "w", newline="", encoding="utf-8") as f:
                w = csv.DictWriter(f, fieldnames=list(next(iter(old.values())).keys())); w.writeheader()
                for k in sorted(old): w.writerow(old[k])
            json.dump(report, open(os.path.join(OUT, "report.json"), "w"), indent=1)
        del E
        import torch, gc; gc.collect(); torch.cuda.empty_cache()

if __name__ == "__main__": main()

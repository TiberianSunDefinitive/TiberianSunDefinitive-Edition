"""defeatline-3606: "<rank in full> <name> was defeated." for the twelve default computer commanders and "Computer was defeated."
in CABAL's and EVA's voice, delivered RAW exactly like the generated lines installed in the game.

CABAL: the cabal-2228 route (installed raw CABAL lines, cabal_cutscenes/cc_raw.py): OmniVoice exp/cabal_full_v3 checkpoint-75, reference
  clip ann2 (00-I022 00-I134 00-I082 00-I068, rebuilt by pass2_gen.build_ref), pass 2's CABAL settings (64 steps, guidance 2.0, t_shift 0.1,
  position temperature 5.0, class temperature 0.0, denoise off), speed 1.0, seeds 11 23 37 = takes 1 2 3. cc_raw.deliver() toward -13.6 LUFS.
EVA: the installed raw EVA lines' model (eva_raw/eva_raw.py, t22_voice.py): exp/eva_full_v2 checkpoint-200, reference clip ann
  (00-I022 00-I134 00-I082 00-I090 00-I068 00-I150 00-I154), pass 2's EVA settings (as CABAL but denoise on), speed 1.0, seeds 11 23 37.
  cc_raw.deliver() toward -20.9 LUFS. Both: trim, soxr VHQ 24000 -> 22050 Hz, one gain, peak at or below -0.5 dBFS, mono 16-bit PCM.
  No EQ, comb, compressor, limiter or radio treatment.
Checks per take (cabal-2228's): heard exactly by Whisper small.en with silence padded (a name spelled differently but sounding the same is
  accepted only when listed in SPELLINGS below, and marked), at most 2.85 s and 126,000 bytes, speech at least 15 ms into the model output
  (start whole), model output not ending while the last word sounds (end whole), no silence over 0.5 s inside, loudness and peak within the
  range of that voice's installed generated lines. Choice among passing takes: cc_raw.choose (heard exactly without padding too, then the
  spectrum distance to the original in-game recordings of the voice, ties to seed 11 or 23). The chosen file is transcribed again after it is
  written. Only when no take of a line passes are more takes made (seeds 53 71 89, then speed 1.05), and the sheet says so.

Nothing is played. Run with the OmniVoice venv and -I (offline):
  F:/SUN-DEV/work/Reference/OmniVoice/.venv/Scripts/python.exe -I defeat_lines.py gen|score|pick|page|all [--voice CABAL|EVA]
Writes: raw model takes and scores under <WORK>/_scratch/defeatline-3606/, delivered takes, chosen files, sheet and page under
<DIST>/_build/wave-3600/defeatline-3606/.
"""
import os as _os, sys as _sys
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_sys.path.append(_os.path.normpath(_os.path.join(_HERE, "..", "..")))      # modernization/tools (sunpaths)
from sunpaths import DEV, WORK, DIST
import argparse, base64, csv, glob, html, json, os, re, sys, time
os.environ["HF_HOME"] = os.path.join(WORK, "Reference", "voice_models"); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"; os.environ["HF_HUB_OFFLINE"] = "1"
os.environ["TRANSFORMERS_OFFLINE"] = "1"; os.environ["HF_DATASETS_OFFLINE"] = "1"
OMNI = os.path.join(WORK, "Reference", "OmniVoice")
sys.path.insert(0, OMNI)                                                       # the venv's editable .pth still names the old C: folder
TOOLS = os.path.join(DEV, "modernization", "tools", "audio")
sys.path.insert(0, os.path.join(TOOLS, "voicegen")); sys.path.insert(0, os.path.join(TOOLS, "cabal_cutscenes"))
import numpy as np, soundfile as sf
import cc_raw

SCR = os.path.join(WORK, "_scratch", "defeatline-3606")
OUT = os.path.join(DIST, "_build", "wave-3600", "defeatline-3606")
GAMESRC = os.path.join(DEV, "game-src", "EXPAND98", "Speech")
VOICES = os.path.join(WORK, "Reference", "Voices")
COMPARE = os.path.join(DEV, "modernization", "audio_library", "cabal_cutscenes", "compare.json")
SR = cc_raw.SR; HARD = cc_raw.HARD; BUFFER = cc_raw.BUFFER; CEIL_DB = cc_raw.CEIL_DB
TARGET = {"CABAL": -13.6, "EVA": -20.9}
CKPT = {"CABAL": os.path.join(OMNI, "exp", "cabal_full_v3", "checkpoint-75"), "EVA": os.path.join(OMNI, "exp", "eva_full_v2", "checkpoint-200")}
REF = {"CABAL": "ann2", "EVA": "ann"}
SEEDS = (11, 23, 37); MORE_SEEDS = (53, 71, 89)

# stem, side (0 GDI, 1 Nod, -1 none), commander index (aiprofile.h Default_Commander_Name), name as the engine writes it, spoken text
LINES = [
    ("VOX_DEFEATED_GDI_TRAYNOR",   0, 0, "Col. Traynor",     "Colonel Traynor was defeated."),
    ("VOX_DEFEATED_GDI_MERCER",    0, 1, "Cdr. Mercer",      "Commander Mercer was defeated."),
    ("VOX_DEFEATED_GDI_NOVAK",     0, 2, "Maj. Novak",       "Major Novak was defeated."),
    ("VOX_DEFEATED_GDI_SUNDIATA",  0, 3, "Col. Sundiata",    "Colonel Sundiata was defeated."),
    ("VOX_DEFEATED_GDI_REYES",     0, 4, "Lt. Col. Reyes",   "Lieutenant Colonel Reyes was defeated."),
    ("VOX_DEFEATED_GDI_HALVORSEN", 0, 5, "Cdr. Halvorsen",   "Commander Halvorsen was defeated."),
    ("VOX_DEFEATED_NOD_MALACHI",   1, 0, "Brother Malachi",  "Brother Malachi was defeated."),
    ("VOX_DEFEATED_NOD_VESPER",    1, 1, "Sister Vesper",    "Sister Vesper was defeated."),
    ("VOX_DEFEATED_NOD_DRAKOV",    1, 2, "Brother Drakov",   "Brother Drakov was defeated."),
    ("VOX_DEFEATED_NOD_GIDEON",    1, 3, "Cdr. Gideon",      "Commander Gideon was defeated."),
    ("VOX_DEFEATED_NOD_KAEL",      1, 4, "Sub-Cdr. Kael",    "Sub-Commander Kael was defeated."),
    ("VOX_DEFEATED_NOD_MOROS",     1, 5, "Gen. Moros",       "General Moros was defeated."),
    ("VOX_COMPUTER_WAS_DEFEATED", -1, -1, "",                "Computer was defeated."),
]
TEXT = {s: t for s, _, _, _, t in LINES}
# Round 2 (retitle): EVA's model mispronounced "Drakov" in 11 of 12 takes, so this line also gets more seeds and phonetic spellings of the name
# given to the model only: (spelling or "" for the name as written, speed, seeds). The checks still ask for the name as written.
EXTRA = {("EVA", "VOX_DEFEATED_NOD_DRAKOV"): [("", 1.0, (53, 71, 89)), ("Drakoff", 1.0, (11, 23, 37, 53, 71, 89)), ("Drahkoff", 1.0, (11, 23, 37, 53, 71, 89)),
                                              ("Drackoff", 1.0, (11, 23, 37, 53, 71, 89)), ("Drah-kov", 1.0, (11, 23, 37, 53, 71, 89)),
                                              ("Drah-coff", 1.0, (11, 23, 37, 53, 71, 89)), ("Drahk-off", 1.0, (11, 23, 37, 53, 71, 89))]}
NAME_OF = {"VOX_DEFEATED_NOD_DRAKOV": "Drakov"}
# Spellings of a name that the recogniser writes for the same sound. Filled after reading the transcripts; each one is listed on the sheet.
# Only spellings of the same sound: Trainor (not Treanor or Tranor), Halvorson (unstressed -sen/-son), Drakoff (-ov/-off; not Drokoff, Drogov,
# Druckhoff, Drogoth), Kale (the name's sound; not K.O.), and the recogniser's abbreviation "Lt. Col." of the spoken rank.
SPELLINGS = {"Traynor": ["Trainor"], "Halvorsen": ["Halvorson"], "Drakov": ["Drakoff"], "Kael": ["Kale"], "Lieutenant Colonel": ["Lt. Col."]}


def heard_ok(text, heard):
    """(exact, spelling): exact = cc_raw.norm equal; spelling = equal after replacing an accepted spelling of the name"""
    want = cc_raw.norm(text); got = cc_raw.norm(heard)
    if got == want: return True, ""
    for name, alts in SPELLINGS.items():
        if name.lower() in text.lower():
            for a in alts:
                if cc_raw.norm(re.sub(re.escape(a), name, heard, flags=re.I)) == want: return True, a
    return False, ""


def take_dir(voice): return os.path.join(SCR, "raw", voice)
def raw_name(stem, seed, speed, spell=""): return f"{stem}__s{seed}__x{speed:g}" + (f"__g{spell}" if spell else "")


def deliver(raw24, text, voice):
    old = cc_raw.TARGET_LUFS; cc_raw.TARGET_LUFS = TARGET[voice]
    try: return cc_raw.deliver(raw24, text)
    finally: cc_raw.TARGET_LUFS = old


ONLY = ()                                                                      # --stem: pick and more work on these stems alone
# ---------------------------------------------------------------- generate
_E = {}
def engine(voice):
    if voice not in _E:
        import pass2_gen
        pass2_gen.REF_DIR = os.path.join(SCR, "refs")                    # never C:/Westwood/SUN/Speech/_work
        from pass2_gen import Engine
        E = Engine(voice, ref="super", checkpoint=CKPT[voice]); E.set_ref(REF[voice]); _E[voice] = E
    return _E[voice]


def gen_one(voice, stem, seed, speed, spell=""):
    fn = os.path.join(take_dir(voice), raw_name(stem, seed, speed, spell) + ".wav")
    if os.path.isfile(fn): return fn
    S = json.load(open(os.path.join(TOOLS, "voicegen", "pass2_settings.json")))[voice]
    E = engine(voice); os.makedirs(take_dir(voice), exist_ok=True)
    y = E.gen(TEXT[stem].replace(NAME_OF[stem], spell) if spell else TEXT[stem], seed=seed, speed=speed, steps=S["steps"], guidance=S["guidance"], t_shift=S["t_shift"], pos_temp=S["pos_temp"],
              class_temp=S["class_temp"], denoise=S["denoise"], ref=REF[voice])
    sf.write(fn, y, 24000, subtype="FLOAT"); return fn


def gen(voices):
    t0 = time.time()
    for v in voices:
        for stem, *_ in LINES:
            for seed in SEEDS: gen_one(v, stem, seed, 1.0)
            for spell, speed, seeds in EXTRA.get((v, stem), []):
                for seed in seeds: gen_one(v, stem, seed, speed, spell)
            print(v, stem, f"{time.time() - t0:.0f} s", flush=True)


# ---------------------------------------------------------------- installed range
def installed_range(voice):
    p = os.path.join(SCR, f"installed_{voice}.json")
    if os.path.isfile(p): return json.load(open(p))
    from measure import lufs
    rows = [r for r in csv.DictReader(open(os.path.join(GAMESRC, "lines.csv"), encoding="utf-8")) if r["voice"] == voice and r["pass"] != "user"]
    L, P, D = [], [], []
    for r in rows:
        f = os.path.join(GAMESRC, voice, r["id"] + ".wav")
        if not os.path.isfile(f): continue
        y, sr = sf.read(f, dtype="float64"); y = y if y.ndim == 1 else y.mean(1)
        L.append(float(lufs(y, sr))); P.append(float(20 * np.log10(np.abs(y).max() + 1e-12))); D.append(len(y) / sr)
    q = lambda a, x: round(float(np.percentile(a, x)), 2)
    d = dict(files=len(L), lufs=[q(L, 0), q(L, 100)], lufs_median=q(L, 50), lufs_80=[q(L, 10), q(L, 90)], peak=[q(P, 0), q(P, 100)], peak_median=q(P, 50),
             peak_80=[q(P, 10), q(P, 90)], seconds=[q(D, 0), q(D, 100)], seconds_median=q(D, 50))
    os.makedirs(SCR, exist_ok=True); json.dump(d, open(p, "w"), indent=1); return d


# ---------------------------------------------------------------- score
def score_file(voice, raw_fn, stem):
    import pass2_asr
    from pass2_feat import ltas, THIRD_OCT
    from pass2_metrics import edge_info
    from dsp import longest_silence
    game = np.array([s for s in json.load(open(COMPARE))["sets"] if s["set"] == "game_" + voice][0]["ltas"]); band = (THIRD_OCT >= 125) & (THIRD_OCT <= 6300)
    text = TEXT[stem]; raw, sr = sf.read(raw_fn, dtype="float32"); assert sr == 24000
    y, info = deliver(raw, text, voice); q = np.round(np.clip(y, -1, 1) * 32767) / 32767; yf = q.astype(np.float32)
    e = edge_info(yf, SR); heard = pass2_asr.transcribe(yf, SR); heard_u = pass2_asr.transcribe_unpadded(yf, SR); lt = ltas(yf, SR)
    seed, speed, spell = re.search(r"__s(\d+)__x([\d.]+)(?:__g(.+))?$", os.path.basename(raw_fn)[:-4]).groups()
    return dict(voice=voice, stem=stem, seed=int(seed), speed=float(speed), spell=spell or "", raw=os.path.basename(raw_fn), seconds=round(len(y) / SR, 3), bytes=44 + 2 * len(y),
                heard=heard, heard_unpadded=heard_u, raw_seconds=round(len(raw) / 24000, 3), onset=round(info["onset"], 3), raw_tail=round(info["raw_tail"], 3),
                truncated=bool(info["truncated"]), tail_after=round(e["tail_after"], 3), silence=round(float(longest_silence(yf, SR)), 2),
                spectrum_db=round(float(np.sqrt(np.mean((lt[band] - game[band]) ** 2))), 2), gain_db=info["gain_db"], lufs=info["lufs"], peak_db=info["peak_db"],
                lufs_short=info["lufs_short"], model_lufs=info["model_lufs"])


def score(voices):
    for v in voices:
        for fn in sorted(glob.glob(os.path.join(take_dir(v), "*.wav"))):
            js = fn[:-4] + ".json"
            if os.path.isfile(js): continue
            stem = os.path.basename(fn).split("__")[0]; d = score_file(v, fn, stem)
            json.dump(d, open(js, "w"), indent=0); print(v, stem, d["seed"], d["seconds"], repr(d["heard"]), flush=True)


def load(voice):
    T = {}
    for js in sorted(glob.glob(os.path.join(take_dir(voice), "*.json"))):
        t = json.load(open(js)); T.setdefault(t["stem"], []).append(t)
    for (stem, ts) in T.items():
        order = [""] + [s for s, _, _ in EXTRA.get((voice, stem), []) if s]
        ts.sort(key=lambda t: (order.index(t.get("spell", "")), t["speed"], (SEEDS + MORE_SEEDS).index(t["seed"])))
    return T


def checks(t, rng):
    text = TEXT[t["stem"]]
    t["exact"], t["spelling"] = heard_ok(text, t["heard"]); t["exact_unpadded"], _ = heard_ok(text, t["heard_unpadded"])
    bad = []
    if not t["exact"]: bad.append(f'heard "{t["heard"].strip()}"')
    if t["bytes"] > BUFFER or t["seconds"] > HARD: bad.append(f'{t["seconds"]:.2f} s is over the engine limit of {HARD} s')
    if t["onset"] < 0.015: bad.append(f'speech starts {t["onset"] * 1000:.0f} ms into the model output (start may be clipped)')
    if t["truncated"]: bad.append("the model output ends while the last word is still sounding")
    if t["silence"] > 0.5: bad.append(f'{t["silence"]} s of silence inside the line')
    if not (rng["lufs"][0] - 0.05 <= t["lufs"] <= rng["lufs"][1] + 0.05): bad.append(f'{t["lufs"]} LUFS is outside the installed lines\' {rng["lufs"][0]} to {rng["lufs"][1]}')
    if not (rng["peak"][0] - 0.05 <= t["peak_db"] <= rng["peak"][1] + 0.05): bad.append(f'peak {t["peak_db"]} dBFS is outside the installed lines\' {rng["peak"][0]} to {rng["peak"][1]}')
    t["fails"] = bad; t["ok"] = not bad
    return t


# ---------------------------------------------------------------- pick (adds takes only for a line with no passing take)
def more(voices):
    for v in voices:
        rng = installed_range(v); T = load(v)
        for stem, *_ in LINES:
            if ONLY and stem not in ONLY: continue
            if any(checks(t, rng)["ok"] for t in T.get(stem, [])): continue
            print(v, stem, "no passing take: more takes", flush=True)
            for seed in MORE_SEEDS: gen_one(v, stem, seed, 1.0)
            score([v]); T = load(v)
            if any(checks(t, rng)["ok"] for t in T[stem]): continue
            for seed in SEEDS + MORE_SEEDS: gen_one(v, stem, seed, 1.05)
            score([v])


def write_delivered(voice, t, path):
    raw, _ = sf.read(os.path.join(take_dir(voice), t["raw"]), dtype="float32"); y, _ = deliver(raw, TEXT[t["stem"]], voice)
    os.makedirs(os.path.dirname(path), exist_ok=True); sf.write(path, np.clip(y, -1, 1), SR, subtype="PCM_16"); return path


def pick(voices):
    import pass2_asr
    man = {}
    p = os.path.join(OUT, "manifest.json")
    if os.path.isfile(p): man = json.load(open(p, encoding="utf-8"))
    for v in voices:
        rng = installed_range(v); T = load(v); man.setdefault(v, {})
        for stem, side, idx, name, text in LINES:
            if ONLY and stem not in ONLY: continue
            ts = [checks(t, rng) for t in T.get(stem, [])]
            for n, t in enumerate(ts, 1):
                t["take"] = n; t["file"] = f"takes/{v}/{stem}__take{n}.wav"; write_delivered(v, t, os.path.join(OUT, t["file"]))
            ok = [t for t in ts if t["ok"]]; chosen = None
            while ok:
                c, strict, tied = cc_raw.choose(ok)
                fn = write_delivered(v, c, os.path.join(OUT, "EXPAND98", "Speech", v, stem + ".wav"))
                y, sr = sf.read(fn, dtype="float32"); h = pass2_asr.transcribe(y, sr)
                if heard_ok(text, h)[0]: chosen = dict(take=c["take"], seed=c["seed"], speed=c["speed"], second_hearing=h, tied=tied, strict_take=strict["take"]); break
                c["fails"].append(f'a second transcription of the written file heard "{h.strip()}"'); c["ok"] = False; ok = [t for t in ok if t["ok"]]
            if chosen is None:
                f = os.path.join(OUT, "EXPAND98", "Speech", v, stem + ".wav")
                if os.path.isfile(f): os.remove(f)
            man[v][stem] = dict(stem=stem, side=side, index=idx, name=name, text=text, chosen=chosen, takes=ts)
            print(v, stem, "take", chosen and chosen["take"], [(t["take"], t["fails"]) for t in ts], flush=True)
    json.dump(man, open(p, "w", encoding="utf-8"), indent=1)
    cols = ["voice", "stem", "side", "index", "text", "take", "chosen", "file", "seed", "speed", "spell", "seconds", "lufs", "peak_db", "gain_db", "spectrum_db", "onset",
            "silence", "truncated", "heard", "heard_unpadded", "exact", "exact_unpadded", "spelling", "fails"]
    with open(os.path.join(OUT, "takes.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, cols, extrasaction="ignore"); w.writeheader()
        for v in ("CABAL", "EVA"):
            for stem, m in man.get(v, {}).items():
                for t in m["takes"]:
                    w.writerow(dict(t, side=m["side"], index=m["index"], text=m["text"], chosen=bool(m["chosen"] and m["chosen"]["take"] == t["take"]),
                                    fails="; ".join(t["fails"])))


# ---------------------------------------------------------------- page
CSS = cc_raw.CSS if hasattr(cc_raw, "CSS") else ""
def page():
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8")); esc = html.escape; clips = {}
    def btn(rel, label, on=False):
        clips.setdefault(rel, base64.b64encode(open(os.path.join(OUT, rel), "rb").read()).decode())
        return f'<button class="pl" data-f="{esc(rel)}">&#9654; {esc(label)}</button>'
    h = ['<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">'
         f'<title>Commander Defeat Lines</title><style>{CSS}\n.ch{{font-weight:600;color:var(--on)}}.bad{{color:#b23}}</style></head><body><main>',
         '<h1>Commander defeat lines: every take</h1>',
         '<p>Three raw takes of each line (EVA\'s Brother Drakov line has 42) in CABAL\'s and EVA\'s voice, from the models of the installed generated lines. "Chosen" is the take '
         'staged as the game file, picked by the checks in README.md (recogniser, length, whole start and end, loudness and peak in the installed '
         'lines\' range, then closeness to the original recordings). To use another take, copy its file over the staged one. Nobody has listened to them.</p>',
         '<div id=bar><audio id=P controls></audio><div id=now class=m>Press a Play button.</div></div>']
    for stem, side, idx, name, text in LINES:
        h.append(f'<h2>{esc(text)} <span class=id>{stem}' + (f' &middot; {"GDI" if side == 0 else "Nod"} commander {idx} ({esc(name)})' if side >= 0 else ' &middot; computer without a recording') + '</span></h2>')
        for v in ("CABAL", "EVA"):
            m = man.get(v, {}).get(stem)
            if not m: continue
            for t in m["takes"]:
                ch = m["chosen"] and m["chosen"]["take"] == t["take"]
                mark = (f'heard "{esc(t["heard"].strip())}"' + (f' (spelling of the name accepted: "{esc(t["spelling"])}")' if t["spelling"] else ""))
                extra = f', seed {t["seed"]}' + (f', speed {t["speed"]:g}' if t["speed"] != 1.0 else "") + (f', name given to the model as "{esc(t["spell"])}"' if t.get("spell") else "")
                fails = "" if t["ok"] else ' <span class=bad>fails: ' + esc("; ".join(t["fails"])) + '</span>'
                h.append(f'<div class=row>{btn(t["file"], f"{v} take {t["take"]}")}<span class=m>{"<span class=ch>chosen</span> " if ch else ""}'
                         f'{t["seconds"]:.2f} s, {t["lufs"]} LUFS, peak {t["peak_db"]} dBFS, spectrum distance {t["spectrum_db"]} dB{extra}, {mark}{fails}</span></div>')
    h.append('<h2>Neutral CABAL lines staged with this lane (take 3, the owner\'s pick)</h2>')
    for stem, text in (("VOX_PLAYER_WAS_DEFEATED", "Player was defeated."), ("VOX_PLAYER_HAS_RESIGNED", "Player has resigned.")):
        h.append(f'<div class=row>{btn(f"EXPAND98/Speech/CABAL/{stem}.wav", "CABAL " + text)}<span class=m>{stem}, take 3 of cabal-2228</span></div>')
    h.append('<h2>Stock lines these sit beside (original recordings)</h2>')
    for v in ("CABAL", "EVA"):
        for f in sorted(glob.glob(os.path.join(VOICES, v, "00-I268 *.wav"))):
            rel = f"stock/{v}/" + os.path.basename(f); os.makedirs(os.path.join(OUT, "stock", v), exist_ok=True)
            if not os.path.isfile(os.path.join(OUT, rel)):
                import shutil; shutil.copyfile(f, os.path.join(OUT, rel))
            h.append(f'<div class=row>{btn(rel, "Stock " + v + " 00-I268")}<span class=m>{esc(os.path.basename(f)[:-4])}</span></div>')
    h.append("</main><script>var CLIPS=" + json.dumps(clips) + ";\n" + cc_raw.JS + "</script></body></html>")
    t = "\n".join(h); open(os.path.join(OUT, "index.html"), "w", encoding="utf-8").write(t)
    print(len(clips), "clips", len(t) // 1024, "KB", os.path.join(OUT, "index.html"))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("stage"); ap.add_argument("--voice", default=""); ap.add_argument("--stem", default="", help="comma separated")
    a = ap.parse_args(); vs = [a.voice] if a.voice else ["CABAL", "EVA"]; ONLY = tuple(s for s in a.stem.split(",") if s)
    if a.stage == "gen": gen(vs)
    elif a.stage == "score": score(vs)
    elif a.stage == "more": more(vs)
    elif a.stage == "pick": pick(vs)
    elif a.stage == "page": page()
    elif a.stage == "range": [print(v, installed_range(v)) for v in vs]
    elif a.stage == "all": gen(vs); score(vs); more(vs); pick(vs); page()

"""t22: three new announcer lines in both voices, delivered RAW exactly like the generated lines already in the game.

Lines (ids and stems for the engine lane; see modernization/docs/_triage/done/t22-voice.md):
  VOX_RALLY_POINT_SET   "Rally point set."                            00-I715
  VOX_ION_STORM_ACTIVE  "Ion storm in progress. Aircraft grounded."  00-I716
  VOX_ION_STORM_CLEAR   "Ion storm has passed."                       00-I717
VOX_ION_STORM_APPROACHING is not made: it is the stock line 00-I176, recorded in both voices (SPEECH01.MIX and SPEECH02.MIX).

CABAL, the f22 route unchanged (cabal_cutscenes/cc_raw.py): exp/cabal_full_v3 checkpoint 75, reference clip ann2, pass 2's CABAL settings,
  seeds 11 23 37 53 71 89 at speed 1.0, then speed 1.1 and 1.2 as fallbacks (and checkpoints 150, 250 if still needed).
  cc_raw.deliver() (trim, soxr VHQ 24000 -> 22050 Hz, one gain toward -13.6 LUFS, peak never above -0.5 dBFS), cc_raw.checks() and
  cc_raw.choose() (heard exactly with silence padded, engine limit 2.85 s, speech at least 15 ms into the model output, not cut off,
  no silence over 0.5 s; best: also heard exactly unpadded, then spectrum distance to the 216 original CABAL files; ties to seed 11 or 23).
EVA, the h22 generation route (h22_voice/eva_h22.py) and the r22 delivery (eva_raw/eva_raw.py): exp/eva_full_v2 checkpoint 200, reference
  clip ann, pass 2's EVA settings, speeds 1.0 1.05 1.1, takes scored with pass2_run.score_take and ranked with pass2_run.rank, delivered with
  cc_raw.deliver() at -20.9 LUFS. Pick: in rank order, among takes pass 2 calls good, the first whose raw file passes eva_raw's checks and is
  heard exactly both ways; else the first heard exactly with padding. One more gate than eva_raw: speech at least 15 ms into the model output.
Both: the chosen file is written, read back and transcribed again; a take heard differently then is marked fragile and the next one is used.

Run with the OmniVoice venv and -I (HF_HUB_OFFLINE=1 is forced here; nothing is downloaded or sent). One GPU job at a time.
  gen-cabal [--ck 75] [--variant p|f|h] [--ids A,B] | score-cabal | gen-eva [--stop 3] [--ids A,B] | pick | install | verify | captions | page
Writes under modernization/audio_library/t22_voice (install: Speech/CABAL, Speech/EVA, Speech/lines.csv; captions: Captions/en/speech.csv;
page: modernization/audio_library/cabal_raw_v3/t22_new_lines.html). Existing files are never replaced: install stops if a target exists.
"""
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
import argparse, base64, csv, glob, hashlib, html, json, os, re, shutil, sys, time, wave
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"; os.environ["HF_HUB_OFFLINE"] = "1"
os.environ["TRANSFORMERS_OFFLINE"] = "1"; os.environ["HF_DATASETS_OFFLINE"] = "1"
import numpy as np, soundfile as sf
TOOLS = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\audio')
VG = os.path.join(TOOLS, "voicegen"); CC = os.path.join(TOOLS, "cabal_cutscenes")
sys.path.insert(0, VG); sys.path.insert(0, CC)
import cc_raw

SUN = r"C:\Westwood\SUN"; SPEECH = os.path.join(SUN, "Speech")
OUT = os.path.join(SUN, "modernization", "audio_library", "t22_voice")
PAGE = os.path.join(SUN, "modernization", "audio_library", "cabal_raw_v3", "t22_new_lines.html")
CAPTIONS = os.path.join(SUN, "Captions", "en", "speech.csv")
VOICES = os.path.join(SUN, "Reference", "Voices")
DAY = "2026-11-20"
LINES = [
    ("VOX_RALLY_POINT_SET", "Rally point set.", "00-I715"),
    ("VOX_ION_STORM_ACTIVE", "Ion storm in progress. Aircraft grounded.", "00-I716"),
    ("VOX_ION_STORM_CLEAR", "Ion storm has passed.", "00-I717"),
]
TEXT = {i: t for i, t, s in LINES}; STEM = {i: s for i, t, s in LINES}
TARGET = {"CABAL": cc_raw.TARGET_LUFS, "EVA": -20.9}
SR = cc_raw.SR; HARD = cc_raw.HARD; BUFFER = cc_raw.BUFFER; CEIL_DB = cc_raw.CEIL_DB
EVA_SEED0 = 51000


def takes_dir(voice): return os.path.join(OUT, "_takes", voice)
def md5(p): return hashlib.md5(open(p, "rb").read()).hexdigest()


def deliver(raw24, text, voice):
    """cc_raw.deliver() itself; only its loudness constant is set to the voice's figure (as eva_raw does for EVA)"""
    old = cc_raw.TARGET_LUFS; cc_raw.TARGET_LUFS = TARGET[voice]
    try:
        return cc_raw.deliver(raw24, text)
    finally:
        cc_raw.TARGET_LUFS = old


def rows():
    """pass 2 line rows (pause kind, text variants) for the three lines; engine limit only, as for every new line"""
    import pass2_lines
    out = []
    for vid, text, stem in LINES:
        r = dict(vox_id=vid, voice="EVA", text=text, max_seconds=HARD, pause_notes="", stem=stem); r.update(pass2_lines.parse_row(r)); out.append(r)
    return out


# ---------------------------------------------------------------- CABAL: generate (cc_raw.gen with this lane's lines)
def gen_cabal(ck, var, ids):
    from pass2_gen import Engine
    S = json.load(open(os.path.join(VG, "pass2_settings.json")))["CABAL"]
    E = Engine("CABAL", ref="super", checkpoint=os.path.join(cc_raw.EXP, f"checkpoint-{ck}"))
    a = json.load(open(os.path.join(SPEECH, "_work", "refs", "CABAL_ann2.json")))
    with E.torch.inference_mode():
        E.prompts["ann2"] = E.model.create_voice_clone_prompt(ref_audio=os.path.join(SPEECH, "_work", "refs", "CABAL_ann2.wav"), ref_text=a["text"], preprocess_prompt=True)
    os.makedirs(takes_dir("CABAL"), exist_ok=True); n = 0
    for vid, text, stem in LINES:
        if ids and vid not in ids: continue
        for seed in cc_raw.SEEDS:
            fn = os.path.join(takes_dir("CABAL"), cc_raw.take_name(vid, ck, seed, var) + ".wav")
            if os.path.isfile(fn): continue
            y = E.gen(text, seed=seed, speed=cc_raw.SPEED[var], steps=S["steps"], guidance=S["guidance"], t_shift=S["t_shift"], pos_temp=S["pos_temp"],
                      class_temp=S["class_temp"], denoise=S["denoise"], ref="ann2")
            sf.write(fn, y, 24000, subtype="FLOAT"); n += 1
        print(vid, flush=True)
    print("done", n, "CABAL takes", flush=True)


def pause_of(raw24, row):
    """the boundary gap pass 2 measures (pass2_run.score_take), reported for the two-sentence line; not a CABAL gate (f22 had none)"""
    from pass2_run import score_take
    s = score_take(np.asarray(raw24, np.float32), row, row["text"])
    return dict(gap=s["gap"], gap_err=s["gap_err"], pause_ok=bool(s["gap_err"] <= 0.03))


# ---------------------------------------------------------------- CABAL: score (cc_raw.score with this lane's lines)
def score_cabal():
    import pass2_asr
    from pass2_feat import ltas, THIRD_OCT
    from pass2_metrics import edge_info
    from dsp import longest_silence
    game = np.array([s for s in json.load(open(cc_raw.COMPARE))["sets"] if s["set"] == "game_CABAL"][0]["ltas"]); band = (THIRD_OCT >= 125) & (THIRD_OCT <= 6300)
    R = {r["vox_id"]: r for r in rows()}
    for fn in sorted(glob.glob(os.path.join(takes_dir("CABAL"), "*.wav"))):
        js = fn[:-4] + ".json"
        if os.path.isfile(js): continue
        lid, ck, seed, var = os.path.basename(fn)[:-4].split("__"); text = TEXT[lid]
        raw, sr = sf.read(fn, dtype="float32"); assert sr == 24000
        y, info = deliver(raw, text, "CABAL"); q = np.round(np.clip(y, -1, 1) * 32767) / 32767; yf = q.astype(np.float32)
        e = edge_info(yf, SR); heard = pass2_asr.transcribe(yf, SR); heard_u = pass2_asr.transcribe_unpadded(yf, SR)
        lt = ltas(yf, SR); want = cc_raw.norm(text)
        d = dict(id=lid, checkpoint=int(ck[2:]), seed=int(seed[1:]), variant=var, seconds=round(len(y) / SR, 3), bytes=44 + 2 * len(y),
                 heard=heard, heard_unpadded=heard_u, exact=cc_raw.norm(heard) == want, exact_unpadded=cc_raw.norm(heard_u) == want,
                 homophone=cc_raw.norm(heard) == want and pass2_asr.norm(heard) != pass2_asr.norm(text), edit=cc_raw.lev(cc_raw.norm(heard), want),
                 raw_seconds=round(len(raw) / 24000, 3), onset=round(info["onset"], 3), raw_tail=round(info["raw_tail"], 3), truncated=bool(info["truncated"]),
                 raw_end_level=round(info["raw_end_level"], 1), raw_peak=round(float(np.abs(raw).max()), 3), tail_after=round(e["tail_after"], 3),
                 silence=round(float(longest_silence(yf, SR)), 2), spectrum_db=round(float(np.sqrt(np.mean((lt[band] - game[band]) ** 2))), 2),
                 gain_db=info["gain_db"], lufs=info["lufs"], peak_db=info["peak_db"], lufs_short=info["lufs_short"], model_lufs=info["model_lufs"])
        if R[lid]["kind"] != "none": d.update(pause_of(raw, R[lid]))
        json.dump(d, open(js, "w"), indent=0); print(os.path.basename(fn), d["seconds"], d["exact"], heard, flush=True)


def load_cabal():
    T = {}
    for js in glob.glob(os.path.join(takes_dir("CABAL"), "*.json")):
        t = json.load(open(js)); t["file"] = os.path.basename(js)[:-5] + ".wav"; T.setdefault(t["id"], []).append(t)
    return T


# ---------------------------------------------------------------- EVA: generate and score (eva_h22.gen with this lane's lines)
def eva_scores_path(): return os.path.join(takes_dir("EVA"), "scores.json")


def gen_eva(stop=3, max_takes=24, ids=None):
    from pass2_gen import Engine
    from pass2_run import score_take, good
    S = json.load(open(os.path.join(VG, "pass2_settings.json")))["EVA"]
    os.makedirs(takes_dir("EVA"), exist_ok=True); SP = eva_scores_path()
    scores = json.load(open(SP)) if os.path.exists(SP) else {}
    E = Engine("EVA", ref=S["ref"]); t0 = time.time()
    for ri, r in enumerate(rows()):
        vid = r["vox_id"]
        if ids and vid not in ids: continue
        ngood = lambda: sum(1 for k, s in scores.items() if k.startswith(vid + "__") and good(s))
        made = sum(1 for k in scores if k.startswith(vid + "__"))
        for seed_i in range(8):
            for vi, tv in enumerate(r["variants"]):
                for speed in S["speeds"]:
                    if ngood() >= stop or made >= max_takes: break
                    seed = EVA_SEED0 + 131 * ri + 17 * seed_i; key = f"{vid}__v{vi}_s{speed}_{seed}"
                    if key in scores: continue
                    y = E.gen(tv, seed=seed, speed=speed, steps=S["steps"], guidance=S["guidance"], t_shift=S["t_shift"], pos_temp=S["pos_temp"],
                              class_temp=S["class_temp"], denoise=S["denoise"])
                    sf.write(os.path.join(takes_dir("EVA"), key + ".wav"), y, 24000, subtype="FLOAT"); made += 1
                    s = score_take(y, r, tv); s.update(speed=speed, seed=seed, variant=vi, ref=S["ref"], checkpoint=os.path.relpath(E.checkpoint, SUN)); scores[key] = s
        json.dump(scores, open(SP, "w"), indent=1)
        print(f"{vid}: {made} takes, {ngood()} good ({time.time() - t0:.0f} s)", flush=True)


def eva_one(vid, key, tools):
    """deliver one EVA take raw (to a scratch path) and measure it the way eva_raw.one does"""
    pass2_asr, edge_info, longest_silence, lufs = tools; text = TEXT[vid]
    raw, sr = sf.read(os.path.join(takes_dir("EVA"), key + ".wav"), dtype="float32"); assert sr == 24000
    y, info = deliver(raw, text, "EVA"); y = np.clip(y, -1, 1)
    fn = os.path.join(OUT, "_eva_tmp.wav"); sf.write(fn, y, SR, subtype="PCM_16"); q, _ = sf.read(fn, dtype="float32"); i = sf.info(fn)
    heard = pass2_asr.transcribe(q, SR); heard_u = pass2_asr.transcribe_unpadded(q, SR); want = cc_raw.norm(text); e = edge_info(q, SR)
    m = dict(id=vid, take=key, seconds=round(len(q) / SR, 3), bytes=os.path.getsize(fn), format_ok=(i.samplerate, i.channels, i.subtype, i.format) == (22050, 1, "PCM_16", "WAV"),
             lufs=round(float(lufs(q.astype(np.float64), SR)), 2), peak_db=round(float(20 * np.log10(np.abs(q).max() + 1e-12)), 2), gain_db=info["gain_db"],
             lufs_short=info["lufs_short"], model_peak_db=info["model_peak_db"], raw_full_scale=int((np.abs(raw) >= 0.99997).sum()),
             clipped_samples=int((np.abs(q) >= 0.99997).sum()), onset=round(info["onset"], 3), truncated=bool(info["truncated"]), tail_after=round(e["tail_after"], 3),
             silence=round(float(longest_silence(q, SR)), 2), heard=heard, heard_unpadded=heard_u, exact=cc_raw.norm(heard) == want,
             exact_unpadded=cc_raw.norm(heard_u) == want, homophone=cc_raw.norm(heard) == want and pass2_asr.norm(heard) != pass2_asr.norm(text))
    m["fails"] = [x for x in [
        None if m["format_ok"] else "format", None if m["bytes"] <= BUFFER and m["seconds"] <= HARD else f'{m["seconds"]} s / {m["bytes"]} bytes over the engine limit',
        None if m["clipped_samples"] == 0 and m["peak_db"] <= CEIL_DB + 0.05 else "clipped", None if m["exact"] else f'heard "{heard.strip()}"',
        None if m["silence"] <= 0.5 else f'{m["silence"]} s silence inside', "model output ends while the last word sounds" if m["truncated"] else None,
        None if m["onset"] >= 0.015 else f'speech starts {m["onset"] * 1000:.0f} ms into the model output (start may be clipped)'] if x]
    return m


# ---------------------------------------------------------------- pick (both voices)
def write_final(voice, vid, raw_path):
    raw, _ = sf.read(raw_path, dtype="float32"); y, _ = deliver(raw, TEXT[vid], voice)
    fn = os.path.join(OUT, voice, vid + ".wav"); os.makedirs(os.path.dirname(fn), exist_ok=True)
    sf.write(fn, np.clip(y, -1, 1), SR, subtype="PCM_16"); return fn


def second_hearing(fn, text):
    import pass2_asr
    y, sr = sf.read(fn, dtype="float32"); h = pass2_asr.transcribe(y, sr); return h, cc_raw.norm(h) == cc_raw.norm(text)


def pick():
    import pass2_asr
    from pass2_run import rank, good
    from pass2_metrics import edge_info
    from dsp import longest_silence
    from measure import lufs
    man = {"CABAL": {}, "EVA": {}}; fr = os.path.join(OUT, "fragile.json"); fragile = json.load(open(fr)) if os.path.isfile(fr) else {}
    # CABAL: cc_raw.pick's rule, per line
    T = load_cabal(); primary = lambda t: t["checkpoint"] == 75 and t["variant"] == "p"
    for vid, text, stem in LINES:
        line = dict(id=vid, text=text, limit=HARD); ts = T.get(vid, [])
        for t in ts:
            t["fails"] = cc_raw.checks(t, line)
            if t["file"] in fragile: t["fails"].append(f'a second transcription, of the written file, heard "{fragile[t["file"]].strip()}"')
            t["ok"] = not t["fails"]
        while True:
            p = [t for t in ts if primary(t)]; okp = [t for t in p if t["ok"]]; oka = [t for t in ts if t["ok"]]
            if okp: c, strict, tied = cc_raw.choose(okp); how = "first round"
            elif oka:
                order = lambda t: (t["checkpoint"], {"g": 0, "f": 1, "h": 2, "p": 3}[t["variant"]])
                first = min(order(t) for t in oka); c, strict, tied = cc_raw.choose([t for t in oka if order(t) == first]); how = "fallback"
            else:
                man["CABAL"][vid] = dict(id=vid, text=text, result="none", takes_scored=len(ts)); break
            fn = write_final("CABAL", vid, os.path.join(takes_dir("CABAL"), c["file"])); h, same = second_hearing(fn, text)
            if not same:
                fragile[c["file"]] = h; c["fails"].append(f'a second transcription heard "{h.strip()}"'); c["ok"] = False; continue
            alts = [t["file"] for t in cc_raw.rank([t for t in ts if t is not c and t["ok"]])[:2]]
            man["CABAL"][vid] = dict(id=vid, text=text, stem=stem, result=how, take=c["file"], seed=c["seed"], checkpoint=c["checkpoint"], variant=c["variant"],
                                     speed=cc_raw.SPEED[c["variant"]], transcript=c["heard"], transcript_unpadded=c["heard_unpadded"], second_hearing=h,
                                     exact=c["exact"], exact_unpadded=c["exact_unpadded"], homophone=c["homophone"], seconds=c["seconds"], bytes=os.path.getsize(fn),
                                     spectrum_db=c["spectrum_db"], lufs=c["lufs"], peak_db=c["peak_db"], gain_db=c["gain_db"], lufs_short=c["lufs_short"],
                                     onset=c["onset"], raw_tail=c["raw_tail"], gap=c.get("gap"), pause_ok=c.get("pause_ok"), strict_seed=strict["seed"], tied=tied,
                                     first_round_exact=sum(t["exact"] for t in p), first_round_ok=len(okp), first_round_ok_seeds=sorted(t["seed"] for t in okp),
                                     takes_scored=len(ts), takes_ok=len(oka), alternates=alts, wav="CABAL/" + vid + ".wav")
            break
    # EVA: pass 2 rank order, eva_raw checks
    SC = json.load(open(eva_scores_path())); tools = (pass2_asr, edge_info, longest_silence, lufs)
    for vid, text, stem in LINES:
        keys = [k for _, k in sorted((rank(s), k) for k, s in SC.items() if k.startswith(vid + "__"))]
        tried = []; both = None; padded = None
        for k in keys:
            if not good(SC[k]) or k in fragile: continue
            m = eva_one(vid, k, tools); tried.append(dict(take=k, fails=m["fails"], heard_unpadded=m["heard_unpadded"]))
            if not m["fails"] and m["exact_unpadded"]:
                fn = write_final("EVA", vid, os.path.join(takes_dir("EVA"), k + ".wav")); h, same = second_hearing(fn, text)
                if same: both = (m, h); break
                fragile[k] = h; tried[-1]["fails"].append(f'a second transcription heard "{h.strip()}"'); continue
            if not m["fails"] and padded is None: padded = m
        if both is None and padded is not None:
            fn = write_final("EVA", vid, os.path.join(takes_dir("EVA"), padded["take"] + ".wav")); h, same = second_hearing(fn, text)
            both = (padded, h) if same else None
        if both is None:
            man["EVA"][vid] = dict(id=vid, text=text, result="none", takes_scored=len(keys), tried=tried); continue
        m, h = both; s = SC[m["take"]]; fn = os.path.join(OUT, "EVA", vid + ".wav")
        alts = [t["take"] for t in tried if not t["fails"] and t["take"] != m["take"]][:2]
        for k in keys[keys.index(m["take"]) + 1:]:          # for the page only: the next good take that also passes raw
            if alts: break
            if not good(SC[k]) or k in fragile: continue
            a2 = eva_one(vid, k, tools)
            if not a2["fails"]: alts.append(k)
        man["EVA"][vid] = dict(m, stem=stem, text=text, result="passed" if m["exact_unpadded"] else "passed, heard exactly with padding only", second_hearing=h,
                               bytes=os.path.getsize(fn), speed=s["speed"], seed=s["seed"], gen_text=s["text_used"], gap=s["gap"], pause_ok=bool(s["gap_err"] <= 0.03),
                               checkpoint=s.get("checkpoint", r"Reference\OmniVoice\exp\eva_full_v2\checkpoint-200"),
                               takes_scored=len(keys), takes_good=sum(1 for k in keys if good(SC[k])), takes_tried_raw=len(tried), tried=tried, alternates=alts,
                               wav="EVA/" + vid + ".wav")
    if os.path.isfile(os.path.join(OUT, "_eva_tmp.wav")): os.remove(os.path.join(OUT, "_eva_tmp.wav"))
    json.dump(fragile, open(fr, "w"), indent=1)
    json.dump(dict(lines=LINES, target_lufs=TARGET, ceiling_db=CEIL_DB, voices=man), open(os.path.join(OUT, "manifest.json"), "w", encoding="utf-8"), indent=1)
    cols = ["voice", "id", "stem", "text", "result", "take", "seed", "speed", "checkpoint", "seconds", "bytes", "lufs", "peak_db", "gain_db", "onset", "gap", "pause_ok",
            "transcript", "transcript_unpadded", "heard", "heard_unpadded", "second_hearing", "exact", "exact_unpadded", "spectrum_db", "takes_scored", "takes_ok", "takes_good"]
    with open(os.path.join(OUT, "manifest.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, cols, extrasaction="ignore"); w.writeheader()
        for voice in ("CABAL", "EVA"):
            for vid, text, stem in LINES: w.writerow(dict(man[voice][vid], voice=voice))
    for voice in ("CABAL", "EVA"):
        for vid, text, stem in LINES:
            m = man[voice][vid]; print(voice, vid, m["result"], m.get("take"), m.get("seconds"), m.get("lufs"), m.get("peak_db"), repr(m.get("second_hearing")), flush=True)


# ---------------------------------------------------------------- install
TOOL_C = ("SYNTHETIC: OmniVoice (k2-fsa, Apache-2.0 code) fine-tuned checkpoint of the Tiberian Sun CABAL announcer voice plus separated cutscene lines (cabal_full_v3), inference only; "
          "generated locally at the user's request; RAW delivery, no finishing chain (t22_voice/t22_voice.py, the steps of cabal_cutscenes/cc_raw.py)")
TOOL_E = ("SYNTHETIC: OmniVoice (k2-fsa, Apache-2.0 code) fine-tuned checkpoint of the Tiberian Sun EVA/CABAL announcer voices, inference only; "
          "generated locally at the user's request; RAW delivery, no finishing chain (t22_voice/t22_voice.py, the steps of eva_raw/eva_raw.py)")


def install():
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8"))["voices"]
    todo = [(v, vid) for v in ("CABAL", "EVA") for vid, _, _ in LINES if man[v][vid]["result"] != "none"]
    for v, vid in todo:
        assert not os.path.exists(os.path.join(SPEECH, v, vid + ".wav")), f"{v}/{vid}.wav exists: this lane never replaces a file"
        src = os.path.join(OUT, v, vid + ".wav"); w = wave.open(src); fmt = (w.getnchannels(), w.getsampwidth(), w.getframerate()); w.close()
        assert fmt == (1, 2, 22050) and os.path.getsize(src) <= BUFFER, (src, fmt)
    csvp = os.path.join(SPEECH, "lines.csv"); bak = os.path.join(SPEECH, f"lines.csv.bak-{DAY}-t22")
    if not os.path.isfile(bak): shutil.copy2(csvp, bak)
    rows_ = list(csv.DictReader(open(csvp, encoding="utf-8"))); cols = list(rows_[0].keys()); have = {(r["id"], r["voice"]) for r in rows_}
    assert not any((vid, v) in have for v, vid in todo), "a t22 row is already in lines.csv"
    add = []; rec = {}
    for v, vid in todo:
        m = man[v][vid]; dst = os.path.join(SPEECH, v, vid + ".wav"); shutil.copyfile(os.path.join(OUT, m["wav"]), dst); rec[f"{v}/{vid}"] = md5(dst)
        if v == "CABAL":
            settings = (f"checkpoint exp/cabal_full_v3/checkpoint-{m['checkpoint']} (inference only); reference clip ann2 (stitched original announcer lines 00-I022+00-I134+00-I082+00-I068); "
                        f"steps 64, guidance 2.0, t_shift 0.1, pos_temp 5.0, class_temp 0.0, denoise False; library silence-removal/fade/pad off; seed {m['seed']}, speed {m['speed']}; "
                        f"RAW: start and end trim only, soxr VHQ 24000->22050 Hz, one gain of {m['gain_db']} dB (target {TARGET['CABAL']} LUFS, peak ceiling {CEIL_DB} dBFS), "
                        f"no EQ, comb, compressor or limiter; take {m['take'][:-4]}")
            takes = f"{m['takes_scored']} scored, {m['takes_ok']} passed every check"; pas = "raw_v3"
        else:
            settings = (f"checkpoint exp/eva_full_v2/checkpoint-200 (inference only); reference clip 'ann'; steps 64, guidance 2.0, t_shift 0.1, pos_temp 5.0, class_temp 0.0, denoise True; "
                        f"speed {m['speed']} seed {m['seed']}; gen text '{m['gen_text']}'; RAW: take {m['take']}, start and end trim only, soxr VHQ 24000->22050 Hz, one gain of {m['gain_db']} dB "
                        f"(target {TARGET['EVA']} LUFS, peak ceiling {CEIL_DB} dBFS), no EQ, low-pass, compressor or limiter")
            takes = f"{m['takes_scored']} scored, {m['takes_good']} passed the take checks"; pas = "raw_eva"
        heard = m.get("transcript", m.get("heard", "")).strip()
        add.append(dict(id=vid, voice=v, text=m["text"], status="generated", duration_s=round(m["seconds"], 2), source_tool=TOOL_C if v == "CABAL" else TOOL_E,
                        settings=settings, notes=f"t22 line, stem {m['stem']}; ASR '{heard}'; {m['lufs']} LUFS; peak {m['peak_db']} dBFS", takes=takes, checks="all checks passed",
                        **{"pass": pas}))
    with open(csvp, "a", encoding="utf-8", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=cols); [wr.writerow({k: a.get(k, "") for k in cols}) for a in add]
    json.dump(dict(installed=rec, lines_csv_backup=bak), open(os.path.join(OUT, "install.json"), "w"), indent=1)
    print("installed", len(todo), "files;", len(add), "lines.csv rows appended; backup", bak)


# ---------------------------------------------------------------- verify (installed files, read back from Speech)
def verify():
    import pass2_asr, soxr
    from measure import lufs
    from pass2_dsp import clean24
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8"))["voices"]; res = {}; bad = 0
    for v in ("CABAL", "EVA"):
        others = [f for f in os.listdir(os.path.join(SPEECH, v)) if f.endswith(".wav") and f[:-4] not in TEXT]
        med = float(np.median([lufs(sf.read(os.path.join(SPEECH, v, f), dtype="float64")[0], SR) for f in others]))
        for vid, text, stem in LINES:
            m = man[v][vid]; fn = os.path.join(SPEECH, v, vid + ".wav")
            w = wave.open(fn); fmt = (w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getcomptype()); w.close()
            y, sr = sf.read(fn, dtype="float64"); h1 = pass2_asr.transcribe(y.astype(np.float32), sr); h2 = pass2_asr.transcribe_unpadded(y.astype(np.float32), sr)
            # raw-delivery proof: the installed file against the model take, trimmed and resampled afresh, with one least-squares gain
            take = os.path.join(takes_dir(v), m["take"] if v == "CABAL" else m["take"] + ".wav"); raw, _ = sf.read(take, dtype="float64")
            z, _ = clean24(raw, 24000, text); ref = soxr.resample(z, 24000, SR, quality="VHQ"); n = min(len(ref), len(y)); a, b = int(0.02 * SR), n - int(0.08 * SR)
            g = float(np.dot(y[a:b], ref[a:b]) / np.dot(ref[a:b], ref[a:b])); resid = 20 * np.log10(np.sqrt(np.mean((y[a:b] - g * ref[a:b]) ** 2)) / np.sqrt(np.mean(y[a:b] ** 2)))
            r = dict(file=fn, format=fmt, bytes=os.path.getsize(fn), seconds=round(len(y) / sr, 3), lufs=round(float(lufs(y, sr)), 2), folder_median_lufs=round(med, 2),
                     peak_db=round(float(20 * np.log10(np.abs(y).max())), 2), full_scale_samples=int((np.abs(y) >= 32767 / 32768).sum()),
                     first_5ms_db=round(float(20 * np.log10(np.sqrt(np.mean(y[:110] ** 2)) + 1e-9)), 1), last_5ms_db=round(float(20 * np.log10(np.sqrt(np.mean(y[-110:] ** 2)) + 1e-9)), 1),
                     heard=h1, heard_unpadded=h2, exact=cc_raw.norm(h1) == cc_raw.norm(text), exact_unpadded=cc_raw.norm(h2) == cc_raw.norm(text),
                     same_as_built=md5(fn) == md5(os.path.join(OUT, m["wav"])), fitted_gain_db=round(20 * np.log10(abs(g)), 2), manifest_gain_db=m["gain_db"],
                     residual_db=round(float(resid), 1))
            r["ok"] = bool(fmt == (1, 2, 22050, "NONE") and r["bytes"] <= BUFFER and r["full_scale_samples"] == 0 and r["peak_db"] <= CEIL_DB + 0.05 and r["exact"]
                       and r["same_as_built"] and r["residual_db"] < -60 and abs(r["fitted_gain_db"] - m["gain_db"]) < 0.05)
            bad += not r["ok"]; res[f"{v}/{vid}"] = r
            print(v, vid, "ok" if r["ok"] else "FAIL", r["seconds"], "s", r["bytes"], "B", r["lufs"], "LUFS (folder median", r["folder_median_lufs"], ")", r["peak_db"], "dBFS",
                  "resid", r["residual_db"], "dB", repr(h1), repr(h2), flush=True)
    json.dump(res, open(os.path.join(OUT, "verify_installed.json"), "w"), indent=1); print(len(res), "files,", bad, "failed")


# ---------------------------------------------------------------- captions (the project's builder, run against the stems the engine lane will add)
def captions():
    """Runs build_speech_captions.py with a scratch copy of vox.cpp (da12232f) that carries the three new stems, writes its output to the
    library folder, and adds the new rows to Captions/en/speech.csv (backed up first) so the installed file equals the builder's output."""
    import subprocess
    sys.path.insert(0, os.path.join(TOOLS, "captions")); import build_speech_captions as B
    src = subprocess.run(["git", "-C", os.path.join(SUN, "OpenTS-src"), "show", "da12232f:code/vox.cpp"], capture_output=True, check=True).stdout.decode("utf-8", "replace")
    anchor = '"00-I714",\t\t// VOX_TACITUS_ENEMY_DECODING\n'; assert src.count(anchor) == 1
    src = src.replace(anchor, anchor + "".join(f'\t"{stem}",\t\t// {vid}\n' for vid, _, stem in LINES))
    os.makedirs(os.path.join(OUT, "captions"), exist_ok=True); vox = os.path.join(OUT, "captions", "vox_da12232f_plus_t22.cpp"); open(vox, "w", encoding="utf-8").write(src)
    B.VOX = vox; built = os.path.join(OUT, "captions", "speech_built.csv"); argv = sys.argv; sys.argv = [argv[0], built]
    try: B.main()
    finally: sys.argv = argv
    cur = open(CAPTIONS, encoding="utf-8").read().splitlines(); new = open(built, encoding="utf-8").read().splitlines()
    added = [l for l in new if l not in cur]; gone = [l for l in cur if l not in new]
    print("rows the builder adds:", added); print("rows the builder would drop:", gone)
    want = {f"{s},{v},{v},{TEXT[i]}" for i, _, s in LINES for v in ("EVA", "CABAL")}
    assert set(added) == want and not gone, "the builder output differs from the installed captions in more than the t22 rows"
    bak = CAPTIONS + f".bak-{DAY}-t22"
    if not os.path.isfile(bak): shutil.copy2(CAPTIONS, bak)
    shutil.copyfile(built, CAPTIONS); print("Captions/en/speech.csv now equals the builder output;", len(new), "lines; backup", bak)


# ---------------------------------------------------------------- page (sibling of h22_new_lines.html)
STOCK = [("Ion storm approaching. (stock 00-I176, both voices; the engine already speaks it during a storm warning)", [("EVA", "00-I176"), ("CABAL", "00-I176")]),
         ("Ion storm abating. (stock 00-N070, EVA only)", [("EVA", "00-N070")]),
         ("Air power will be ineffective during ion storms. (stock 00-N072, EVA only)", [("EVA", "00-N072")]),
         ("Ion storm will disable fighters. (stock 00-N192, EVA only)", [("EVA", "00-N192")])]


def page():
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8"))["voices"]; clips = {}; esc = html.escape
    def btn(path, key, label):
        if not os.path.isfile(path): return '<span class="bad">missing file</span>'
        clips.setdefault(key, base64.b64encode(open(path, "rb").read()).decode())
        return f'<button class="pl" data-f="{esc(key)}">&#9654; {esc(label)}</button>'
    def cell(v, vid):
        m = man[v][vid]
        if m["result"] == "none": return f'<div class="cell"><span class="lab">{v}</span><span class="bad">no take passed</span></div>'
        heard = m.get("transcript", m.get("heard", "")).strip()
        mark = '<span class="ok">heard exactly</span>' if m["exact"] else f'<span class="bad">heard "{esc(heard)}"</span>'
        if not m["exact_unpadded"]: mark += f' (without padding: "{esc(m.get("transcript_unpadded", m.get("heard_unpadded", "")).strip())}")'
        what = f'seed {m["seed"]}, speed {m["speed"]}' + (f', checkpoint {m["checkpoint"]}' if v == "CABAL" and m["checkpoint"] != 75 else "")
        c = (f'<div class="cell"><span class="lab">{v}, raw ({esc(what)}), installed</span>{btn(os.path.join(SPEECH, v, vid + ".wav"), v + "/" + vid, "Play " + v)}'
             f'<br>{m["seconds"]:.2f} s, {m["lufs"]} LUFS, peak {m["peak_db"]} dBFS, {mark}')
        if m.get("gap") is not None: c += f'<br>pause after the first sentence {m["gap"]:.2f} s'
        for i, a in enumerate(m.get("alternates", [])[:1]):
            p = os.path.join(takes_dir(v), a if v == "CABAL" else a + ".wav"); raw, _ = sf.read(p, dtype="float32"); y, _ = deliver(raw, TEXT[vid], v)
            tmp = os.path.join(OUT, "_alt", v, vid + f"_{i + 1}.wav"); os.makedirs(os.path.dirname(tmp), exist_ok=True); sf.write(tmp, np.clip(y, -1, 1), SR, subtype="PCM_16")
            c += "<br>" + btn(tmp, f"alt{i + 1}/{v}/{vid}", "Other passing take")
        return c + "</div>"
    h = [f'<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Rally And Storm Lines</title><style>{cc_raw.CSS}</style></head><body><main>',
         '<h1>New announcer lines (t22): rally point and ion storm</h1>',
         '<p>Three new lines in both voices, delivered raw like every generated line in the game: the model\'s output with only a trim at both ends, a high-quality '
         'sample-rate change to 22,050 Hz and one volume setting (CABAL toward -13.6 LUFS, EVA at -20.9 LUFS, peak never above -0.5 dBFS). No EQ, no compressor, no limiter. '
         'Nod hears CABAL; every other side hears EVA. The engine does not speak these yet: another lane wires them. "Other passing take" is the next take that passed every check, '
         'in case the installed one sounds wrong. The marks come from a speech recogniser and from measurements. Nobody has listened.</p>',
         '<div id="bar"><audio id="P" controls></audio><div id="now">Press a Play button.</div></div>', '<h2>New lines (installed)</h2>']
    for vid, text, stem in LINES:
        h.append(f'<div class="row"><div><b>{esc(text)}</b><div class="id">{esc(vid)} &middot; {stem}</div></div>{cell("CABAL", vid)}{cell("EVA", vid)}</div>')
    h.append('<h2>Stock lines that already exist (original recordings, for comparison)</h2>')
    for title, refs in STOCK:
        cs = []
        for v, stem in refs:
            f = glob.glob(os.path.join(VOICES, v, stem + " *.wav"))
            cs.append(f'<div class="cell"><span class="lab">{v}, original</span>{btn(f[0], "orig/" + v + "/" + stem, "Play " + v) if f else "<span class=bad>not found</span>"}</div>')
        while len(cs) < 2: cs.append('<div class="cell"><span class="lab">CABAL</span>no recording</div>')
        h.append(f'<div class="row"><div><b>{esc(title)}</b></div>{"".join(cs)}</div>')
    h.append("</main><script>var CLIPS=" + json.dumps(clips) + ";\n" + cc_raw.JS + "</script></body></html>")
    t = "\n".join(h); open(PAGE, "w", encoding="utf-8").write(t)
    print(len(clips), "clips", len(t) // 1024, "KB", t.count('class="pl"'), "buttons", PAGE)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("stage"); ap.add_argument("--ck", type=int, default=75); ap.add_argument("--variant", default="p")
    ap.add_argument("--ids", default=""); ap.add_argument("--stop", type=int, default=3); ap.add_argument("--max-takes", type=int, default=24)
    a = ap.parse_args(); ids = set(a.ids.split(",")) if a.ids else None
    if a.stage == "gen-cabal": gen_cabal(a.ck, a.variant, ids)
    elif a.stage == "score-cabal": score_cabal()
    elif a.stage == "gen-eva": gen_eva(a.stop, a.max_takes, ids)
    else: {"pick": pick, "install": install, "verify": verify, "captions": captions, "page": page}[a.stage]()

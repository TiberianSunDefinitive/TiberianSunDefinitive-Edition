"""CABAL lines from the cabal_full_v3 fine-tune, delivered RAW (no finishing chain), with seeds validated by measurement.

The user's decision (20 November): "I like the raws, not the lights". So no EQ, no comb, no ring, no drive, no compressor and
no limiter. "Raw" for delivery is the model's output with only what the game needs to play it:
  1. trim: pass2_dsp.clean24 (cut to just before the first clear speech with an 8 ms fade-in; keep the last audible sound
     plus 0.11 s with a 70 ms fade-out). Nothing between the first and the last word is touched.
  2. sample rate: 24000 -> 22050 Hz with soxr at its highest quality (VHQ), the rate of the installed speech files.
  3. level: ONE gain for the whole file, towards the original CABAL lines' median loudness (-13.6 LUFS), but never more than
     keeps the highest sample at -0.5 dBFS. No limiter is ever applied, so a line whose peaks are already at full scale
     stays quieter than -13.6 LUFS; the shortfall is recorded per line.
  4. format: mono 16-bit PCM WAV, as the 67 installed CABAL files are.

Stages (run with the OmniVoice venv, -I; HF_HUB_OFFLINE=1 is set here so nothing can download):
  gen   --ck 75 --variant p [--ids A,B]   raw takes, seeds 11 23 37 53 71 89, reference ann2, pass 2's CABAL settings
                                         variants: p plain text, speed 1.0;  g pass 2's own "gen text" (comma or semicolon at
                                         the beat);  f plain text, speed 1.1;  h plain text, speed 1.2
  score [--shard i/n]                    deliver each take, transcribe it (pass2_asr: Whisper small.en, CPU) and measure it
  pick                                   choose a take per line, write the files, manifest.csv/json and stats.json
  page                                   index.html: one shared player, a Play button per clip, clips embedded
  install                                back up and replace Speech/CABAL/<id>.wav, update Speech/lines.csv
Writes under modernization/audio_library/cabal_raw_v3 (and, for install only, Speech).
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
import argparse, base64, csv, glob, html, json, os, re, shutil, sys, time
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"; os.environ["HF_HUB_OFFLINE"] = "1"
import numpy as np, soundfile as sf
VG = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\audio\\voicegen')
sys.path.insert(0, VG); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

SUN = r"C:\Westwood\SUN"; SPEECH = os.path.join(SUN, "Speech")
OUT = os.path.join(SUN, "modernization", "audio_library", "cabal_raw_v3"); TAKES = os.path.join(OUT, "_takes")
EXP = os.path.join(SUN, "Reference", "OmniVoice", "exp", "cabal_full_v3")
PASS2 = os.path.join(SUN, "modernization", "docs", "_triage", "voice-lines-pass2.csv")
COMPARE = os.path.join(SUN, "modernization", "audio_library", "cabal_cutscenes", "compare.json")
BACKUP = os.path.join(SPEECH, "CABAL_backup_2026-11-20_before_raw_v3")
SPEED = {"p": 1.0, "g": 1.0, "f": 1.1, "h": 1.2}; VARNAME = {"p": "speed 1.0", "g": "speed 1.0, pass 2's comma text", "f": "speed 1.1", "h": "speed 1.2"}
SEEDS = (11, 23, 37, 53, 71, 89); SR = 22050; TARGET_LUFS = -13.6; CEIL_DB = -0.5; HARD = 2.85; BUFFER = 126000
TIE_DB = 0.3      # two takes whose spectrum distance differs by less than this count as tied

# Lines the new modes and announcements still lack (survey-voice-sources.md section 4). 4a and 4c have no id in the engine;
# 4b ids are the master list's and are not in the engine either. None of these is installed.
NEW = [
 ("4a", "NEW_ENEMY_UNITS_DETECTED", "Enemy units detected."), ("4a", "NEW_ENEMY_SPOTTED", "Enemy spotted."),
 ("4a", "NEW_ENEMY_CAPTURED_TECH", "Enemy has captured a tech structure."),
 ("4b", "VOX_KOTH_HILL_LOST", "Hill abandoned."), ("4b", "VOX_KOTH_VICTORY", "Hill secured. You are victorious."),
 ("4b", "VOX_KOTH_DEFEAT", "Enemy holds the hill. You have lost."), ("4b", "VOX_SURV_START", "Combatant deployed. Acquire upgrades."),
 ("4b", "VOX_SURV_ENEMY_RESPAWN", "Enemy unit redeployed."), ("4b", "VOX_SURV_CHAMPION", "Sole survivor confirmed."),
 ("4b", "VOX_CRATE_DARKNESS", "Map visibility lost."), ("4b", "VOX_CRATE_TRAP", "Crate trap triggered."),
 ("4b", "VOX_MEGA_START", "Capture Tiberium spikes for funds."), ("4b", "VOX_DERRICK_UNDER_ATTACK", "Tiberium spike under attack."),
 ("4b", "VOX_DERRICK_LOST", "Tiberium spike lost."), ("4b", "VOX_MODE_MEATGRINDER", "High-speed production active."),
 ("4b", "VOX_MODE_LANDRUSH", "Land rush. Claim territory."), ("4b", "VOX_MODE_DUEL", "One-on-one engagement initiated."),
 ("4b", "VOX_MODE_TEAM_ALLIANCE", "Alliances locked."), ("4b", "VOX_MODE_FFA", "Free for all. No alliances."),
 ("4b", "VOX_ENEMY_ION_CHARGING", "Enemy ion cannon charging."), ("4b", "VOX_ENEMY_CLUSTER_CHARGING", "Enemy cluster missile charging."),
 ("4b", "VOX_ENEMY_CHEM_CHARGING", "Enemy chemical missile charging."), ("4b", "VOX_ENEMY_EMP_CHARGING", "Enemy EMP charging."),
 ("4b", "VOX_ENEMY_EMP_LAUNCHED", "Electromagnetic pulse detected."), ("4b", "VOX_ENEMY_FIRESTORM_READY", "Enemy Firestorm defense ready."),
 ("4b", "VOX_BEACON_UPDATED", "Beacon update received."), ("4b", "VOX_BEACON_REMOVED", "Allied beacon removed."),
 ("4b", "VOX_OBSERVER_MATCH_END", "Match complete."), ("4b", "VOX_WDT_FRONT_ADVANCED", "Front line advanced."),
 ("4b", "VOX_WDT_CONTINENT_LOST", "Continent lost."), ("4b", "VOX_WDT_TOUR_WON", "Global campaign complete."),
 ("4b", "VOX_UPGRADE_INSTALLED", "Upgrade installed."), ("4b", "VOX_TRANSMISSION_ABORTED", "Transmission skipped."),
 ("4b", "VOX_TRANSMISSION_ENDED", "Transmission complete."), ("4b", "VOX_BUILDING_QUEUE_FULL", "Unable to comply. Queue full."),
 ("4b", "VOX_CANNOT_SELL", "Cannot sell structure."), ("4b", "VOX_EXCAVATOR_DEPLETED", "Excavator depleted."),
 ("4b", "VOX_ACHIEVEMENT_UNLOCKED", "Achievement unlocked."), ("4b", "VOX_CHAT_MESSAGE", "Message received."),
 ("4b", "VOX_DROP_NO_BAY_NO_ZONE", "No dropship bay. Capture a drop zone."), ("4b", "VOX_DROP_LZ_SET", "Landing zone set."),
 ("4b", "VOX_SPY_FUNDS_ACQUIRED", "Enemy funds acquired."),
 ("4c", "NEW_HORDE_APPROACHING", "Enemy forces approaching."), ("4c", "NEW_HORDE_LEVEL_CLEARED", "Level cleared."),
 ("4c", "NEW_HORDE_TECH_UP", "Technology upgraded."), ("4c", "NEW_SUDDEN_DEATH", "Sudden death."),
 ("4c", "NEW_TIME_EXPIRED", "Time expired."), ("4c", "NEW_BEACON_DISARMED", "Beacon disarmed."),
 ("4c", "NEW_TACITUS_FRAGMENT_LOST", "Tacitus fragment lost."), ("4c", "NEW_TACITUS_FRAGMENT_RECOVERED", "Tacitus fragment recovered."),
 ("4c", "NEW_BASE_RAIDED", "Base is being raided."), ("4c", "NEW_ENEMY_DECODING", "Enemy is decoding the Tacitus."),
]

def lines():
    """the line list, frozen in OUT/lines.json on the first run (Speech/lines.csv changes when the lines are installed)"""
    p = os.path.join(OUT, "lines.json")
    if os.path.isfile(p): return json.load(open(p, encoding="utf-8"))
    p2 = {(r["voice"], r["vox_id"]): r for r in csv.DictReader(open(PASS2, encoding="utf-8-sig"))}
    out = []
    for r in csv.DictReader(open(os.path.join(SPEECH, "lines.csv"), encoding="utf-8")):
        if r["voice"] != "CABAL" or r["pass"] != "2": continue          # the two "user" rows are the owner's own clips: left alone
        m = re.search(r"gen text '([^']*)'", r["settings"])
        out.append(dict(id=r["id"], text=r["text"], group="installed", limit=float(p2[("CABAL", r["id"])]["max_seconds"]),
                        gen_text=m.group(1) if m else r["text"], pass2_status=r["status"], pass2_seconds=float(r["duration_s"])))
    for g, i, t in NEW: out.append(dict(id=i, text=t, group=g, limit=HARD, gen_text=t))
    os.makedirs(OUT, exist_ok=True); json.dump(out, open(p, "w", encoding="utf-8"), indent=1)
    return out

def take_name(lid, ck, seed, var): return f"{lid}__ck{ck}__s{seed}__{var}"

# ---------------------------------------------------------------- words
_HOMOPHONES = (("cue", "queue"), ("cues", "queues"), ("soul", "sole"))      # identical sounds; the recogniser's spelling, not a speech error
def norm(s):
    """pass2_asr.norm (numbers written as digits become words, so "5 seconds" equals "five seconds"; punctuation and case
    dropped) after mapping whole-word homophones"""
    import pass2_asr
    s = s.lower()
    for a, b in _HOMOPHONES: s = re.sub(r"\b%s\b" % a, b, s)
    return pass2_asr.norm(s)
def lev(a, b):
    d = list(range(len(b) + 1))
    for i, x in enumerate(a, 1):
        p = d[:]; d[0] = i
        for j, y in enumerate(b, 1): d[j] = min(p[j] + 1, d[j - 1] + 1, p[j - 1] + (x != y))
    return d[-1]

# ---------------------------------------------------------------- gen
def gen(ck, var, ids):
    from pass2_gen import Engine
    S = json.load(open(os.path.join(VG, "pass2_settings.json")))["CABAL"]
    E = Engine("CABAL", ref="super", checkpoint=os.path.join(EXP, f"checkpoint-{ck}"))
    a = json.load(open(os.path.join(SPEECH, "_work", "refs", "CABAL_ann2.json")))
    with E.torch.inference_mode():
        E.prompts["ann2"] = E.model.create_voice_clone_prompt(ref_audio=os.path.join(SPEECH, "_work", "refs", "CABAL_ann2.wav"), ref_text=a["text"], preprocess_prompt=True)
    os.makedirs(TAKES, exist_ok=True); n = 0
    for L in lines():
        if ids and L["id"] not in ids: continue
        if var == "g" and L["gen_text"] == L["text"]: continue
        for seed in SEEDS:
            fn = os.path.join(TAKES, take_name(L["id"], ck, seed, var) + ".wav")
            if os.path.isfile(fn): continue
            y = E.gen(L["gen_text"] if var == "g" else L["text"], seed=seed, speed=SPEED[var], steps=S["steps"], guidance=S["guidance"],
                      t_shift=S["t_shift"], pos_temp=S["pos_temp"], class_temp=S["class_temp"], denoise=S["denoise"], ref="ann2")
            sf.write(fn, y, 24000, subtype="FLOAT"); n += 1
        print(L["id"], flush=True)
    print("done", n, "takes", flush=True)

# ---------------------------------------------------------------- deliver + score
def deliver(raw24, text):
    """the raw delivery defined at the top of this file. returns (float64 array at 22050 Hz, info)"""
    import soxr
    from pass2_dsp import clean24
    from measure import lufs
    z, info = clean24(np.asarray(raw24, np.float64), 24000, text)
    y = soxr.resample(z, 24000, SR, quality="VHQ")
    l0 = lufs(y, SR); p0 = 20 * np.log10(np.abs(y).max() + 1e-12)
    g = min(TARGET_LUFS - l0, CEIL_DB - p0)                     # one gain; the peak ceiling wins over the loudness target
    y = y * 10 ** (g / 20)
    info.update(gain_db=round(float(g), 2), lufs=round(float(lufs(y, SR)), 2), peak_db=round(float(20 * np.log10(np.abs(y).max() + 1e-12)), 2),
                lufs_short=round(float(max(0.0, TARGET_LUFS - (l0 + g))), 2), model_lufs=round(float(l0), 2), model_peak_db=round(float(p0), 2))
    return y, info

def score(shard):
    import pass2_asr
    from pass2_feat import ltas, THIRD_OCT
    from pass2_metrics import edge_info
    from dsp import longest_silence
    game = np.array([s for s in json.load(open(COMPARE))["sets"] if s["set"] == "game_CABAL"][0]["ltas"]); band = (THIRD_OCT >= 125) & (THIRD_OCT <= 6300)
    L = {x["id"]: x for x in lines()}; files = sorted(glob.glob(os.path.join(TAKES, "*.wav")))
    if shard: i, n = map(int, shard.split("/")); files = files[i::n]
    for fn in files:
        js = fn[:-4] + ".json"
        if os.path.isfile(js) or time.time() - os.path.getmtime(fn) < 30: continue      # a file still being written by gen is left for the next run
        lid, ck, seed, var = os.path.basename(fn)[:-4].split("__"); line = L[lid]
        raw, sr = sf.read(fn, dtype="float32"); assert sr == 24000
        y, info = deliver(raw, line["text"]); q = np.round(np.clip(y, -1, 1) * 32767) / 32767; yf = q.astype(np.float32)
        e = edge_info(yf, SR); heard = pass2_asr.transcribe(yf, SR); heard_u = pass2_asr.transcribe_unpadded(yf, SR)
        lt = ltas(yf, SR); want = norm(line["text"])
        d = dict(id=lid, checkpoint=int(ck[2:]), seed=int(seed[1:]), variant=var, seconds=round(len(y) / SR, 3), bytes=44 + 2 * len(y),
                 heard=heard, heard_unpadded=heard_u, exact=norm(heard) == want, exact_unpadded=norm(heard_u) == want,
                 homophone=norm(heard) == want and pass2_asr.norm(heard) != pass2_asr.norm(line["text"]), edit=lev(norm(heard), want),
                 raw_seconds=round(len(raw) / 24000, 3), onset=round(info["onset"], 3), raw_tail=round(info["raw_tail"], 3), truncated=bool(info["truncated"]),
                 raw_end_level=round(info["raw_end_level"], 1), raw_peak=round(float(np.abs(raw).max()), 3), tail_after=round(e["tail_after"], 3),
                 silence=round(float(longest_silence(yf, SR)), 2), spectrum_db=round(float(np.sqrt(np.mean((lt[band] - game[band]) ** 2))), 2),
                 gain_db=info["gain_db"], lufs=info["lufs"], peak_db=info["peak_db"], lufs_short=info["lufs_short"], model_lufs=info["model_lufs"])
        json.dump(d, open(js, "w"), indent=0); print(os.path.basename(fn), d["seconds"], d["exact"], heard, flush=True)

# ---------------------------------------------------------------- pick
def checks(t, line):
    """the gates, in the order they are reported"""
    bad = []
    if not t["exact"]: bad.append(f'heard "{t["heard"].strip()}"')
    if t["bytes"] > BUFFER or t["seconds"] > HARD: bad.append(f'{t["seconds"]:.2f} s is over the engine limit of {HARD} s')
    elif t["seconds"] > line["limit"] + 0.005: bad.append(f'{t["seconds"]:.2f} s is over the line\'s own limit of {line["limit"]} s')
    if t["onset"] < 0.015: bad.append(f'speech starts {t["onset"] * 1000:.0f} ms into the model output (start may be clipped)')
    if t["truncated"]: bad.append("the model output ends while the last word is still sounding")
    if t["silence"] > 0.5: bad.append(f'{t["silence"]} s of silence inside the line')
    return bad

def load_takes():
    T = {}
    for js in glob.glob(os.path.join(TAKES, "*.json")):
        t = json.load(open(js)); t["file"] = os.path.basename(js)[:-5] + ".wav"; T.setdefault(t["id"], []).append(t)
    import pass2_asr
    for line in lines():                                        # the word match is redone here, so a change to norm() needs no new transcription
        want = norm(line["text"])
        for t in T.get(line["id"], []):
            t["exact"] = norm(t["heard"]) == want; t["exact_unpadded"] = norm(t["heard_unpadded"]) == want; t["edit"] = lev(norm(t["heard"]), want)
            t["homophone"] = t["exact"] and pass2_asr.norm(t["heard"]) != pass2_asr.norm(line["text"])
    return T

def rank(ts):
    """best first: heard exactly without added silence too, then closest spectrum to the 216 original CABAL files"""
    return sorted(ts, key=lambda t: (not t["exact_unpadded"], t["spectrum_db"], t["seed"]))

def choose(ts):
    """(pick, strict winner, tied?) among takes that pass every gate. Ties (same unpadded result, spectrum within TIE_DB of the
    best) go to seed 11 or 23 when one of them is in the tie."""
    r = rank(ts); best = r[0]
    tie = [t for t in r if t["exact_unpadded"] == best["exact_unpadded"] and t["spectrum_db"] - best["spectrum_db"] < TIE_DB]
    pref = [t for t in tie if t["seed"] in (11, 23)]
    return (pref[0] if pref else best), best, len(tie) > 1

def pick():
    T = load_takes(); man = []; primary = lambda t: t["checkpoint"] == 75 and t["variant"] == "p"
    fr = os.path.join(OUT, "fragile.json"); fragile = json.load(open(fr)) if os.path.isfile(fr) else {}      # takes that verify() heard differently in the written file
    for line in lines():
        ts = T.get(line["id"], [])
        for t in ts:
            t["fails"] = checks(t, line)
            if t["file"] in fragile: t["fails"].append(f'a second transcription, of the written file, heard "{fragile[t["file"]].strip()}"')
            t["ok"] = not t["fails"]
        p = [t for t in ts if primary(t)]; okp = [t for t in p if t["ok"]]; oka = [t for t in ts if t["ok"]]
        if okp: c, strict, tied = choose(okp); how = "first round"
        elif oka:
            # fallbacks, in this order: checkpoint 75 with pass 2's gen text, then speed 1.1, then speed 1.2; then checkpoints 150 and 250
            order = lambda t: (t["checkpoint"], {"g": 0, "f": 1, "h": 2, "p": 3}[t["variant"]])
            first = min(order(t) for t in oka); c, strict, tied = choose([t for t in oka if order(t) == first]); how = "fallback"
        else:
            hard_ok = lambda t: t["bytes"] <= BUFFER and t["seconds"] <= HARD
            c = sorted(ts, key=lambda t: (not hard_ok(t), not t["exact"], t["edit"], len(t["fails"]), t["checkpoint"], t["spectrum_db"]))[0]; strict, tied, how = c, False, "weak"
        man.append(dict(id=line["id"], text=line["text"], group=line["group"], limit=line["limit"], result=how, seed=c["seed"], checkpoint=c["checkpoint"],
                        variant=c["variant"], take=c["file"], transcript=c["heard"], transcript_unpadded=c["heard_unpadded"], exact=c["exact"], exact_unpadded=c["exact_unpadded"],
                        homophone=c["homophone"], seconds=c["seconds"], fails=c["fails"], spectrum_db=c["spectrum_db"], lufs=c["lufs"], peak_db=c["peak_db"],
                        gain_db=c["gain_db"], lufs_short=c["lufs_short"], onset=c["onset"], raw_tail=c["raw_tail"], strict_seed=strict["seed"], tied=tied,
                        first_round_exact=sum(t["exact"] for t in p), first_round_ok=len(okp), first_round_ok_seeds=sorted(t["seed"] for t in okp),
                        takes_scored=len(ts), takes_ok=len(oka),
                        alternates=[t["file"] for t in rank([t for t in ts if t is not c and t["exact"] and t["seconds"] <= HARD])[:2]] if how == "weak" else []))
    for sub in ("installed", "new"): os.makedirs(os.path.join(OUT, sub), exist_ok=True)
    for m in man:
        raw, _ = sf.read(os.path.join(TAKES, m["take"]), dtype="float32"); y, _ = deliver(raw, m["text"])
        m["wav"] = ("installed" if m["group"] == "installed" else "new") + "/" + m["id"] + ".wav"
        sf.write(os.path.join(OUT, m["wav"]), np.clip(y, -1, 1), SR, subtype="PCM_16")
        m["installable"] = m["group"] == "installed" and os.path.getsize(os.path.join(OUT, m["wav"])) <= BUFFER
    cols = ["id", "group", "text", "result", "seed", "checkpoint", "variant", "transcript", "exact", "exact_unpadded", "homophone", "seconds", "limit", "fails",
            "spectrum_db", "lufs", "lufs_short", "peak_db", "gain_db", "onset", "raw_tail", "strict_seed", "tied", "first_round_exact", "first_round_ok",
            "first_round_ok_seeds", "takes_scored", "takes_ok", "take", "wav", "installable"]
    with open(os.path.join(OUT, "manifest.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, cols, extrasaction="ignore"); w.writeheader()
        for m in man: w.writerow(dict(m, fails="; ".join(m["fails"]), first_round_ok_seeds=" ".join(map(str, m["first_round_ok_seeds"]))))
    st = stats(T, man)
    json.dump(dict(definition=__doc__.split("Stages")[0].strip(), seeds=SEEDS, target_lufs=TARGET_LUFS, ceiling_db=CEIL_DB, tie_db=TIE_DB, lines=man, stats=st),
              open(os.path.join(OUT, "manifest.json"), "w", encoding="utf-8"), indent=1)
    json.dump(st, open(os.path.join(OUT, "stats.json"), "w"), indent=1); print(json.dumps(st, indent=1))

def stats(T, man):
    L = {x["id"]: x for x in lines()}; st = dict(lines=len(man), by_result={}, seeds={})
    for m in man: st["by_result"][m["result"]] = st["by_result"].get(m["result"], 0) + 1
    P = [t for ts in T.values() for t in ts if t["checkpoint"] == 75 and t["variant"] == "p"]
    for s in SEEDS:
        a = [t for t in P if t["seed"] == s]
        st["seeds"][str(s)] = dict(takes=len(a), exact=sum(t["exact"] for t in a), exact_unpadded=sum(t["exact_unpadded"] for t in a), all_gates=sum(t["ok"] for t in a),
                                   mean_spectrum_db=round(float(np.mean([t["spectrum_db"] for t in a])), 2), mean_seconds=round(float(np.mean([t["seconds"] for t in a])), 3),
                                   over_line_limit=sum(t["seconds"] > L[t["id"]]["limit"] + 0.005 for t in a),
                                   strict_wins=sum(m["strict_seed"] == s and m["result"] == "first round" for m in man),
                                   picked=sum(m["seed"] == s and m["result"] == "first round" for m in man),
                                   only_passing_seed=sum(m["first_round_ok_seeds"] == [s] for m in man))
    fr = [m for m in man if m["result"] == "first round"]
    st["first_round_lines"] = len(fr); st["tied_lines"] = sum(m["tied"] for m in fr)
    st["lines_where_11_or_23_pass"] = sum(bool(set(m["first_round_ok_seeds"]) & {11, 23}) for m in man)
    st["lines_where_only_other_seeds_pass"] = sum(bool(m["first_round_ok_seeds"]) and not set(m["first_round_ok_seeds"]) & {11, 23} for m in man)
    st["first_round_takes"] = len(P); st["first_round_exact"] = sum(t["exact"] for t in P); st["first_round_all_gates"] = sum(t["ok"] for t in P)
    for ck in (150, 250):
        a = [t for ts in T.values() for t in ts if t["checkpoint"] == ck]
        if a: st[f"checkpoint_{ck}"] = dict(takes=len(a), lines=len({t["id"] for t in a}), exact=sum(t["exact"] for t in a), all_gates=sum(t["ok"] for t in a))
    for v in ("g", "f", "h"):
        a = [t for ts in T.values() for t in ts if t["checkpoint"] == 75 and t["variant"] == v]
        if a: st[f"checkpoint_75_variant_{v}"] = dict(takes=len(a), lines=len({t["id"] for t in a}), exact=sum(t["exact"] for t in a), all_gates=sum(t["ok"] for t in a))
    st["chosen_lufs_p10_p50_p90"] = [round(float(np.percentile([m["lufs"] for m in man], q)), 1) for q in (10, 50, 90)]
    st["chosen_peak_db_max"] = max(m["peak_db"] for m in man); st["chosen_mean_spectrum_db"] = round(float(np.mean([m["spectrum_db"] for m in man])), 2)
    return st

# ---------------------------------------------------------------- the note's existing measures, on whole sets
def measure():
    import cc_compare as P, cc_variants as V
    from measure import lufs, rolloff
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8")); comp = json.load(open(COMPARE))
    game = np.array([s for s in comp["sets"] if s["set"] == "game_CABAL"][0]["ltas"]); res = {}
    old = BACKUP if os.path.isdir(BACKUP) else os.path.join(SPEECH, "CABAL")
    sets = {"in-game CABAL originals (216)": sorted(glob.glob(os.path.join(P.VOICES, "CABAL", "*.wav"))),
            "chosen raw takes, lines in the game": [os.path.join(OUT, m["wav"]) for m in man["lines"] if m["group"] == "installed"],
            "chosen raw takes, all lines": [os.path.join(OUT, m["wav"]) for m in man["lines"]],
            "pass 2 finished lines": [os.path.join(old, m["id"] + ".wav") for m in man["lines"] if m["group"] == "installed"]}
    for k, fs in sets.items():
        ys = [P.load(f) for f in fs]; c = V.comb(ys)
        res[k] = dict(files=len(fs), comb_4_5=c["at_4_5"], comb_6_7=c["at_6_7"], comb_8_3=c["at_8_3"], comb_top=c["top"], spectrum_db=V.ltas_diff(ys, game),
                      rolloff99_median=round(float(np.median([rolloff(y, SR) for y in ys]))), lufs_median=round(float(np.median([lufs(y.astype(np.float64), SR) for y in ys])), 1),
                      crest_db_median=round(float(np.median([20 * np.log10(np.abs(y).max() / (np.sqrt(np.mean(y ** 2)) + 1e-12)) for y in ys])), 1))
        print(k, res[k], flush=True)
    json.dump(res, open(os.path.join(OUT, "measures.json"), "w"), indent=1)

def verify(folder=None):
    """independent re-check of the delivered files as they are on disk (or, with a folder, of the installed copies): format, size, peak, words"""
    import pass2_asr
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8"))["lines"]; res = []; bad = 0
    for m in man:
        if folder and m["group"] != "installed": continue
        fn = os.path.join(folder, m["id"] + ".wav") if folder else os.path.join(OUT, m["wav"]); i = sf.info(fn); y, sr = sf.read(fn, dtype="float32")
        heard = pass2_asr.transcribe(y, sr); ok_fmt = (i.samplerate, i.channels, i.subtype, i.format) == (22050, 1, "PCM_16", "WAV")
        r = dict(id=m["id"], file=fn, format_ok=ok_fmt, bytes=os.path.getsize(fn), fits_buffer=os.path.getsize(fn) <= BUFFER, peak_db=round(float(20 * np.log10(np.abs(y).max())), 2),
                 clipped_samples=int((np.abs(y) >= 0.9999).sum()), heard=heard, exact=norm(heard) == norm(m["text"]), same_as_manifest=norm(heard) == norm(m["transcript"]), take=m["take"])
        r["ok"] = ok_fmt and r["clipped_samples"] == 0 and r["peak_db"] <= CEIL_DB + 0.05 and (r["exact"] or m["result"] == "weak") and r["same_as_manifest"] and (r["fits_buffer"] or m["group"] != "installed")
        bad += not r["ok"]; res.append(r)
        if not r["ok"]: print("FAIL", r)
    json.dump(res, open(os.path.join(OUT, "verify_installed.json" if folder else "verify.json"), "w"), indent=1)
    if not folder:                                              # a chosen take that is heard differently the second time is marked fragile; pick() then avoids it
        fr = os.path.join(OUT, "fragile.json"); fragile = json.load(open(fr)) if os.path.isfile(fr) else {}; by = {m["id"]: m for m in man}
        for r in res:
            if not r["exact"] and by[r["id"]]["exact"]: fragile[by[r["id"]]["take"]] = r["heard"]
        json.dump(fragile, open(fr, "w"), indent=1)
    print(len(res), "files checked,", bad, "failed;", sum(r["exact"] for r in res), "heard exactly;", sum(r["fits_buffer"] for r in res), "fit the 126,000-byte buffer")

# ---------------------------------------------------------------- page
CSS = """:root{--bg:#f6f6f4;--fg:#1d1d1b;--mut:#6b6b66;--card:#fff;--line:#deded8;--ok:#2f7a3d;--bad:#a33}
@media (prefers-color-scheme:dark){:root:not([data-theme=light]){--bg:#161615;--fg:#e9e9e4;--mut:#9a9a92;--card:#20201e;--line:#34342f;--ok:#7cc48a;--bad:#e08080}}
:root[data-theme=dark]{--bg:#161615;--fg:#e9e9e4;--mut:#9a9a92;--card:#20201e;--line:#34342f;--ok:#7cc48a;--bad:#e08080}
body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.45 system-ui,sans-serif}
main{max-width:1100px;margin:0 auto;padding:24px 16px}
h1{font-size:22px;margin:0 0 4px}h2{font-size:17px;margin:28px 0 8px}p{color:var(--mut);margin:4px 0 12px}
.row{display:grid;grid-template-columns:minmax(0,1.3fr) minmax(0,1fr) minmax(0,1fr);gap:10px;align-items:start;background:var(--card);border:1px solid var(--line);border-radius:8px;padding:8px 12px;margin:6px 0}
@media (max-width:700px){.row{grid-template-columns:1fr}}
.row b{font-size:14px}.id{font:12px ui-monospace,Consolas,monospace;color:var(--mut);overflow-wrap:anywhere}
.cell{font-size:13px;color:var(--mut)}.cell .lab{display:block;font-size:12px}
.ok{color:var(--ok)}.bad{color:var(--bad)}
.pl{font:13px system-ui;padding:4px 10px;border:1px solid var(--line);border-radius:6px;background:var(--card);color:var(--fg);cursor:pointer;margin:2px 4px 2px 0}.pl.on{background:var(--ok);color:#fff}
#bar{position:sticky;top:0;z-index:5;background:var(--bg);padding:8px 0;border-bottom:1px solid var(--line)}#bar audio{width:100%;height:32px}#now{font-size:13px;color:var(--mut)}"""
JS = """var P=document.getElementById('P'),now=document.getElementById('now'),cur=null,urls={};
function url(f){if(!urls[f]){var b=atob(CLIPS[f]),a=new Uint8Array(b.length);for(var i=0;i<b.length;i++)a[i]=b.charCodeAt(i);urls[f]=URL.createObjectURL(new Blob([a],{type:'audio/wav'}));}return urls[f];}
document.addEventListener('click',function(e){var b=e.target.closest('.pl');if(!b)return;if(cur)cur.classList.remove('on');cur=b;b.classList.add('on');P.src=url(b.dataset.f);now.textContent=b.dataset.f;P.play().catch(function(err){now.textContent=b.dataset.f+': '+err;});});
P.addEventListener('error',function(){now.textContent=(cur?cur.dataset.f:'')+': could not be played (code '+(P.error?P.error.code:'?')+')';});
if(location.hash=='#test'){(async function(){var ok=0,bad=0,ks=Object.keys(CLIPS);for(var k of ks){await new Promise(function(r){var a=new Audio();a.oncanplaythrough=function(){ok++;r();};a.onerror=function(){bad++;r();};a.src=url(k);});}document.body.setAttribute('data-test','ok='+ok+' bad='+bad+' of '+ks.length);document.title='TEST ok='+ok+' bad='+bad;})();}"""

def page():
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8"))["lines"]; clips = {}; esc = html.escape
    def btn(path, key, label):
        if not os.path.isfile(path): return '<span class="bad">missing file</span>'
        clips.setdefault(key, base64.b64encode(open(path, "rb").read()).decode())
        return f'<button class="pl" data-f="{esc(key)}">&#9654; {esc(label)}</button>'
    old_dir = BACKUP if os.path.isdir(BACKUP) else os.path.join(SPEECH, "CABAL")
    def row(m):
        mark = '<span class="ok">heard exactly</span>' if m["exact"] else f'<span class="bad">heard "{esc(m["transcript"].strip())}"</span>'
        if m["homophone"]: mark += f' (written "{esc(m["transcript"].strip())}", the same sound)'
        ck = "" if m["checkpoint"] == 75 and m["variant"] == "p" else (f', checkpoint {m["checkpoint"]}' if m["checkpoint"] != 75 else "") + {"p": "", "g": ", comma text", "f": ", speed 1.1", "h": ", speed 1.2"}[m["variant"]]
        c1 = f'<div class="cell"><span class="lab">Raw take, seed {m["seed"]}{ck}</span>{btn(os.path.join(OUT, m["wav"]), "raw/" + m["id"], "Play raw")}<br>{m["seconds"]:.2f} s, {mark}'
        if m["result"] == "weak": c1 += '<br><span class="bad">Weak: ' + esc("; ".join(m["fails"])) + '</span>'
        for i, a in enumerate(m["alternates"]):
            raw, _ = sf.read(os.path.join(TAKES, a), dtype="float32"); y, _ = deliver(raw, m["text"]); tmp = os.path.join(OUT, "_alt", m["id"] + f"_{i + 1}.wav")
            os.makedirs(os.path.dirname(tmp), exist_ok=True); sf.write(tmp, np.clip(y, -1, 1), SR, subtype="PCM_16")
            s = a[:-4].split("__"); c1 += "<br>" + btn(tmp, f"alt{i + 1}/" + m["id"], f"Other take (checkpoint {s[1][2:]}, seed {s[2][1:]}, {VARNAME[s[3]]})")
        c1 += "</div>"
        if m["group"] == "installed": c2 = f'<div class="cell"><span class="lab">Pass 2 line (finished; in the game before this change)</span>{btn(os.path.join(old_dir, m["id"] + ".wav"), "pass2/" + m["id"], "Play pass 2")}</div>'
        else: c2 = '<div class="cell"><span class="lab">No line exists in the game yet</span></div>'
        return f'<div class="row"><div><b>{esc(m["text"])}</b><div class="id">{esc(m["id"])}</div></div>{c1}{c2}</div>'
    inst = [m for m in man if m["group"] == "installed"]; new = [m for m in man if m["group"] != "installed"]; weak = [m for m in man if m["result"] == "weak"]
    h = [f'<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>CABAL Raw Lines</title><style>{CSS}</style></head><body><main>',
         '<h1>CABAL raw lines (fine-tune v3, no finishing)</h1>',
         '<p>Each line shows the chosen raw take from the fine-tuned model beside the pass 2 line that was in the game. "Raw" means the model\'s output with only a trim of the silence at both ends, '
         'a high-quality sample-rate change to 22,050 Hz, and one volume setting for the whole file. No EQ, no doubling, no compressor, no limiter. '
         'The marks come from a speech recogniser and from measurements. Nobody has listened to these yet.</p>',
         f'<p>{len(man)} lines: {len(inst)} that are in the game and {len(new)} that the new modes still lack (not installed). {len(weak)} are marked weak.</p>',
         '<div id="bar"><audio id="P" controls></audio><div id="now">Press a Play button.</div></div>']
    if weak: h.append("<h2>Weak lines (listen to these first)</h2>"); h += [row(m) for m in weak]
    h.append("<h2>Lines in the game</h2>"); h += [row(m) for m in inst if m["result"] != "weak"]
    h.append("<h2>Lines the new modes still lack (not installed, wording not final)</h2>"); h += [row(m) for m in new if m["result"] != "weak"]
    h.append("</main><script>var CLIPS=" + json.dumps(clips) + ";\n" + JS + "</script></body></html>")
    t = "\n".join(h); open(os.path.join(OUT, "index.html"), "w", encoding="utf-8").write(t)
    print(len(clips), "clips", len(t) // 1024, "KB", t.count('class="pl"'), "buttons")

# ---------------------------------------------------------------- install
TOOL = ("SYNTHETIC: OmniVoice (k2-fsa, Apache-2.0 code) fine-tuned checkpoint of the Tiberian Sun CABAL announcer voice plus separated cutscene lines (cabal_full_v3), inference only; "
        "generated locally at the user's request; RAW delivery, no finishing chain (cabal_cutscenes/cc_raw.py)")
def install():
    man = json.load(open(os.path.join(OUT, "manifest.json"), encoding="utf-8"))["lines"]; todo = [m for m in man if m["installable"]]
    os.makedirs(BACKUP, exist_ok=True); csvp = os.path.join(SPEECH, "lines.csv")
    if not os.path.isfile(os.path.join(BACKUP, "lines.csv")): shutil.copy2(csvp, os.path.join(BACKUP, "lines.csv"))
    for m in todo:                                              # back up first, all of them, before anything is replaced
        src = os.path.join(SPEECH, "CABAL", m["id"] + ".wav"); dst = os.path.join(BACKUP, m["id"] + ".wav")
        if os.path.isfile(src) and not os.path.isfile(dst): shutil.copy2(src, dst)
        assert os.path.isfile(dst) and os.path.getsize(dst) > 44, dst
    rows = list(csv.DictReader(open(csvp, encoding="utf-8"))); cols = list(rows[0].keys()); by = {(r["voice"], r["id"]): r for r in rows}
    for m in todo:
        shutil.copyfile(os.path.join(OUT, m["wav"]), os.path.join(SPEECH, "CABAL", m["id"] + ".wav")); r = by[("CABAL", m["id"])]
        var = VARNAME[m["variant"]]
        r.update(status="generated" if m["result"] != "weak" else "needs redo", duration_s=round(m["seconds"], 2), source_tool=TOOL,
                 settings=(f"checkpoint exp/cabal_full_v3/checkpoint-{m['checkpoint']} (inference only); reference clip ann2 (stitched original announcer lines 00-I022+00-I134+00-I082+00-I068); "
                           f"steps 64, guidance 2.0, t_shift 0.1, pos_temp 5.0, class_temp 0.0, denoise False; library silence-removal/fade/pad off; seed {m['seed']}, {var}; "
                           f"RAW: start and end trim only, soxr VHQ 24000->22050 Hz, one gain of {m['gain_db']} dB (target {TARGET_LUFS} LUFS, peak ceiling {CEIL_DB} dBFS), no EQ, comb, compressor or limiter"),
                 notes=f"ASR '{m['transcript'].strip()}'; {m['lufs']} LUFS; peak {m['peak_db']} dBFS; spectrum distance to the originals {m['spectrum_db']} dB; pass 2 file kept in Speech/{os.path.basename(BACKUP)}",
                 takes=f"{m['takes_scored']} scored, {m['takes_ok']} passed every check", checks="all checks passed" if m["result"] != "weak" else "FAILED: " + "; ".join(m["fails"])[:300])
        r["pass"] = "raw_v3"
    with open(csvp, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, cols); w.writeheader(); w.writerows(rows)
    json.dump(dict(installed=[m["id"] for m in todo], not_installed=[m["id"] for m in man if m["group"] == "installed" and not m["installable"]], backup=BACKUP),
              open(os.path.join(OUT, "install.json"), "w"), indent=1)
    print("installed", len(todo), "backup", BACKUP)

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("stage"); ap.add_argument("--ck", type=int, default=75); ap.add_argument("--variant", default="p")
    ap.add_argument("--ids", default=""); ap.add_argument("--shard", default="")
    a = ap.parse_args()
    if a.stage == "gen": gen(a.ck, a.variant, set(a.ids.split(",")) if a.ids else None)
    elif a.stage == "score": score(a.shard)
    else: {"pick": pick, "page": page, "install": install, "measure": measure, "verify": verify, "verify-installed": lambda: verify(os.path.join(SPEECH, "CABAL")), "lines": lambda: print(len(lines()), "lines")}[a.stage]()

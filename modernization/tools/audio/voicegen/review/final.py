"""Final per-file verdicts from audiocheck.json, gapcheck.json, rawcheck.json."""
import json, os, re, statistics as st
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
A = json.load(open(os.path.join(HERE, "audiocheck.json"))); G = json.load(open(os.path.join(HERE, "gapcheck.json"))); R = json.load(open(os.path.join(HERE, "rawcheck.json")))
F, O, P1 = A["files"], A["orig"], A["pass1"]
pc = lambda xs, q: float(np.percentile(xs, q))
def syll(text):
    n = 0
    for w in re.findall(r"[A-Za-z0-9']+", text.replace("-", " ")):
        u = w.upper()
        if u in ("MCV", "EMP", "GDI"): n += 3; continue
        if u.isdigit(): n += {"10": 1, "20": 2, "30": 2}.get(u, 2); continue
        w = w.lower(); c = len(re.findall(r"[aeiouy]+", w))
        if w.endswith("e") and not w.endswith(("le", "ee")) and c > 1: c -= 1
        if w.endswith("ed") and not w.endswith(("ted", "ded")) and c > 1: c -= 1
        n += max(c, 1)
    return n
MIN = {"period": 0.14, "warning": 0.14, "beat": 0.09, "short": 0.07}
HOMOPHONE = [("textstructure", "techstructure"), ("cloking", "cloaking"), ("ceasefire", "ceasefire"), ("mecbay", "mechbay")]
def nrm(s):
    s = re.sub(r"[^a-z0-9]", "", s.lower()).replace("30", "thirty").replace("10", "ten")
    for a, b in HOMOPHONE: s = s.replace(a, b)
    return s
OR = {}
for v in ("EVA", "CABAL"):
    o = [a for k, a in O.items() if k.startswith(v + "/")]; sh = [a for a in o if 2 <= a["nwords"] <= 7]
    sps = [syll(a["text"]) / a["span"] for a in sh]
    OR[v] = dict(lufs=pc([a["lufs"] for a in o], 50), roll=(min(a["roll99"] for a in o), max(a["roll99"] for a in o)), roll_med=pc([a["roll99"] for a in o], 50), sps=(pc(sps, 2.5), pc(sps, 50), pc(sps, 97.5)),
                 wps=pc([a["wps"] for a in sh], 50), tail=(pc([a["tail_after"] for a in o], 5), pc([a["tail_after"] for a in o], 50)), onset=pc([a["onset"] for a in o], 50), gapmax=pc([a["gap_max"] for a in sh], 50))
    f = [a for k, a in F.items() if k.startswith(v + "/")]; fs = [syll(a["text"]) / a["span"] for a in f]
    p = [a for k, a in P1.items() if k.startswith(v + "/") and "dur" in a]
    print(f"{v}: originals lufs {OR[v]['lufs']:.1f}, roll99 med {OR[v]['roll_med']:.0f} (min {OR[v]['roll'][0]}, max {OR[v]['roll'][1]}), syll/s p2.5 {OR[v]['sps'][0]:.2f} med {OR[v]['sps'][1]:.2f} p97.5 {OR[v]['sps'][2]:.2f}, words/s med {OR[v]['wps']:.2f}, tail p5 {OR[v]['tail'][0]:.3f} med {OR[v]['tail'][1]:.3f}")
    print(f"   pass2: lufs med {st.median(a['lufs'] for a in f):.1f} ({min(a['lufs'] for a in f):.1f}..{max(a['lufs'] for a in f):.1f}), roll99 med {st.median(a['roll99'] for a in f):.0f}, syll/s med {st.median(fs):.2f} ({min(fs):.2f}..{max(fs):.2f}), words/s med {st.median(a['wps'] for a in f):.2f}, onset med {st.median(a['onset'] for a in f):.3f}, tail med {st.median(a['tail_after'] for a in f):.3f} min {min(a['tail_after'] for a in f):.3f}, peak max {max(a['peak'] for a in f):.1f}")
    print(f"   pass1: roll99 med {st.median(a['roll99'] for a in p):.0f}, words/s med {st.median(a['wps'] for a in p):.2f}, onset med {st.median(a['onset'] for a in p):.3f}, tail med {st.median(a['tail_after'] for a in p):.3f}")
# originals' boundary pauses (same method)
for v in ("EVA", "CABAL"):
    o = {k: g for k, g in G["orig"].items() if k.startswith(v + "/")}
    two = [g["bg"].get("1", [0])[0] for g in o.values() if g["nwords"] == 2]
    mx = [max([x[0] for x in g["bg"].values()], default=0.0) for g in o.values()]
    pu = [(k, g["text"], g["bg"].get(str(p), [0])[0]) for k, g in o.items() for p in g["punct"]]
    print(f"{v} originals: {len(o)} lines of 2-7 words; pause between the two words of 2-word lines: median {st.median(two):.3f} p90 {pc(two,90):.3f} max {max(two):.3f} (n={len(two)}); longest word-boundary pause per line: median {st.median(mx):.3f} p90 {pc(mx,90):.3f}; at written punctuation: {[(t, p) for _, t, p in pu]}")
    p1 = {k: g for k, g in G["pass1"].items() if k.startswith(v + "/")}
    if p1:
        d = [(G["files"][k]["bg"].get(str(G["files"][k]["k"]), [0])[0], g["bg"].get(str(G["files"][k]["k"]), [0])[0]) for k, g in p1.items() if k in G["files"] and G["files"][k]["k"]]
        print(f"   same-text retakes ({len(d)}): boundary pause pass1 median {st.median(b for a, b in d):.3f}, pass2 median {st.median(a for a, b in d):.3f}; pass2 longer in {sum(1 for a, b in d if a > b + 0.01)} lines, shorter in {sum(1 for a, b in d if a < b - 0.01)}")
fails, warn = {}, {}
def fail(k, w): fails.setdefault(k, []).append(w)
def note(k, w): warn.setdefault(k, []).append(w)
ptab = []
for k, a in sorted(F.items()):
    v = k.split("/")[0]; w = a["wav"]; g = G["files"].get(k, {}); r = R.get(k)
    if not (w["ch"] == 1 and w["bits"] == 16 and w["rate"] == 22050 and w["fmt"] == 1): fail(k, f"format {w}")
    if a["dur"] > a["max_seconds"] + 0.005: fail(k, f"length {a['dur']} s over {a['max_seconds']} s")
    if a["clipped"]: fail(k, "clipped samples")
    if abs(a["lufs"] - OR[v]["lufs"]) > 1.0: fail(k, f"loudness {a['lufs']} LUFS")
    if not (OR[v]["roll"][0] <= a["roll99"] <= OR[v]["roll"][1]): fail(k, f"roll-off {a['roll99']} Hz outside the originals' range")
    sps = syll(a["text"]) / a["span"]
    if not (OR[v]["sps"][0] <= sps <= OR[v]["sps"][2]): note(k, f"pace {sps:.2f} syllables/s (originals' middle 95 %: {OR[v]['sps'][0]:.2f}-{OR[v]['sps'][2]:.2f})")
    h = a["text"][:1].lower() == "h"
    if a["onset"] > 0.1: fail(k, f"speech starts {a['onset']} s into the file")
    if a["pre35"] >= 0.03 and a["pre_cent"] < 3000 and not h: fail(k, f"breath-like sound before the first word ({a['pre35']} s, {a['pre_cent']} Hz)")
    if a["end20"] > -35 or a["tail_after"] < 0.03: fail(k, f"ends without decay (last 20 ms {a['end20']} dB, {a['tail_after']} s after the last loud frame)")
    if r and "end20" in r and (r["end20"] > -30 or r["tail24"] < 0.03): fail(k, f"raw take runs to the end of the model output (last 20 ms {r['end20']} dB re speech, {float(r['tail24']):.3f} s after the last loud frame)")
    # transcription
    s1, s2, l1 = nrm(a["asr_small_pad"]), nrm(a["asr_small_raw"]), nrm(a["asr_large_pad"]); t = nrm(a["text"])
    small_ok = s1 == t and s2 == t; large_ok = l1 == t
    if a["text"].lower().startswith("warning") and not large_ok and nrm("warning" + a["asr_large_pad"]) == t:
        first = [x for x in g.get("bg", {}).values()] + [x for x in g.get("bg16", {}).values()]
        heard = any("warning" in x[3].lower() for x in first)
        large_ok = heard; a["warning_note"] = heard
        if not heard: note(k, "large-v3 omits 'Warning' on the whole file and on the first phrase")
    if not small_ok and not large_ok: fail(k, f"both recognisers disagree with the text: small.en '{a['asr_small_pad']}' / '{a['asr_small_raw']}', large-v3 '{a['asr_large_pad']}'")
    elif not small_ok: note(k, f"small.en hears '{a['asr_small_pad']}' / unpadded '{a['asr_small_raw']}' (large-v3 agrees with the text)")
    elif not large_ok: note(k, f"large-v3 hears '{a['asr_large_pad']}' (small.en agrees with the text)")
    # pause
    kind = a.get("kind")
    if kind in MIN and a["action"] != "keep":
        b20 = g.get("bg", {}).get(str(a["k"]), [0.0])[0]; b16 = g.get("bg16", {}).get(str(a["k"]), [0.0])[0]; how = "split"
        if b20 == 0:      # gaps the split transcription could not place: accept one that lies near the letter-position of the boundary
            used = {x[1] for x in g.get("bg", {}).values()}; pos = a["speech_on"] + a["frac"] * a["span"]
            c = [g1 - g0 for g0, g1 in g.get("all20", []) if g0 not in used and abs((g0 + g1) / 2 - pos) <= 0.15 * a["span"]]
            if c: b20 = round(max(c), 3); how = "position"
        b16 = max(b16, b20)
        ptab.append((v, kind, k, b20, b16, a["action"], how))
        if b20 < MIN[kind] - 0.015:
            fail(k, f"pause after word {a['k']} ({kind}): {b20:.3f} s at -20 dB ({b16:.3f} s at -16 dB), asked: {a['pause_note'][:44]}; minimum {MIN[kind]}")
        elif b20 < MIN[kind] - 0.005: note(k, f"pause after word {a['k']} ({kind}) {b20:.3f} s, within 15 ms of the {MIN[kind]} s minimum")
        elif kind in ("period", "warning") and b20 < 0.19: note(k, f"pause at the {kind} {b20:.3f} s: at or just above the 0.14 s floor, under the originals' comma pause and the ~{'300' if kind == 'period' else '250'} ms the list asks for")
    elif kind == "even" and a["gap_max"] > 0.16: fail(k, f"even-pacing line has a {a['gap_max']} s gap")
print()
for v in ("EVA", "CABAL"):
    for kind in ("period", "warning", "beat", "short"):
        x = [t[3] for t in ptab if t[0] == v and t[1] == kind]
        if x: print(f"{v} {kind}: n={len(x)} median {st.median(x):.3f} min {min(x):.3f} max {max(x):.3f}; under minimum {MIN[kind]}: {sum(1 for b in x if b < MIN[kind] - 0.005)}; none found: {sum(1 for b in x if b == 0)}")
print(f"\nFAIL {len(fails)} files; pass with notes {len([k for k in warn if k not in fails])}; clean {len(F) - len(set(fails) | set(warn))} of {len(F)}")
for k in sorted(fails):
    print(f"FAIL {k} | {F[k]['text']} | {F[k]['action']}")
    for x in fails[k]: print("     -", x)
    for x in warn.get(k, []): print("     ~", x)
print()
for k in sorted(warn):
    if k in fails: continue
    print(f"NOTE {k} | {F[k]['text']}")
    for x in warn[k]: print("     ~", x)
json.dump({"fails": fails, "notes": warn, "orig": OR, "pauses": ptab}, open(os.path.join(HERE, "final_verdicts.json"), "w"), indent=1)

import csv
with open(os.path.join(HERE, "b21-voice-pass2-review-measurements.csv"), "w", newline="", encoding="utf-8") as f:
    w = csv.writer(f); w.writerow(["voice", "id", "text", "action", "verdict", "reasons", "seconds", "max_seconds", "lufs", "peak_dbfs", "rolloff99_hz", "syllables_per_s", "onset_s", "sound_before_onset_s", "tail_after_last_loud_s", "last20ms_db_re_speech", "pause_kind", "after_word", "pause_s_at_-20dB", "pause_s_at_-16dB", "small_en", "small_en_unpadded", "large_v3"])
    pt = {t[2]: t for t in ptab}
    for k, a in sorted(F.items()):
        v, vid = k.split("/"); t = pt.get(k)
        w.writerow([v, vid, a["text"], a["action"], "FAIL" if k in fails else ("note" if k in warn else "ok"), " || ".join(fails.get(k, []) + ["(note) " + x for x in warn.get(k, [])]), a["dur"], a["max_seconds"], a["lufs"], a["peak"], a["roll99"], round(syll(a["text"]) / a["span"], 2),
                    a["onset"], a["pre35"], a["tail_after"], a["end20"], a.get("kind") or "", a.get("k") or "", t[3] if t else "", t[4] if t else "", a["asr_small_pad"], a["asr_small_raw"], a["asr_large_pad"]])

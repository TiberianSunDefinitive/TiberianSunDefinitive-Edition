"""Registers the generated Firestorm selection-screen briefings in Speech/lines.csv (one row per installed FSMAP_*.wav) and
checks every file by properties only (nothing is played): mono, 16-bit PCM, 22050 Hz, length, peak. Run: py -I register_lines.py
Existing rows are kept; a backup lines.csv.bak-2026-11-27-fsmaps is written first."""
import csv, importlib.util, os, shutil, wave, array

SUN = r"C:\Westwood\SUN"; SP = os.path.join(SUN, "Speech"); HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("briefings", os.path.join(HERE, "briefings.py")); B = importlib.util.module_from_spec(spec); spec.loader.exec_module(B)
TOOL = ("SYNTHETIC: OmniVoice (k2-fsa, Apache-2.0 code) fine-tuned checkpoint of the Tiberian Sun EVA/CABAL announcer voices, inference only; "
        "generated locally; modernization/tools/fsmaps/fsmap_voice.py (sentence by sentence, raw delivery as eva_raw.py / cc_raw.py)")
csvp = os.path.join(SP, "lines.csv"); bak = csvp + ".bak-2026-11-27-fsmaps"
rows = list(csv.DictReader(open(csvp, encoding="utf-8"))); cols = list(rows[0].keys()); have = {(r["voice"], r["id"]) for r in rows}
if not os.path.isfile(bak): shutil.copy2(csvp, bak)
added = 0
for label, voice, text in B.BRIEFINGS:
    if not voice: continue
    vid = "FSMAP_" + label[2:]; fn = os.path.join(SP, voice, vid + ".wav")
    if not os.path.isfile(fn): print("MISSING", fn); continue
    w = wave.open(fn); ok = (w.getframerate(), w.getnchannels(), w.getsampwidth()) == (22050, 1, 2)
    n = w.getnframes(); data = array.array("h"); data.frombytes(w.readframes(n)); w.close()
    peak = max(abs(x) for x in data) / 32768.0
    print(vid, voice, "format ok" if ok else "FORMAT BAD", round(n / 22050, 2), "s peak", round(peak, 3))
    if (voice, vid) in have: continue
    r = {c: "" for c in cols}
    r.update(id=vid, voice=voice, text=text, status="generated", duration_s=round(n / 22050, 2), source_tool=TOOL,
             settings="pass 2 settings; EVA ckpt eva_full_v2/200 ref ann; CABAL ckpt cabal_full_v3/75 ref ann2; 0.40 s between sentences",
             notes="Firestorm mission-selection briefing (streamed by the map screen, not a VOX id); verified by transcription and file properties only",
             pass_="fsmaps")
    r["pass"] = "fsmaps"; r.pop("pass_", None); r["checks"] = "each sentence transcribed exactly, no silence over 0.5 s, not truncated"
    rows.append(r); added += 1
with open(csvp, "w", newline="", encoding="utf-8") as f:
    wr = csv.DictWriter(f, cols); wr.writeheader(); wr.writerows(rows)
print("added", added)

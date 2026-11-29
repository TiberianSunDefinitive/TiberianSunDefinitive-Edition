r"""Builds Captions\en\speech.csv, the text the announcer captions show.

Usage:
  Reference\OmniVoice\.venv\Scripts\python.exe -I build_speech_captions.py [out.csv]

Sources, in this order (a later one replaces an earlier one for the same stem and voice set):
  1. Reference\Voices\all_transcripts.csv: Whisper small.en output for the original lines. Machine
     text; it is proofread through speech_corrections.csv below, never shipped as it stands.
  2. speech_corrections.csv (beside this script): stem, voice (EVA, CABAL, BOTH or ANY), the proofread
     text and why. Every correction was checked against the VOX table's wording and the game's story.
  3. Speech\lines.csv: the text of the new lines, whose id is a VOX_ name. The Speech[] table in
     OpenTS-src\code\vox.cpp maps the name to the stem the game asks for.

Output columns: stem, voice (EVA, CABAL or ANY for lines neither announcer speaks), speaker, text.
The key is (stem, voice set) because EVA and CABAL can word the same line differently. The report
printed at the end lists the stems that have no text and the VOX names that have no stem.
"""
import csv
import os
import re
import sys

ROOT = r"C:\Westwood\SUN"
TRANSCRIPTS = os.path.join(ROOT, "Reference", "Voices", "all_transcripts.csv")
LINES = os.path.join(ROOT, "Speech", "lines.csv")
VOX = os.path.join(ROOT, "OpenTS-src", "code", "vox.cpp")
HERE = os.path.dirname(os.path.abspath(__file__))
CORRECTIONS = os.path.join(HERE, "speech_corrections.csv")
DEFAULT_OUT = os.path.join(ROOT, "Captions", "en", "speech.csv")

FOLDER_VOICE = {"EVA": ("EVA", "EVA"), "CABAL": ("CABAL", "CABAL"), "RANDOM INFANTRY": ("ANY", "")}


def read_vox_table():
    """Returns (stems in table order, {VOX name: stem})."""
    source = open(VOX, encoding="utf-8", errors="replace").read()
    start = source.index("char const * Speech[VOX_COUNT]")
    end = source.index("};", start)
    stems = []
    names = {}
    for stem, name in re.findall(r'"([0-9]{2}-[A-Z][0-9]{3})",\s*//+\s*(VOX_\w+)', source[start:end]):
        stems.append(stem)
        names.setdefault(name, stem)
    return stems, names


def tidy(text):
    text = re.sub(r"\s+", " ", text).strip()
    # The AI's name is always capitals in the game's text; the recogniser writes Cabal.
    return re.sub(r"(?<![A-Za-z])Cabal(?![A-Za-z])", "CABAL", text)


def main():
    out_path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_OUT
    stems, names = read_vox_table()
    table = {}

    for row in csv.DictReader(open(TRANSCRIPTS, encoding="utf-8-sig")):
        voice, speaker = FOLDER_VOICE[row["folder"]]
        text = tidy(row["text"])
        if text:
            table[(row["id"], voice)] = (speaker, text)

    corrected = 0
    for row in csv.DictReader(open(CORRECTIONS, encoding="utf-8-sig")):
        stem, voice, text = row["stem"].strip(), row["voice"].strip().upper(), tidy(row["text"])
        targets = ["EVA", "CABAL"] if voice == "BOTH" else [voice]
        for target in targets:
            if target in ("EVA", "CABAL") and (stem, target) not in table:
                continue
            speaker = target if target in ("EVA", "CABAL") else ""
            if table.get((stem, target)) != (speaker, text):
                corrected += 1
            table[(stem, target)] = (speaker, text)

    unmapped = []
    for row in csv.DictReader(open(LINES, encoding="utf-8-sig")):
        stem = names.get(row["id"])
        if stem is None:
            unmapped.append("%s (%s)" % (row["id"], row["voice"]))
            continue
        table[(stem, row["voice"].upper())] = (row["voice"].upper(), tidy(row["text"]))

    order = {"EVA": 0, "CABAL": 1, "ANY": 2}
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle, lineterminator="\n")
        writer.writerow(["stem", "voice", "speaker", "text"])
        for (stem, voice), (speaker, text) in sorted(table.items(), key=lambda item: (item[0][0], order[item[0][1]])):
            writer.writerow([stem, voice, speaker, text])

    have = {stem for stem, _ in table}
    missing = sorted(set(stems) - have)
    print("rows", len(table), "stems with text", len(have & set(stems)), "of", len(set(stems)))
    print("corrections that changed the machine text:", corrected)
    print("stems with no text:", " ".join(missing) if missing else "none")
    print("VOX names in lines.csv with no stem in vox.cpp:", ", ".join(unmapped) if unmapped else "none")


if __name__ == "__main__":
    main()

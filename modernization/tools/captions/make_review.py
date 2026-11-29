"""Write _from_game/REVIEW.md (beside this tool) from _work/review.json (made by build_vtt.py) and print the counts."""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *


def cell(s):
    return s.replace("|", "\\|")


rev = json.load(open(os.path.join(WORK, "review.json"), encoding="utf-8"))
nospeech = json.load(open(os.path.join(WORK, "nospeech.json"), encoding="utf-8"))
by = {}
for r in rev:
    by.setdefault(r["movie"], []).append(r)
lines = [
    "# Caption review list",
    "",
    "Every cue the proofreader was not sure about, with its start time (hh:mm:ss.mmm) in the movie.",
    "Each entry says what is doubtful. A cue is listed when a word or name could not be confirmed by",
    "re-transcribing with different models and settings, when the speaker is inferred from the scene",
    "rather than heard, or when a sound tag was added from the audio level alone. Lines that could",
    "not be understood at all are listed as *not captioned*; they have no cue in the file.",
    "",
    "Cues that are not listed were heard the same way in at least two passes and read correctly in",
    "context (names checked against the mission briefings and the other movies). A person who knows",
    "the movies should still watch each one once.",
    "",
    "Speaker names in the `<v Name>` tags are inferred from the story. Where the voice could not be",
    "tied to a character the tag is left out or generic (Anchor, Soldier, Crowd).",
    "",
    "Entries marked *second review* come from an independent check of 27 movies (INTR0, INTR1, EVA,",
    "GDI_M02, GDI_M05, GDI_M07, GDI_M09A, GDI_M09C, GDIM09CW, GDIM09D1, GDI_FINL, NOD06ABW,",
    "NOD_M02, NOD_M05, NOD_M08, NOD_M12, NOD_FINL, FSGDIINT, FSGDIFNL, FSGDIM05-08, FSNODM01,",
    "FSNODM02, FSNODM04, FSNODFNL) and spot checks in others. The first drafts were decoded with a",
    "prompt listing the game's names, which can make a model write a name it did not hear, so the",
    "check re-transcribed without any prompt, with large-v3 and distil-large-v3, on plain and",
    "band-passed audio, greedy and sampled. Doubtful words were then settled by forced scoring: each",
    "candidate reading was aligned to the same audio window and its token log-probabilities summed",
    "on both models. A large margin moved the text and a near tie kept it. Three entries (\"Very",
    "well, CABAL\", \"ion particle\", \"Nod remains\") follow the story against a small score margin;",
    "their notes say so. The",
    "31 no-speech movies were re-run the same way and gave only the usual invented phrases (\"Thanks",
    "for watching\", subtitle credits), so they stay without a file. This is still not listening.",
    "",
    f"**{len(rev)} entries in {len(by)} movies.**  Movies with no speech and therefore no file: {len(nospeech)}.",
    "",
]
for n in sorted(by):
    lines += [f"## {n}", "", "| Time | Speaker | Cue text | Doubt |", "| --- | --- | --- | --- |"]
    for r in sorted(by[n], key=lambda r: r["time"]):
        lines.append(f"| {r['time']} | {cell(r['speaker'] or '')} | {cell(r['text'])} | {cell(r['note'])} |")
    lines.append("")
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "_from_game", "REVIEW.md"), "w", encoding="utf-8", newline="\n").write("\n".join(lines))
print(len(rev), "entries", len(by), "movies")

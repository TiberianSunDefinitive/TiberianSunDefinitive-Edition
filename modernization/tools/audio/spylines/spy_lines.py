"""spyline-5602: the spy theft lines reworded at the owner's word (2026-12-15): "Credits stolen." for the victim and
"Enemy credits stolen." for the thief, in CABAL's and EVA's voice. Same models, settings, delivery and checks as
../defeatline/defeat_lines.py, which does the work; only the lines and the folders differ. Nothing is played.
Run with the OmniVoice venv and -I:  spy_lines.py   (gen, score, more, pick)
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "defeatline"))
import defeat_lines as d
d.LINES = [("VOX_SPY_FUNDS_STOLEN", -1, -1, "", "Credits stolen."), ("VOX_SPY_FUNDS_ACQUIRED", -1, -1, "", "Enemy credits stolen.")]
d.TEXT = {s: t for s, _, _, _, t in d.LINES}; d.EXTRA = {}
d.SCR = os.path.join(d.WORK, "_scratch", "spyline-5602"); d.OUT = os.path.join(d.DIST, "_build", "spyline-5602")
os.makedirs(d.SCR, exist_ok=True); os.makedirs(d.OUT, exist_ok=True)
if __name__ == "__main__":
    v = ["CABAL", "EVA"]; d.gen(v); d.score(v); d.more(v); d.pick(v)

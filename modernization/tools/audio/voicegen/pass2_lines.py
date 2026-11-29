"""Pass 2 line list: reads voice-lines-pass2.csv and derives, per row, the generation texts and the pause specification.
Pause conventions (checked by experiment, see b21 note): OmniVoice has no pause tag. A pause comes from punctuation in the text (comma/semicolon/period/ellipsis each count as one
punctuation character in the model's duration estimate and bias where it places silence) and from `speed` (slower = longer natural gaps). There is no way to ask for a gap length,
so gaps are MEASURED on every take and the take whose gap falls in the target window (set from the originals' cadence) is kept."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import csv, os, re
PASS2 = (_SUN_DEV.replace("/", "\\") + '\\modernization\\docs\\_triage\\voice-lines-pass2.csv')

# target windows (seconds) for the boundary gap, measured at -20 dB re the 95th-percentile frame.  Originals: word-to-word dips 0.06-0.12 s, after a comma or period 0.19-0.27 s (median).
WIN = {"period": (0.14, 0.50), "warning": (0.14, 0.50), "beat": (0.09, 0.35), "short": (0.07, 0.30), "none": (0.0, 0.16)}

# documented pronunciation control (README "Pronunciation control (English)"): a word written as its CMU phones in brackets. Used as extra text variants when the plain spelling is misread.
PRON = {"hill": "[HH IH1 L]", "tiberium": "[T AY0 B IH1 R IY0 AH0 M]", "armory": "[AA1 R M ER0 IY0]", "mech": "[M EH1 K]", "hovel": "[HH AH1 V AH0 L]", "array": "[ER0 EY1]",
        "nod": "[N AA1 D]", "emp": "[IY1 EH1 M P IY1]", "mcv": "[EH1 M] [S IY1] [V IY1]", "gdi": "[JH IY1] [D IY1] [AY1]", "cloaking": "[K L OW1 K IH0 NG]", "chemical": "[K EH1 M IH0 K AH0 L]",
        "ion": "[AY1 AH0 N]", "funds": "[F AH1 N D Z]", "radar": "[R EY1 D AA2 R]", "garrison": "[G EH1 R AH0 S AH0 N]", "hospital": "[HH AA1 S P IH0 T AH0 L]", "hunter-seeker": "[HH AH1 N T ER0] [S IY1 K ER0]"}
ACR = {"mcv": "M. C. V.", "emp": "E. M. P.", "gdi": "G. D. I."}     # spelled-out letters (extra variants, tried when the plain spelling is misread)
def acr_variant(t):
    out = t
    for w, ph in ACR.items(): out = re.sub(r"(?<![\w\[])" + w + r"(?![\w\]])", ph, out, flags=re.I)
    return out if out != t else None

def pron_variant(t):
    out = t; hit = False
    for w, ph in PRON.items():
        new = re.sub(r"(?<![\w\[])" + re.escape(w) + r"(?![\w\]])", ph, out, flags=re.I)
        if new != out: out = new; hit = True
    return out if hit else None

def _words(s): return re.findall(r"[A-Za-z0-9']+(?:-[A-Za-z0-9']+)*", s)

def parse_row(r):
    text = r["text"].strip(); note = r["pause_notes"].strip().lower(); w = _words(text)
    kind, k = "none", None
    m = re.search(r"[A-Za-z0-9][.:](?=\s+[A-Za-z0-9])", text)
    if "even pacing" in note: kind = "none"
    elif m:
        k = len(_words(text[:m.end()])); kind = "warning" if (text[m.end() - 1] == ":" or "250" in note) else "period"
    else:
        mm = re.search(r"beat after '([^']+)'", note)
        if mm:
            k = len(_words(mm.group(1))); kind = "short" if "short beat" in note else "beat"
    variants = [text]
    if k and k < len(w) and not m:   # insert a comma after the k-th word (the pass-2 editor's own 'gen text')
        out = []; n = 0
        for tok in re.split(r"(\s+)", text):
            out.append(tok)
            if tok.strip() and re.search(r"[A-Za-z0-9]", tok) and not tok.isspace():
                n += 1
                if n == k and not tok.endswith((",", ".", ":", ";")): out[-1] = tok + ","
        variants = ["".join(out), text]
    elif k and m:
        variants = [text, text.replace(". ", "; ", 1).replace(": ", ": ", 1)] if kind == "period" else [text]
    alt = [x for x in [acr_variant(v) for v in variants] + [pron_variant(v) for v in variants] if x]; alt = list(dict.fromkeys(alt))
    # expected position of the boundary as a fraction of the letters
    frac = None
    if k and k < len(w):
        pre = sum(len(x.replace("-", "")) for x in w[:k]); frac = pre / sum(len(x.replace("-", "")) for x in w)
    return dict(kind=kind, k=k, frac=frac, win=WIN[kind], variants=variants, alt=alt)

def split_pieces(text, k):
    """text split after the k-th word: ('Capital siege.', 'Destroy all enemy forces.'); each piece closed with a period (used by the stitched fallback)."""
    toks = re.split(r"(\s+)", text.strip()); n = 0; cut = None
    for i, t in enumerate(toks):
        if t.strip() and re.search(r"[A-Za-z0-9]", t):
            n += 1
            if n == k: cut = i; break
    a = "".join(toks[:cut + 1]).strip().rstrip(",;:."); b = "".join(toks[cut + 1:]).strip()
    cap = lambda x: x[:1].upper() + x[1:]
    return cap(a) + ".", cap(b)

def load(actions=("retake", "reword", "new")):
    rows = []
    for r in csv.DictReader(open(PASS2, encoding="utf-8-sig")):
        if r["action"] not in actions: continue
        r["max_seconds"] = float(r["max_seconds"]); r.update(parse_row(r)); rows.append(r)
    return rows

if __name__ == "__main__":
    for r in load():
        print(f"{r['voice']:5} {r['vox_id']:34} {r['kind']:8} k={r['k']} frac={r['frac'] and round(r['frac'],2)} {r['win']} {r['variants']}")

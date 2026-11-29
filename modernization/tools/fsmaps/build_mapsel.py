"""Writes the loose MAPSEL01.INI in the game folder: the stock Firestorm file (the EXPAND01.MIX copy, read through the ini dump in
tools\mix\ini) with each mission's Description= pointed at its new short briefing and VoiceOver= at its loose voice file.
The MIX file is untouched; a file on disk wins over the MIX. Run: py -I build_mapsel.py [--check]"""
import os, re, sys, importlib.util
HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("briefings", os.path.join(HERE, "briefings.py")); B = importlib.util.module_from_spec(spec); spec.loader.exec_module(B)
SRC = os.path.join(HERE, "..", "mix", "ini", "EXPAND01.MIX__14A5FD47.txt")
OUT = "C:/Westwood/SUN/MAPSEL01.INI"

def wrap(text, width=68):
    words, lines, cur = text.split(), [], ""
    for w in words:
        if cur and len(cur) + 1 + len(w) > width: lines.append(cur); cur = w
        else: cur = (cur + " " + w).strip()
    return lines + [cur]

def build():
    src = open(SRC, "rb").read().decode("latin-1").replace("\r\n", "\n")
    by = {l: (s, t) for l, s, t in B.BRIEFINGS}
    out, section = [], None
    for line in src.split("\n"):
        m = re.match(r"\[(\w+)\]", line)
        if m: section = m.group(1)
        out.append(line)
        if section in by and line.startswith("Description="):
            out[-1] = "Description=FSMAPBRIEF_" + section[2:]
            if by[section][0]:
                out.append("VoiceOver=" + B.wav_path(section, by[section][0]))
    out.append("\n;****************************************************************************")
    out.append("; Selection-screen briefings (OpenTS Definitive). GDI lines are read by EVA, Nod lines 2 to 4 by CABAL, Nod lines 7 to 9 by EVA.")
    out.append("; Nod missions 5 and 6 have text and no voice (CABAL has just turned on Nod; the owner chose no voice for 6).")
    out.append(";****************************************************************************")
    for l, s, t in B.BRIEFINGS:
        out.append("\n[FSMAPBRIEF_%s]" % l[2:])
        out += ["%d=%s" % (i + 1, ln) for i, ln in enumerate(wrap(t))]
    return "\r\n".join(out) + "\r\n"

if __name__ == "__main__":
    text = build()
    if "--check" in sys.argv:
        for l, s, t in B.BRIEFINGS:
            n = len(re.findall(r"[.!?](?: |$)", t)); assert 2 <= n <= 4 and len(t) <= 450, (l, n, len(t))
        print("briefings ok", len(B.BRIEFINGS))
    else:
        open(OUT, "wb").write(text.encode("latin-1")); print("wrote", OUT)

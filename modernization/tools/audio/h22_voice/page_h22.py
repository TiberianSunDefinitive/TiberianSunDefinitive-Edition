"""Builds modernization/audio_library/cabal_raw_v3/h22_new_lines.html: the 49 h22 lines as installed, CABAL and EVA side by side,
with the cabal_raw_v3 page's style and embedded-audio player (open with #test to check that every clip decodes)."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import base64, html, json, os, sys, wave
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(os.path.dirname(HERE), "cabal_cutscenes"))
from lines_h22 import ROWS
from cc_raw import CSS, JS
SPEECH = r"C:\Westwood\SUN\Speech"; OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\audio_library\\cabal_raw_v3\\h22_new_lines.html')
eva = json.load(open(os.path.join(SPEECH, "_work", "h22_eva", "final.json")))
esc = html.escape; clips = {}
def btn(voice, vid):
    p = os.path.join(SPEECH, voice, vid + ".wav")
    if not os.path.isfile(p): return '<span class="bad">not installed</span>', ""
    key = voice + "/" + vid; clips[key] = base64.b64encode(open(p, "rb").read()).decode()
    w = wave.open(p); s = w.getnframes() / w.getframerate(); w.close()
    return f'<button class="pl" data-f="{esc(key)}">&#9654; Play {voice}</button>', f"{s:.2f} s"
h = [f'<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>New Announcer Lines</title><style>{CSS}</style></head><body><main>',
     '<h1>New announcer lines (h22), CABAL and EVA</h1>',
     '<p>The 49 lines installed for the new modes and announcements, as the game will play them. CABAL is the raw fine-tune take (no finishing), as you chose. '
     'EVA is made the way the other generated EVA lines were (pass 2 finishing chain, -20.9 LUFS), so it matches them. Nod hears CABAL; every other side hears EVA. '
     'The engine does not speak these yet: another lane wires the ids. The marks come from a speech recogniser and from measurements. Nobody has listened.</p>',
     '<div id="bar"><audio id="P" controls></audio><div id="now">Press a Play button.</div></div>']
for take, vid, text, stem in ROWS:
    cb, cs = btn("CABAL", vid); eb, es = btn("EVA", vid); e = eva.get(vid, {})
    st = e.get("status", "not made"); cls = "ok" if st.startswith("passed") else "bad"
    h.append(f'<div class="row"><div><b>{esc(text)}</b><div class="id">{esc(vid)} &middot; {stem}</div></div>'
             f'<div class="cell"><span class="lab">CABAL, raw take {esc(take)}</span>{cb}<br>{cs}</div>'
             f'<div class="cell"><span class="lab">EVA, pass 2 finish</span>{eb}<br>{es}, <span class="{cls}">{esc(st)}</span>'
             + (f'<br>heard "{esc(e["checks"]["asr"])}"' if e else "") + '</div></div>')
h.append("</main><script>var CLIPS=" + json.dumps(clips) + ";\n" + JS + "</script></body></html>")
t = "\n".join(h); open(OUT, "w", encoding="utf-8").write(t)
print(len(clips), "clips", len(t) // 1024, "KB", t.count('class="pl"'), "buttons")

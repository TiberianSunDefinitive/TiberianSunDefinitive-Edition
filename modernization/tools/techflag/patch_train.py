import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
p = (_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code\\techno.cpp')
raw = open(p, 'rb').read()
crlf = b'\r\n' in raw
s = raw.decode('latin-1').replace('\r\n', '\n')
old = "\t\t\tint pick = civ_colors[(Fetch_ID() * 4) % 11];\n"
new = """\t\t\t/*
\t\t\t**\tEvery car of a train is painted like its locomotive, so the colour comes from the head of
\t\t\t**\tthe chain (the car that nothing else is following).
\t\t\t*/
\t\t\tint colorid = Fetch_ID();
\t\t\tif (((UnitClass *)this)->Class->IsTrain) {
\t\t\t\tUnitClass * head = (UnitClass *)this;
\t\t\t\tfor (int hops = 0; hops < Units.Count(); hops++) {
\t\t\t\t\tUnitClass * prev = NULL;
\t\t\t\t\tfor (int i = 0; i < Units.Count(); i++) {
\t\t\t\t\t\tif (Units[i]->FollowingMe == head) {
\t\t\t\t\t\t\tprev = Units[i];
\t\t\t\t\t\t\tbreak;
\t\t\t\t\t\t}
\t\t\t\t\t}
\t\t\t\t\tif (prev == NULL) break;
\t\t\t\t\thead = prev;
\t\t\t\t}
\t\t\t\tcolorid = head->Fetch_ID();
\t\t\t}
\t\t\tint pick = civ_colors[(colorid * 4) % 11];
"""
assert s.count(old) == 1
s = s.replace(old, new)
open(p, 'wb').write((s.replace('\n', '\r\n') if crlf else s).encode('latin-1'))
print('ok')

# Cuts the v2 HUD's own drawing code out of hud.cpp into _gen/hudparts.inc, so the preview draws
# with the functions the game runs. Run by build.ps1.
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, sys

CODE = (_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code')
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "_gen")
os.makedirs(OUT, exist_ok=True)
lines = open(os.path.join(CODE, "hud.cpp"), encoding="utf-8", errors="replace").read().split("\n")


def function(signature):
    for start, line in enumerate(lines):
        if line and not line[0].isspace() and line.startswith(signature) and not line.rstrip().endswith(";"):
            end = start
            while lines[end] != "}":
                end += 1
            return lines[start:end + 1]
    sys.exit("not found: " + signature)


def span(first, last):
    a = next(i for i, l in enumerate(lines) if l.startswith(first))
    b = next(i for i, l in enumerate(lines) if l.startswith(last) and i >= a)
    return lines[a:b + 1]


parts = [
    span("std::mutex _CameoNameLock;", "size_t const HD_CAMEO_BUDGET"),
    function("void Hud_Note_Shape_Name("),
    function("bool Load_Hd_Cameo("),
    function("void Draw_Cameo("),
    function("void Blit_Cameo("),
    span("enum HudGlyphType {", "};"),
    span("char const * const _GlyphData[GLYPH_COUNT]", "};"),
    ["HudGlyphStruct _Glyphs[GLYPH_COUNT];"],
    span("short const _TraceWrench", "short const * const _TraceTabs"),
    function("void Parse_Glyph("),
    function("void Draw_Trace("),
    function("void Draw_Glyph("),
    function("float Fit_Size("),
    function("float Digit_Cell("),
    function("float Number_Width("),
    function("float Number("),
    function("float Fit_Number("),
    function("float Marquee_Shift("),
    function("std::string Ellipsis("),
    function("void Paint_Brand_Spectator("),
    function("void Paint_Off("),
    function("void Paint_Brand("),
    function("void Paint_Clock("),
    function("void Draw_Bolt("),
    function("void Draw_Storage("),
    function("void Paint_Credits("),
    function("void Paint_Power("),
    function("void Paint_Radar_Head("),
    function("void Paint_Tab("),
    function("void Paint_Card("),
    function("void Paint_Queue("),
    function("void Paint_Pager("),
    span("struct HudWatchRowStruct", "float const HUD_WATCH_GAP"),
    function("float House_Bar_Cell("),
    function("void Paint_House_List("),
    function("void Paint_House_Bar("),
]
with open(os.path.join(OUT, "hudparts.inc"), "w", encoding="utf-8", newline="\n") as f:
    for part in parts:
        f.write("\n".join(part) + "\n\n\n")
print("ok", len(parts))

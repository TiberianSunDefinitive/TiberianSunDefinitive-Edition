# Writes _gen/*.inc holding the real engine functions the shell screens need, cut out of the
# engine sources by name so the tool draws with the code the game runs.
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, re, sys

CODE = (_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code')
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "_gen")
os.makedirs(OUT, exist_ok=True)


def lines_of(name):
    with open(os.path.join(CODE, name), encoding="utf-8", errors="replace") as f:
        return f.read().split("\n")


def function(lines, signature):
    for start, line in enumerate(lines):
        if line and not line[0].isspace() and signature in line and not line.rstrip().endswith(";"):
            end = start
            while lines[end] != "}":
                end += 1
            return lines[start:end + 1]
    sys.exit("not found: " + signature)


def span(lines, first, last):
    a = next(i for i, l in enumerate(lines) if first in l)
    b = next(i for i, l in enumerate(lines) if last in l and i >= a)
    return lines[a:b + 1]


def write(name, parts):
    with open(os.path.join(OUT, name), "w", encoding="utf-8", newline="\n") as f:
        for part in parts:
            f.write("\n".join(part) + "\n\n\n")


screen = lines_of("shellscreen.cpp")
write("widgets.inc", [function(screen, s) for s in (
    "std::string Shell_Upper(", "std::string Shell_From_Ansi(", "std::vector<std::string> Shell_Wrap(",
    "ShellScreenClass::ShellScreenClass(", "void ShellScreenClass::Hit(", "void ShellScreenClass::Header(",
    "void ShellScreenClass::Panel(", "float ShellScreenClass::Panel_Head(", "void ShellScreenClass::Button(",
    "void ShellScreenClass::Cycler(", "void ShellScreenClass::Icon(", "std::string ShellScreenClass::Fit(",
    "float ShellScreenClass::Marquee(")])

missions = lines_of("shellmissions.cpp")
write("medal.inc", [function(missions, s) for s in ("unsigned Shell_Rank_Color(", "void Shell_Draw_Medal(")])

ach = lines_of("achievements.cpp")
write("achdata.inc", [span(ach, "char const * const CategoryKeys", "char const * const TierKeys")] +
      [function(ach, s) for s in ("std::string Trim(", "std::string Upper(", "std::vector<std::string> Split(", "bool Is_Yes(",
       "int Parse_Key(", "int Parse_Int(", "bool Is_Date(", "void Load_Catalog(", "void Reset_State(", "void Load_State(")])
write("achapi.inc", [function(ach, s) for s in (
    "std::string AchievementDefType::Condition(", "AchievementDefType const * Achievements_Def(", "AchievementProgressType Achievements_Progress(",
    "int Achievements_Unlocked_Count(", "int Achievements_Category_Count(", "int Achievements_Tier_Count(",
    "char const * Achievements_Category_Name(", "char const * Achievements_Category_Short(", "char const * Achievements_Tier_Name(")])
print("extracted")

menu = lines_of("shellmenu.cpp")
write("brand.inc", [function(menu, s) for s in ("void Draw_Brand(", "void Shell_Draw_Brand(", "bool Shell_Logo_Speaking(",
                                                "void Shell_Draw_EVA_Tile(", "void Shell_Draw_Version(")])

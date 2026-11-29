"""Options screen layout schematic.

The options screen (OptionsScreenClass, code/shellsetup.cpp) lives in an anonymous namespace
inside a 5000-line file that needs the whole engine (Options, Session, Theme, Map, Cheats and the
CnCNet client), so it cannot be constructed in a small console tool. This script reads the
screen's source instead: it extracts every page, group and row from OptionsScreenClass::Render,
Draw_Access_Group and the Accessibility tables, applies the same layout arithmetic the code
uses (group height 94 + 100 x rows, rows 100 high, the next group 56 below the end of the rows
on the pages that stack by hand, the Accessibility table's 40 gap), and redraws each page in the
3840 x 2160 design space at half size with the text measured in the shell's real fonts
(Michroma, IBM Plex Mono from C:/Westwood/SUN/Fonts; Segoe UI from Windows, the shell's body font).

Usage: py -I options_layout.py <shellsetup.cpp> <tag> <outdir> ["Row label=sample value" ...]
Writes <outdir>/<tag>_<PAGE>.png, <tag>_inventory.md, <tag>_arithmetic.md, <tag>_report.txt.
It is a schematic: shapes and text positions follow the code, antialiasing and exact glyph
rendering are PIL's, not GDI+'s.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os
import re
import sys

from PIL import Image, ImageDraw, ImageFont

FONT_DIR = r"C:/Westwood/SUN/Fonts"
WIN_FONTS = r"C:/Windows/Fonts"
F_DISPLAY = os.path.join(FONT_DIR, "Michroma-Regular.ttf")
F_MONO = os.path.join(FONT_DIR, "IBMPlexMono-SemiBold.ttf")
F_BODY = os.path.join(WIN_FONTS, "segoeui.ttf")
F_BODYB = os.path.join(WIN_FONTS, "seguisb.ttf")

BLACK, PANEL, PANEL2 = 0x050607, 0x0A0C0E, 0x14171B
RULE, RULE2, MUTED, SOFT, WHITE = 0x2A2E34, 0x3A3F46, 0x8F98A3, 0xC4CAD1, 0xECEEF0
GREEN, AMBER, RED, BLUE = 0x3FBF7F, 0xE8A33D, 0xE0403A, 0x5B95F5
COLORS = {"SHELL_GREEN": GREEN, "SHELL_AMBER": AMBER, "SHELL_RED": RED, "SHELL_BLUE": BLUE, "SHELL_WHITE": WHITE}

DESIGN_W, DESIGN_H = 3840, 2160
MARGIN, CONTENT_W, BODY_Y, FOOT_Y, FOOT_H = 160.0, 3520.0, 340.0, 1940.0, 112.0
BODY_BOTTOM = FOOT_Y - 20.0
CW = (CONTENT_W - 640.0 - 24.0) / 2.0
CX = MARGIN + 640.0
C2 = CX + CW + 24.0
ROW = 100.0
S = 0.5

PAGES = ["GAME", "VIDEO", "AUDIO", "INTERFACE", "CONTROLS", "ACCESS", "ONLINE"]
PAGE_NAMES = {"GAME": "GAME", "VIDEO": "VIDEO", "AUDIO": "AUDIO", "INTERFACE": "INTERFACE",
              "CONTROLS": "CONTROLS", "ACCESS": "ACCESSIBILITY", "ONLINE": "ONLINE"}

# Setting -> SUN.INI [Section] Key, for the inventory. Row labels are matched on the OS_ enum.
INI = {
    "OS_GAMESPEED": "[Options] GameSpeed", "OS_SCROLLRATE": "[Options] ScrollRate",
    "OS_COASTING": "[Options] ScrollMethod (0 = coasting)", "OS_EDGESCROLL": "[Options] DisableEdgeScrolling (inverted)",
    "OS_CLICKSCHEME": "[Options] ClickScheme", "OS_AUTOSAVE": "[Options] AutoSave",
    "OS_AUTOSAVE_MINUTES": "[Options] AutoSaveMinutes", "OS_DAMAGEBARS": "[Options] DamagedHealthBars",
    "OS_KEYHINTS": "[Options] ShowKeyHints", "OS_AUTOUPGRADE": "[Options] AutoAssignUpgrades",
    "OS_RESOLUTION": "[Video] ScreenWidth, ScreenHeight", "OS_FULLSCREEN": "[Video] Fullscreen",
    "OS_VSYNC": "[Video] VSync", "OS_SCALEMODE": "[Video] ScaleMode", "OS_INTEGER": "[Video] IntegerScaling",
    "OS_GPUWORLD": "[Video] GpuWorld", "OS_HIDDEN_OBJECTS": "[Video] ShowHiddenObjects",
    "OS_NIGHT_LIGHTS": "[Video] BuildingNightLights", "OS_SUN_SHADING": "[Video] SunShading",
    "OS_STRETCH": "[Video] StretchMovies", "OS_DETAIL": "[Options] DetailLevel",
    "OS_SHROUD_FEATHER": "[Video] ShroudFeatherWidth", "OS_SHROUD_BORDER": "[Video] ShroudBorderWidth",
    "OS_SHROUD_HAZE": "[Video] ShroudHaze", "OS_MUSIC": "[Audio] ScoreVolume", "OS_SOUND": "[Audio] SoundVolume",
    "OS_VOICE": "[Audio] VoiceVolume", "OS_FX_INCOME": "[Audio] EffectsIncome", "OS_SHUFFLE": "[Audio] IsScoreShuffle",
    "OS_REPEAT": "[Audio] IsScoreRepeat", "OS_FADE": "[Audio] IsScoreFade", "OS_ANNOUNCER": "[Audio] ExtendedAnnouncer",
    "OS_AMBIENT": "[Audio] IsAmbient", "OS_AMBIENTLEVEL": "[Audio] AmbientVolume", "OS_AMB_VEHICLES": "[Audio] AmbientVehicles",
    "OS_AMB_INFANTRY": "[Audio] AmbientInfantry", "OS_AMB_AIRCRAFT": "[Audio] AmbientAircraft",
    "OS_AMB_WEATHER": "[Audio] AmbientWeather", "OS_AMB_BASE": "[Audio] AmbientBase",
    "OS_FX_WEAPONS": "[Audio] EffectsWeapons", "OS_FX_EXPLOSIONS": "[Audio] EffectsExplosions", "OS_FX_OTHER": "[Audio] EffectsOther",
    "OS_CAMEOTEXT": "[Options] SidebarCameoText", "OS_ACTIONLINES": "[Options] UnitActionLines", "OS_TOOLTIPS": "[Options] ToolTips",
    "OS_ACCESS_CURSOR": "[Video] CursorScale", "OS_VECTOR_CURSOR": "[Video] VectorCursor", "OS_ACCESS_TEXTBG": "[Options] TextBackgroundColor",
    "OS_ACCESS_HUDCOLOUR": "[Accessibility] HudColour", "OS_ACCESS_HEALTHBARS": "[Accessibility] HealthBars",
    "OS_ACCESS_GRIDKEYS": "[Accessibility] HudGridKeys", "OS_ACCESS_FLASHES": "[Accessibility] ReduceFlashes",
    "OS_ACCESS_SHAKE": "[Accessibility] ScreenShake", "OS_ACCESS_SCANLINES": "[Options] MenuScanlines",
    "OS_ACCESS_STATIC": "[Options] MenuNoise + [Accessibility] MenuStatic",
    "OS_ACCESS_CAPTION_CUTSCENE": "[Accessibility] CutsceneCaptions", "OS_ACCESS_CAPTION_SIZE": "[Accessibility] CaptionSize",
    "OS_ACCESS_CAPTION_BG": "[Accessibility] CaptionBackground", "OS_ACCESS_CAPTION_SPEAKERS": "[Accessibility] CaptionSpeakers",
    "OS_ACCESS_CAPTION_ANNOUNCER": "[Accessibility] AnnouncerCaptions", "OS_ACCESS_TTS": "[Accessibility] ChatSpeech",
    "OS_ACCESS_TTS_FROM": "[Accessibility] ChatSpeechFrom", "OS_ACCESS_TTS_VOICE": "[Accessibility] ChatVoice",
    "OS_ACCESS_TTS_RATE": "[Accessibility] ChatSpeechRate", "OS_ACCESS_TTS_VOLUME": "[Accessibility] ChatSpeechVolume",
    "OS_ACCESS_TTS_OWN": "[Accessibility] ChatSpeechOwn", "OS_ACCESS_TTS_NAMES": "[Accessibility] ChatSpeechNames",
    "OS_NET_RELAYMODE": "[CnCNet] RelayMode", "OS_NET_PROTOCOL": "[CnCNet] RelayVersion",
    "OS_NET_MESSAGES": "[CnCNet] AllowPrivateMessagesFrom",
}
LABEL_INI = {
    "Hotkeys": "[WinHotkeys]", "Playlist": "[MusicPlaylist]", "Chosen relay": "[CnCNet] Relay",
    "Your name": "[MultiPlayer] Handle", "Lobby port (UDP)": "[CnCNet] LanLobbyPort", "Match port (UDP)": "[CnCNet] LanGamePort",
    "Now playing": "(none: transport controls)", "Speech volume": "[Accessibility] ChatSpeechVolume",
}
CHEAT_INI = {"God mode": "[Cheats] GodMode", "Moneybags": "[Cheats] Moneybags", "Social Engineering": "[Cheats] SocialEngineering",
             "Manifest Destiny": "[Cheats] ManifestDestiny", "I can see everything": "[Cheats] ICanSeeEverything"}
NET_INI = {"AutoConnect": "ConnectAutomatically", "SkipLogin": "SkipLoginDialog", "StayConnected": "StayConnected",
           "PingUnofficial": "PingUnofficialRelays", "WriteInstallPath": "WritePathToRegistry", "DiscordStatus": "DiscordStatus",
           "JoinQuitMessages": "JoinQuitMessages", "HostedSound": "HostedGameSound", "OnlyThisVersion": "OnlyThisVersion",
           "NoMessagePopups": "DisablePrivateMessagePopups", "FriendsOnlyInvites": "FriendsOnlyInvites"}

# Representative values the rows show. BEFORE overrides apply to the old source only.
SAMPLE = {
    "Game speed": "Normal", "Scroll speed": "4", "Auto-save every": "5 min", "Click scheme": "Modern", "Resolution": "3840 \u00d7 2160",
    "Scale filter": "Pixel art", "Detail": "High", "Soft edge width": "0.5", "Map border fade": "0.5", "Shroud haze": "100%",
    "Music": "50%", "Effects": "80%", "EVA and units": "80%", "Income tick": "15%", "Overall level": "50%", "Vehicles": "50%",
    "Infantry": "50%", "Aircraft": "50%", "Weather and events": "50%", "Base": "50%", "Weapons": "100%",
    "Explosions and impacts": "100%", "Other effects": "100%", "Cursor size": "Auto", "Health bars": "Default", "HUD colour": "House",
    "Caption size": "Medium", "Caption background": "50%", "Speaker names": "Names and colour", "Reduce flashes": "Full",
    "Menu video static": "Full", "Read from": "Everyone", "Voice": "Automatic · Piper: LJ Speech (English, US)", "Speech rate": "Normal", "Speech volume": "80%",
    "Engine": "Automatic", "Voice language": "English only", "Speech pitch": "Windows only", "Test voice": "",
    "Relay for games I host": "Closest relay", "Relay protocol": "V3 static", "Private messages from": "Everyone",
    "Unit chatter": "Normal", "Unit chatter level": "50%",
}
BEFORE_SAMPLE = {"Game speed": "NORMAL", "Auto-save every": "5 MIN", "Click scheme": "MODERN", "Detail": "HIGH", "Map border fade": "0.5"}
OFF = {"Show hidden objects", "Integer scaling", "VSync", "Show shortcut hints", "Read chat aloud", "Read my own messages",
       "Announcer captions", "Repeat track", "Shuffle", "God mode", "Moneybags", "Social Engineering", "Manifest Destiny",
       "I can see everything", "Stay connected outside the lobby", "Skip the name prompt", "Write the game's folder to the registry",
       "Show detailed status in Discord", "Ping unofficial relay servers"}
CHIPS = {"Fullscreen": "ON RESTART"}

_fonts = {}


def font(kind, size):
    key = (kind, round(size * 4))
    if key not in _fonts:
        path = {"display": F_DISPLAY, "mono": F_MONO, "body": F_BODY, "bodyb": F_BODYB}[kind]
        _fonts[key] = ImageFont.truetype(path, size * S)
    return _fonts[key]


_measure = {}


def measure(text, kind, size, tracking=0.0):
    """Width in design units, at full design size."""
    key = (kind, size)
    if key not in _measure:
        path = {"display": F_DISPLAY, "mono": F_MONO, "body": F_BODY, "bodyb": F_BODYB}[kind]
        _measure[key] = ImageFont.truetype(path, size)
    return _measure[key].getlength(text) + tracking * size * len(text)


def rgb(v):
    return (v >> 16 & 255, v >> 8 & 255, v & 255)


class Row:
    def __init__(self, kind, label, setting=None, units=1, ini=None, chip=None, value=None):
        self.kind, self.label, self.setting, self.units, self.ini, self.chip, self.value = kind, label, setting, units, ini, chip, value


class Group:
    def __init__(self, col, code, title, bar, declared, y_start=None):
        self.col, self.code, self.title, self.bar, self.declared = col, code, title, bar, declared
        self.rows, self.y, self.page, self.flag, self.custom_height = [], y_start, 0, None, None

    @property
    def units(self):
        return sum(r.units for r in self.rows)

    @property
    def height(self):
        return self.custom_height if self.custom_height else 94.0 + ROW * self.declared


def cpp_float(expr, env):
    expr = expr.strip()
    expr = re.sub(r"(\d+\.\d*)f\b", r"\1", expr)
    expr = expr.replace("SHELL_BODY_Y", "340.0").replace("OPTIONS_NEXT_GROUP", "56.0").replace("ACCESS_GROUP_GAP", "40.0")
    return float(eval(expr, {}, dict(env)))


ROW_CALL = re.compile(r'Row_(Slider|Toggle|Cycler|Edit|Pointer)\(canvas, \w+, \w+, \w+, "([^"]+)"')
RAW_ROW = re.compile(r'(?<![\w_])Row\(canvas, \w+, \w+, \w+, "([^"]+)"\)')
PAIR = re.compile(r'\{"([^"]+)", (OS_\w+)\}')


def net_toggles(root):
    text = open(os.path.join(root, "shellcncnet.cpp"), encoding="utf-8", errors="replace").read()
    out = []
    for m in re.finditer(r'\{"([^"]+)", "[^"]*", &CnCNetSettingsType::(\w+), (true|false), (true|false)', text):
        out.append((m.group(1), m.group(2), m.group(4) == "true"))
    return out


def cheat_rows(src):
    block = src[src.index("CheatRowType const CheatRows[]"):]
    block = block[:block.index("};")]
    return re.findall(r'\{(OS_CHEAT_\w+), CHEAT_\w+, "([^"]+)"', block)


def kind_of(fn):
    return {"Slider": "slider", "Toggle": "toggle", "Cycler": "cycler", "Edit": "edit", "Pointer": "pointer"}[fn]


def parse_line_rows(line, grp, src, state):
    """Adds the row(s) a line draws to the group; returns nothing."""
    m = ROW_CALL.search(line)
    if m:
        setting = re.search(r"\b(OS_\w+)", line[m.end():])
        label = m.group(2)
        ini = INI.get(setting.group(1)) if setting else None
        if label == "Your name":
            ini = LABEL_INI[label]
        elif label in LABEL_INI:
            ini = LABEL_INI[label]
        chip = None
        cm = re.search(r'"([A-Z][A-Z ]+)"(?:, \w+\))?\);', line)
        if m.group(1) == "Toggle" and cm and cm.group(1) not in ("ON", "OFF"):
            chip = cm.group(1)
        if "GPU VIEW ONLY" in line:
            chip = "GPU VIEW ONLY"
        if "ON RESTART" in line:
            chip = "ON RESTART"
        if label.startswith("Read chat aloud"):
            chip = None
        if m.group(1) == "Pointer":
            ini = "(pointer: the setting is on the INTERFACE page)"
        grp.rows.append(Row(kind_of(m.group(1)), label, setting.group(1) if setting else None, 1, ini, chip))
        return
    m = RAW_ROW.search(line)
    if m:
        label = m.group(1)
        kind = {"Hotkeys": "button", "Playlist": "playlist", "Resolution": "resolution", "Chosen relay": "text",
                "Speech volume": "slider_test", "Test voice": "test_voice"}.get(label, "text")
        grp.rows.append(Row(kind, label, None, 0, LABEL_INI.get(label)))
        state["pending"] = grp.rows[-1]
        return
    for label, setting in PAIR.findall(line):
        grp.rows.append(Row("slider", label, setting, 1, INI.get(setting)))
    if "Draw_Player_Bar(" in line and "auto " not in line:
        grp.rows.append(Row("player", "Now playing", None, 0, LABEL_INI["Now playing"]))
        state["pending"] = grp.rows[-1]
    if "for (CheatRowType" in line:
        for setting, label in cheat_rows(src):
            grp.rows.append(Row("cheat", label, setting, 1, CHEAT_INI[label]))
    mm = re.search(r"^\s*y \+= (\d+)\.0f;", line)
    if mm and not state.get("in_loop"):
        n = int(mm.group(1)) // 100
        if state.get("pending") is not None:
            state["pending"].units += n
            state["pending"] = None
        else:
            grp.rows.append(Row("text", "(spacer)", None, n))
    if re.search(r"canvas\.Text\(\w+ \+ 32\.0f, y \+ 34\.0f, status", line):
        grp.rows.append(Row("status", "Cheat status line", None, 1))


def extract(srcpath):
    src = open(srcpath, encoding="utf-8", errors="replace").read()
    root = os.path.dirname(srcpath)
    nets = net_toggles(os.path.dirname(srcpath)) if os.path.exists(os.path.join(os.path.dirname(srcpath), "shellcncnet.cpp")) else net_toggles((_SUN_DEV + '/OpenTS-src/code'))
    start = src.index("void OptionsScreenClass::Render(")
    render = src[start:]
    render = render[:render.index("Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f")]
    pages = {}
    parts = re.split(r"\n\t\tcase OPS_(\w+): \{", render)
    for i in range(1, len(parts), 2):
        name, body = parts[i], parts[i + 1]
        if name == "ACCESS":
            continue
        groups = []
        env = {"y": BODY_Y, "amb_y": 0.0, "cheat_y": BODY_Y, "gy": 0.0, "rowy": 0.0}
        grp = None
        state = {}
        loop_indent = None
        lines = body.split("\n")
        online = sum(1 for n in nets if not n[2])
        lobby = sum(1 for n in nets if n[2])
        for ln, line in enumerate(lines):
            gm = re.search(r'Group\(canvas, (cx|c2), ([^;]*?), cw, "([^"]*)", "([^"]*)", (\w+), ([^;]*)\);', line)
            ph = re.search(r'Panel_Head\(canvas, cx, gy, cw, "(\w+)", "([^"]+)", (\w+)\)', line)
            am = re.match(r"\s*float (?:const )?(amb_y|cheat_y|gy) = (.*);", line)
            if am:
                if grp is not None:
                    env["y"] = grp.y + 78.0 + ROW * grp.units
                env[am.group(1)] = cpp_float(am.group(2), env)
                continue
            if gm or ph:
                if grp is not None:
                    env["y"] = grp.y + 78.0 + ROW * grp.units
                    if state.get("pending") is not None:
                        state["pending"] = None
                if gm:
                    col = 0 if gm.group(1) == "cx" else 1
                    rows_expr = gm.group(6).strip()
                    declared = int(eval(rows_expr, {}, {"online": online, "lobby": lobby}))
                    grp = Group(col, gm.group(3), gm.group(4), COLORS.get(gm.group(5), WHITE), declared)
                    grp.y = cpp_float(gm.group(2), env)
                else:
                    grp = Group(0, ph.group(1), ph.group(2), COLORS.get(ph.group(3), WHITE), 0)
                    grp.y = env["gy"]
                    games = 7
                    grp.custom_height = 70.0 + 40.0 + ((games + 2) // 2) * 76.0
                    grp.rows.append(Row("checkboxes", "Game rooms (8 checkboxes)", None, 0))
                    grp.declared = 0
                state = {}
                groups.append(grp)
                continue
            if grp is None:
                continue
            if "EXPERIMENTAL" in line and "Text" in line:
                grp.flag = "EXPERIMENTAL"
            fm = re.search(r'flagw \+ 18\.0f, \w+ \+ 20\.0f, "([^"]+)"', line)
            if fm:
                grp.title = fm.group(1)
            if name == "ONLINE":
                if re.search(r"for \(int index = 0; index < \(int\)toggles\.size\(\)", line):
                    nxt = lines[ln + 1]
                    is_lobby = "!toggles[index].Lobby" in nxt
                    sel = [n for n in nets if (n[2] == is_lobby)] if True else []
                    if "!toggles[index].Lobby) continue" in nxt:
                        sel = [n for n in nets if n[2]]
                    else:
                        sel = [n for n in nets if not n[2]]
                    for label, field, lob in sel:
                        grp.rows.append(Row("toggle", label, None, 1, "[CnCNet] " + NET_INI[field]))
                    loop_indent = len(line) - len(line.lstrip("\t"))
                    state["in_loop"] = True
                    continue
                if state.get("in_loop"):
                    if line.startswith("\t" * loop_indent + "}") and len(line) - len(line.lstrip("\t")) == loop_indent:
                        state["in_loop"] = False
                    continue
            parse_line_rows(line, grp, src, state)
        pages[name] = groups
    # Accessibility table.
    pages["ACCESS"] = extract_access(src)
    return pages


def extract_access(src):
    table = src[src.index("AccessGroupInfoType const AccessGroups[AG_COUNT]"):]
    table = table[:table.index("};")]
    infos = re.findall(r'\{"(\w+)", "([^"]+)", (\w+), (\d)\}', table)
    enum = src[src.index("enum AccessGroupType {"):]
    enum = re.findall(r"\bAG_(\w+),", enum[:enum.index("};")])
    enum = [e for e in enum if e != "COUNT"]
    rowsfn = src[src.index("static int Access_Group_Rows(int group)"):]
    rowsfn = rowsfn[:rowsfn.index("\n}\n")]
    declared = {m.group(1): int(m.group(2)) for m in re.finditer(r"case AG_(\w+):\s+return\((\d+)\);", rowsfn)}
    draw = src[src.index("void OptionsScreenClass::Draw_Access_Group("):]
    draw = draw[:draw.index("\n}\n")]
    cases = re.split(r"\n\t\tcase AG_(\w+):", "\n" + draw[draw.index("switch (group) {"):])
    bodies = {}
    for i in range(1, len(cases), 2):
        bodies[cases[i]] = cases[i + 1]
    groups = []
    for idx, name in enumerate(enum):
        code, title, bar, col = infos[idx]
        g = Group(int(col), code, title, COLORS.get(bar, WHITE), declared.get(name, 0))
        state = {}
        for line in bodies.get(name, "").split("\n"):
            parse_line_rows(line, g, src, state)
        if "NO VOICE" in bodies.get(name, ""):
            pass
        groups.append(g)
    # Access_Layout arithmetic
    y = [BODY_Y, BODY_Y]
    page = [0, 0]
    for g in groups:
        if g.declared <= 0:
            continue
        c = g.col
        if y[c] > BODY_Y and y[c] + g.height > BODY_BOTTOM:
            page[c] += 1
            y[c] = BODY_Y
        g.y, g.page = y[c], page[c]
        y[c] += g.height + 40.0
    return groups


def place_stacked(groups):
    for g in groups:
        g.page = 0


def sample_value(label, before):
    if before and label in BEFORE_SAMPLE:
        return BEFORE_SAMPLE[label]
    return SAMPLE.get(label, "")


def check_rows(g, before):
    """Returns warnings for text that would not fit its room."""
    warns = []
    w = CW
    for r in g.rows:
        if r.kind in ("toggle", "cheat"):
            if r.kind == "cheat":
                continue
            right = w - 32 - 96 - 20 - 54
            if r.chip:
                cw = measure(r.chip, "mono", 20, 0.12) + 28
                right = w - 32 - 96 - 140 - cw
            used = 32 + measure(r.label, "body", 30)
            if used > right - 12:
                warns.append("%s / %s: label %.0f wide, room %.0f" % (g.code, r.label, used, right))
        elif r.kind in ("slider", "cycler"):
            used = 32 + measure(r.label, "body", 30)
            if used > 520 - 16:
                warns.append("%s / %s: label %.0f wide, room %.0f" % (g.code, r.label, used, 520 - 16))
            if r.kind == "slider":
                vw = measure(sample_value(r.label, before), "mono", 26)
                if vw > 208:
                    warns.append("%s / %s: value %.0f wide, room 208" % (g.code, r.label, vw))
    return warns


def draw_text(d, x, y, text, kind, size, color, align="l", tracking=0.0):
    f = font(kind, size)
    if tracking:
        total = measure(text, kind, size, tracking)
        px = x - (total if align == "r" else (total / 2 if align == "c" else 0))
        for ch in text:
            d.text((px * S, y * S), ch, font=f, fill=rgb(color))
            px += measure(ch, kind, size) + tracking * size
        return total
    wdt = measure(text, kind, size)
    px = x - (wdt if align == "r" else (wdt / 2 if align == "c" else 0))
    d.text((px * S, y * S), text, font=f, fill=rgb(color))
    return wdt


def fillr(d, x, y, w, h, color):
    d.rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], fill=rgb(color))


def framer(d, x, y, w, h, t, color):
    d.rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], outline=rgb(color), width=max(1, int(t * S)))


def draw_toggle(d, x, y, on, enabled=True):
    fillr(d, x, y, 96, 48, WHITE if on and enabled else BLACK)
    framer(d, x, y, 96, 48, 2, RULE if not enabled else (WHITE if on else RULE2))
    knob = (RULE2 if on else RULE) if not enabled else (BLACK if on else MUTED)
    fillr(d, x + 52 if on else x + 6, y + 6, 38, 36, knob)
    draw_text(d, x - 20, y + 10, "ON" if on else "OFF", "mono", 24, MUTED if enabled else RULE2, "r", 0.1)


def toggle_state(label, before):
    """The sample state of a toggle row: (on, enabled)."""
    on = label not in OFF
    # After the review fix, Health bars at Damaged or All visible covers this toggle (shellsetup.cpp).
    if label == "Damaged unit health bars" and not before and sample_value("Health bars", before) != "Default":
        return True, False
    return on, True


def draw_slider(d, x, y, w, frac, enabled=True):
    fillr(d, x, y - 4, w, 8, RULE)
    fillr(d, x, y - 4, w * frac, 8, WHITE if enabled else RULE2)
    fillr(d, x + w * frac - 10, y - 20, 20, 40, WHITE if enabled else RULE2)


def draw_cycler(d, x, y, w, h, value):
    fillr(d, x, y, w, h, PANEL)
    framer(d, x, y, w, h, 2, RULE)
    draw_text(d, x + 72, y + h / 2 - 18, value, "body", 28, WHITE)
    draw_text(d, x + 36, y + h / 2 - 22, "\u2039", "bodyb", 34, MUTED, "c")
    draw_text(d, x + w - 36, y + h / 2 - 22, "\u203a", "bodyb", 34, MUTED, "c")


def draw_button(d, x, y, w, h, label, primary=False):
    fillr(d, x, y, w, h, WHITE if primary else BLACK)
    framer(d, x, y, w, h, 2, WHITE if primary else RULE2)
    size = 32.0
    wide = measure(label, "display", size, 0.12)
    if wide > w - 32:
        size = max(16.0, size * (w - 32) / wide)
    draw_text(d, x + w / 2, y + h / 2 - size * 0.5625, label, "display", size, BLACK if primary else WHITE, "c", 0.12)


def draw_group(d, g, x, y0, before, flagged):
    w = CW
    fillr(d, x, y0, w, g.height, PANEL)
    framer(d, x, y0, w, g.height, 2, RULE)
    codew = measure(g.code, "mono", 22, 0.16) + 48
    fillr(d, x, y0, codew, 68, g.bar)
    draw_text(d, x + 24, y0 + 20, g.code, "mono", 22, BLACK, "l", 0.16)
    tx = x + codew + 24
    if g.flag:
        fw = measure(g.flag, "mono", 18, 0.12) + 24
        fillr(d, x + codew + 20, y0 + 16, fw, 36, AMBER)
        draw_text(d, x + codew + 32, y0 + 25, g.flag, "mono", 18, BLACK, "l", 0.12)
        tx = x + codew + 20 + fw + 18
        draw_text(d, tx, y0 + 20, g.title, "display", 24, WHITE, "l", 0.1)
    else:
        draw_text(d, tx, y0 + 20, g.title, "display", 24, WHITE, "l", 0.1)
    fillr(d, x, y0 + 68, w, 2, RULE)
    y = y0 + 78
    for r in g.rows:
        label_col = WHITE
        if r.kind in ("player",):
            fillr(d, x + 16, y + 8, w - 32, 184, PANEL2)
            framer(d, x + 16, y + 8, w - 32, 184, 2, RULE)
            draw_text(d, x + 36, y + 20, "NOW PLAYING", "mono", 16, MUTED, "l", 0.12)
            draw_text(d, x + 36, y + 48, "Silence", "body", 26, MUTED)
            for b in range(64):
                bh = 20 + (b * 37 % 60)
                fillr(d, x + 40 + b * 20, y + 140 - bh / 2, 14, bh, RULE)
            y += ROW * r.units
            continue
        if r.kind == "checkboxes":
            for i in range(8):
                cx = x + 32 + (i % 2) * ((w - 64) / 2)
                cy = y + 24 + (i // 2) * 76
                fillr(d, cx, cy, 44, 44, WHITE if i == 0 else BLACK)
                framer(d, cx, cy, 44, 44, 2, RULE2)
                draw_text(d, cx + 68, cy + 4, "Tiberian Sun" if i == 0 else "Other game %d" % i, "body", 28, SOFT)
            continue
        if r.kind != "status":
            draw_text(d, x + 32, y + 30, r.label, "body", 30, label_col)
        used = 32 + measure(r.label, "body", 30)
        over = False
        val = sample_value(r.label, before)
        if r.kind == "toggle":
            on, enabled = toggle_state(r.label, before)
            if r.chip:
                cw = measure(r.chip, "mono", 20, 0.12) + 28
                cxp = x + w - 32 - 96 - 140 - cw
                framer(d, cxp, y + 30, cw, 40, 2, AMBER)
                draw_text(d, cxp + 14, y + 38, r.chip, "mono", 20, AMBER, "l", 0.12)
                over = used > cxp - x - 12
            else:
                over = used > w - 32 - 96 - 20 - 54 - 12
            draw_toggle(d, x + w - 32 - 96, y + 26, on, enabled)
        elif r.kind == "cheat":
            draw_toggle(d, x + w - 32 - 96, y + 26, False)
        elif r.kind == "slider":
            greyed = r.label == "Speech pitch" and val == "Windows only"
            draw_slider(d, x + 520, y + 50, w - 520 - 240, 0.5, not greyed)
            draw_text(d, x + w - 32, y + 32, val, "mono", 26, RULE2 if greyed else WHITE, "r")
            over = used > 520 - 16 or measure(val, "mono", 26) > 208
        elif r.kind == "cycler":
            draw_cycler(d, x + 520, y + 18, w - 520 - 32, 64, val)
            over = used > 520 - 16
        elif r.kind == "edit":
            fillr(d, x + w - 32 - 520, y + 18, 520, 64, PANEL)
            framer(d, x + w - 32 - 520, y + 18, 520, 64, 2, RULE)
            draw_text(d, x + w - 32 - 520 + 24, y + 32, "Not set", "mono", 28, MUTED)
        elif r.kind == "button":
            draw_button(d, x + w - 32 - 360, y + 18, 360, 64, "EDIT")
        elif r.kind == "playlist":
            draw_button(d, x + w - 32 - 190, y + 18, 190, 64, "EDIT")
            draw_text(d, x + w - 244, y + 32, "40 / 42 active", "mono", 22, MUTED, "r", 0.06)
        elif r.kind == "resolution":
            draw_cycler(d, x + 520, y + 18, w - 520 - 32 - 220 - 16, 64, SAMPLE["Resolution"])
            draw_button(d, x + w - 32 - 220, y + 18, 220, 64, "APPLY")
        elif r.kind == "slider_test":
            draw_slider(d, x + 520, y + 50, w - 520 - 240 - 180 - 24, 0.8)
            draw_text(d, x + w - 32 - 180 - 24, y + 32, "80%", "mono", 26, WHITE, "r")
            draw_button(d, x + w - 32 - 180, y + 18, 180, 64, "TEST")
        elif r.kind == "test_voice":
            bw = 240
            room = w - 520 - bw - 32 - 24
            note = val
            while measure(note, "mono", 22) * 1.06 > room and len(note) > 4:
                note = note[:-2]
            if note != val:
                note = note.rstrip() + "…"
            draw_text(d, x + 520, y + 36, note, "mono", 22, AMBER if val.startswith("Try ") else MUTED)
            draw_button(d, x + w - 32 - bw, y + 18, bw, 64, "TEST")
        elif r.kind == "text":
            if r.label == "Chosen relay":
                draw_text(d, x + w - 32, y + 32, "Pick one in the CnCNet lobby's settings", "mono", 22, MUTED, "r", 0.06)
        elif r.kind == "status":
            draw_text(d, x + 32, y + 34, "SKIRMISH AND CAMPAIGN ONLY \u00b7 A MATCH WITH CHEATS IS UNRATED", "mono", 20, AMBER, "l", 0.12)
        elif r.kind == "pointer":
            draw_button(d, x + w - 32 - 360, y + 18, 360, 64, "INTERFACE")
        if r.kind not in ("status",):
            fillr(d, x + 32, y + 98, w - 64, 2, 0x15181C)
        if over:
            framer(d, x + 2, y + 2, w - 4, ROW - 4, 4, RED)
        y += ROW * r.units
    # Rows declared but not drawn leave dead space; mark it
    drawn_end = y0 + 78 + ROW * g.units
    panel_end = y0 + g.height
    if panel_end - drawn_end > 16 + 1 and g.declared:
        fillr(d, x + 4, drawn_end, w - 8, panel_end - drawn_end - 4, 0x300A0A)
    if drawn_end + 16 > panel_end + 1 and not g.custom_height:
        framer(d, x + 6, y0 + 6, w - 12, g.height - 12, 4, RED)


def render_page(name, groups, before, outpath, pages_total, sections, current_page=0):
    img = Image.new("RGB", (int(DESIGN_W * S), int(DESIGN_H * S)), rgb(BLACK))
    d = ImageDraw.Draw(img)
    draw_text(d, MARGIN, 254, "OPTIONS", "display", 44, WHITE, "l", 0.12)
    draw_text(d, MARGIN + 380, 270, "OPT 05 \u00b7 CHANGES APPLY AS YOU MAKE THEM", "mono", 24, MUTED, "l", 0.2)
    ny = BODY_Y
    for i, sec in enumerate(sections):
        on = sec == name
        fillr(d, MARGIN, ny, 600, 120, WHITE if on else BLACK)
        framer(d, MARGIN, ny, 600, 120, 2, WHITE if on else RULE)
        draw_text(d, MARGIN + 32, ny + 44, "%02d" % (i + 1), "mono", 26, BLACK if on else MUTED)
        draw_text(d, MARGIN + 116, ny + 38, PAGE_NAMES[sec], "display", 34, BLACK if on else WHITE, "l", 0.08)
        ny += 132
    warns = []
    for g in groups:
        if g.page != current_page:
            continue
        x = CX if g.col == 0 else C2
        draw_group(d, g, x, g.y, before, None)
        warns += check_rows(g, before)
        if g.y + g.height > BODY_BOTTOM + 0.5:
            warns.append("%s: group bottom %.0f is past the body bottom %.0f" % (g.code, g.y + g.height, BODY_BOTTOM))
    draw_button(d, MARGIN, FOOT_Y, 440, FOOT_H, "BACK")
    if pages_total > 1:
        draw_button(d, MARGIN + 440 + 24, FOOT_Y, 440, FOOT_H, "PAGE %d / %d" % (current_page + 1, pages_total))
    # body bottom guide
    d.line([CX * S, BODY_BOTTOM * S, (CX + 2 * CW + 24) * S, BODY_BOTTOM * S], fill=(90, 30, 30), width=1)
    img.save(outpath)
    return warns


def main():
    srcpath, tag, outdir = sys.argv[1], sys.argv[2], sys.argv[3]
    # Optional: Label=Value pairs that replace a row's sample value, e.g. "Health bars=Damaged".
    for pair in sys.argv[4:]:
        label, _, value = pair.partition("=")
        SAMPLE[label] = value
    before = tag.startswith("before")
    os.makedirs(outdir, exist_ok=True)
    pages = extract(srcpath)
    sections_front = list(PAGES)
    report, arith, inv = [], [], []
    inv.append("| Page | Group | Row | Kind | Setting | SUN.INI |")
    inv.append("|---|---|---|---|---|---|")
    arith.append("| Page | Col | Group | Declared rows | Drawn rows | Top | Bottom (panel) | Slack to 1920 |")
    arith.append("|---|---|---|---|---|---|---|---|")
    for name in PAGES:
        groups = pages.get(name, [])
        total = max([g.page for g in groups] + [0]) + 1
        for g in groups:
            if g.declared <= 0 and not g.custom_height:
                continue
            for r in g.rows:
                if r.kind in ("status", "text") and r.label in ("(spacer)", "Cheat status line"):
                    continue
                if r.kind == "checkboxes":
                    inv.append("| %s | %s \u00b7 %s | Show game rooms from (checkboxes) | checkbox list | OP_NET_GAME | [CnCNet] ShownGames |" % (PAGE_NAMES[name], g.code, g.title))
                    continue
                inv.append("| %s | %s \u00b7 %s | %s | %s | %s | %s |" % (PAGE_NAMES[name], g.code, g.title or "", r.label, r.kind, r.setting or "", r.ini or ""))
            bottom = g.y + g.height
            drawn = g.units
            note = ""
            if g.declared and abs(drawn - g.declared) > 0.01 and not g.custom_height:
                note = " (!)"
            arith.append("| %s%s | %d | %s \u00b7 %s | %s | %s%s | %.0f | %.0f | %.0f |" % (
                PAGE_NAMES[name], " p%d" % (g.page + 1) if total > 1 else "", g.col, g.code, g.title or "", g.declared if not g.custom_height else "custom",
                drawn, note, g.y, bottom, BODY_BOTTOM - bottom))
        sections = sections_front
        for pg in range(total):
            out = os.path.join(outdir, "%s_%s%s.png" % (tag, name, "" if total == 1 else "_p%d" % (pg + 1)))
            warns = render_page(name, groups, before, out, total, sections, pg)
            for w in warns:
                report.append("%s: %s" % (name, w))
            for g in groups:
                if g.page == pg and g.declared and not g.custom_height and abs(g.units - g.declared) > 0.01:
                    report.append("%s: group %s declares %d rows, draws %d" % (name, g.code, g.declared, g.units))
        # column bottoms
        for col in (0, 1):
            cols = [g for g in groups if g.col == col and g.page == 0 and (g.declared or g.custom_height)]
            if cols:
                end = max(g.y + g.height for g in cols)
                report.append("%s: column %d ends at %.0f, %.0f above the body bottom (%d groups)" % (name, col, end, BODY_BOTTOM - end, len(cols)))
    open(os.path.join(outdir, tag + "_inventory.md"), "w", encoding="utf-8").write("\n".join(inv) + "\n")
    open(os.path.join(outdir, tag + "_arithmetic.md"), "w", encoding="utf-8").write("\n".join(arith) + "\n")
    open(os.path.join(outdir, tag + "_report.txt"), "w", encoding="utf-8").write("\n".join(report) + "\n")
    print("\n".join(report))


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Generate code/mapcatalog.cpp from tools/mapeditor/catalog.json."""

import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
DEFAULT_JSON = ROOT / "tools" / "mapeditor" / "catalog.json"
DEFAULT_CPP = ROOT / "code" / "mapcatalog.cpp"

KIND_MAP = {
    "none": "Value::NONE",
    "number": "Value::NUMBER",
    "floatBits": "Value::FLOAT_BITS",
    "frames": "Value::FRAMES",
    "seconds": "Value::SECONDS",
    "credits": "Value::CREDITS",
    "yesno": "Value::YESNO",
    "house": "Value::HOUSE",
    "team": "Value::TEAM",
    "trigger": "Value::TRIGGER",
    "tag": "Value::TAG",
    "script": "Value::SCRIPT",
    "taskForce": "Value::TASKFORCE",
    "globalVariable": "Value::GLOBAL",
    "localVariable": "Value::LOCAL",
    "building": "Value::BUILDING",
    "unit": "Value::UNIT",
    "infantry": "Value::INFANTRY",
    "aircraft": "Value::AIRCRAFT",
    "superweapon": "Value::SUPERWEAPON",
    "weapon": "Value::WEAPON",
    "animation": "Value::ANIMATION",
    "voxelAnim": "Value::VOXEL_ANIMATION",
    "particle": "Value::PARTICLE",
    "colour": "Value::COLOUR",
    "waypoint": "Value::WAYPOINT",
    "waypointLetter": "Value::WAYPOINT_LETTER",
    "cell": "Value::CELL",
    "text": "Value::TEXT",
    "speech": "Value::SPEECH",
    "sound": "Value::SOUND",
    "theme": "Value::THEME",
    "movie": "Value::MOVIE",
    "packedBuildingProperty": "Value::BUILDING_PROPERTY",
    "packedAnimLoops": "Value::ANIMATION_LOOPS",
    "choice": "Value::CHOICE",
    "name": "Value::NAME",
    "houseName": "Value::HOUSE_NAME",
    "houseNames": "Value::HOUSE_NAMES",
    "colourName": "Value::COLOUR_NAME",
    "technoName": "Value::TECHNO_NAME",
    "choiceName": "Value::CHOICE_NAME",
}


def c_str(text: str | None) -> str:
    if text is None:
        return "nullptr"
    out = ['"']
    for ch in text:
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\r":
            out.append("\\r")
        elif ch == "\t":
            out.append("\\t")
        elif 32 <= ord(ch) < 127:
            out.append(ch)
        else:
            raise ValueError(f"Non-ASCII character {ch!r} in {text!r}")
    out.append('"')
    return "".join(out)


def c_bool(val: bool) -> str:
    return "true" if val else "false"


def choice_key(choices: list[dict]) -> tuple:
    return tuple((c["value"], c["label"], c.get("key")) for c in choices)


def emit_choices_array(name: str, choices: list[dict], lines: list[str]) -> None:
    lines.append(f"constexpr Choice {name}[] = {{")
    for c in choices:
        if "key" in c and c["key"] is not None:
            lines.append(f"\t{{{c['value']}, {c_str(c['label'])}, {c_str(c['key'])}}},")
        else:
            lines.append(f"\t{{{c['value']}, {c_str(c['label'])}}},")
    lines.append("};")
    lines.append("")


def generate(data: dict) -> str:
    lines: list[str] = [
        "// Generated from tools/mapeditor/catalog.json by tools/mapeditor/make_catalog.py.",
        "// SPDX-License-Identifier: GPL-3.0-or-later",
        "// Copyright 2026 OpenTS contributors",
        "// See LICENSE.md for applicable additional terms and warranty disclaimers.",
        "",
        '#include "mapcatalog.h"',
        "",
        "#include <iterator>",
        "",
        "namespace MapCatalog {",
        "",
        "namespace {",
        "",
    ]

    # Deduplicated choice tables used by params and fields.
    choice_names: dict[tuple, str] = {}
    choice_defs: list[tuple[str, list[dict]]] = []

    def register_choices(choices: list[dict] | None) -> str:
        if not choices:
            return "{}"
        key = choice_key(choices)
        if key not in choice_names:
            name = f"kChoices_{len(choice_defs)}"
            choice_names[key] = name
            choice_defs.append((name, choices))
        return choice_names[key]

    # Pre-scan all params and fields to collect unique choice arrays in stable order.
    for group in ("events", "actions", "scriptActions"):
        for entry in data[group]:
            for p in entry.get("params", []):
                register_choices(p.get("choices"))
    for group in ("teamFields", "houseFields"):
        for f in data[group]:
            register_choices(f.get("choices"))

    for name, choices in choice_defs:
        emit_choices_array(name, choices, lines)

    emit_choices_array("kAI_Conditions", data["aiConditions"], lines)
    emit_choices_array("kAI_Compares", data["aiCompares"], lines)
    emit_choices_array("kAI_Sides", data["aiSides"], lines)
    emit_choices_array("kRepeats", data["repeats"], lines)

    def emit_entry_table(group: str, prefix: str, table_name: str) -> None:
        entries = data[group]
        param_names: dict[int, str] = {}
        for idx, e in enumerate(entries):
            params = e.get("params", [])
            if not params:
                continue
            pname = f"k{prefix}Params_{e['id']}"
            param_names[idx] = pname
            lines.append(f"constexpr Param {pname}[] = {{")
            for p in params:
                kind = KIND_MAP[p["kind"]]
                ch = register_choices(p.get("choices"))
                any_house = c_bool(bool(p.get("anyHouse", False)))
                any_human = c_bool(bool(p.get("anyHuman", False)))
                optional = c_bool(bool(p.get("optional", False)))
                lines.append(
                    f"\t{{{p['slot']}, {kind}, {c_str(p['label'])}, {c_str(p.get('help', ''))}, "
                    f"{ch}, {any_house}, {any_human}, {optional}}},"
                )
            lines.append("};")
            lines.append("")

        lines.append(f"constexpr Entry {table_name}[] = {{")
        for idx, e in enumerate(entries):
            pspan = param_names.get(idx, "{}")
            code = e.get("code", 0)
            dead = c_bool(bool(e.get("dead", False)))
            lines.append(
                f"\t{{{e['id']}, {c_str(e['name'])}, {c_str(e['help'])}, {pspan}, {code}, {dead}}},"
            )
        lines.append("};")
        lines.append("")

    emit_entry_table("events", "Event", "kEvents")
    emit_entry_table("actions", "Action", "kActions")
    emit_entry_table("scriptActions", "Script", "kScriptActions")

    def emit_field_table(group: str, table_name: str) -> None:
        lines.append(f"constexpr Field {table_name}[] = {{")
        for f in data[group]:
            kind = KIND_MAP[f["kind"]]
            ch = register_choices(f.get("choices"))
            lowest = f.get("lowest", 0)
            highest = f.get("highest", 0)
            unused = c_bool(bool(f.get("unused", False)))
            lines.append(
                f"\t{{{c_str(f['key'])}, {c_str(f['label'])}, {c_str(f['help'])}, {kind}, "
                f"{c_str(f['default'])}, {ch}, {lowest}, {highest}, {unused}}},"
            )
        lines.append("};")
        lines.append("")

    emit_field_table("teamFields", "kTeamFields")
    emit_field_table("houseFields", "kHouseFields")

    lines.extend([
        "Entry const * Find_Entry(std::span<Entry const> table, int id)",
        "{",
        "\tif (id >= 0 && static_cast<std::size_t>(id) < table.size() && table[id].Id == id) return &table[id];",
        "\tfor (Entry const & entry : table) {",
        "\t\tif (entry.Id == id) return &entry;",
        "\t}",
        "\treturn nullptr;",
        "}",
        "",
        "}",
        "",
        "std::span<Entry const> Events() {return kEvents;}",
        "std::span<Entry const> Actions() {return kActions;}",
        "std::span<Entry const> Script_Actions() {return kScriptActions;}",
        "Entry const * Event(int id) {return Find_Entry(kEvents, id);}",
        "Entry const * Action(int id) {return Find_Entry(kActions, id);}",
        "Entry const * Script_Action(int id) {return Find_Entry(kScriptActions, id);}",
        "",
        "std::span<Field const> Team_Fields() {return kTeamFields;}",
        "std::span<Field const> House_Fields() {return kHouseFields;}",
        "std::span<Choice const> AI_Conditions() {return kAI_Conditions;}",
        "std::span<Choice const> AI_Compares() {return kAI_Compares;}",
        "std::span<Choice const> AI_Sides() {return kAI_Sides;}",
        "std::span<Choice const> Repeats() {return kRepeats;}",
        "",
        "}",
        "",
    ])
    return "\n".join(lines)


def main() -> int:
    json_path = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_JSON
    cpp_path = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else DEFAULT_CPP
    data = json.loads(json_path.read_text(encoding="utf-8"))
    cpp = generate(data)
    cpp_path.parent.mkdir(parents=True, exist_ok=True)
    with cpp_path.open("w", encoding="utf-8", newline="\n") as fh:
        fh.write(cpp)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

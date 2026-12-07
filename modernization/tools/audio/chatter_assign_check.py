r"""Simulates the unit-chatter engine's voice assignability rule (code/unitchatter.cpp: Profile_For, Eligible_Sets, Answers_Command,
Event_Chain) from the shipped CHATTER.INI and the rules, and lists for every unit type the voices it can get.

Run: py -I chatter_assign_check.py [--ini PATH] [--draft PATH] [--csv OUT.csv]

The rule: a unit type is served by the first profile (in [Profiles] order) whose Units list names it (E1@GDI = only for a house of that side).
Of the profile's voice sets, a set is assignable to the type only if it has a line, of the exact event or a sibling of the same speaker
(Event_Chain), for each of select, move and attack that the type answers in the original game, that is where the rules give the type a
VoiceSelect / VoiceMove / VoiceAttack list with at least one name that exists in the sound list (SOUND.INI, SOUND01.INI). Of those
sets, the type draws one with the sets' weights, or the original voice with the profile's OriginalShare percent (General OriginalShare when
the profile has none) when it has an original voice at all.

Rules layers as the engine loads them: rules.ini, then YRPARITY.INI over it; Firestorm types (FIRESTRM.INI) read from FIRESTRM.INI
first, then YRPARITY.INI. Both stacks are checked and a difference is reported.

The same simulation is run on the draft INI (every line the mapping lists, no check failures removed) to show what the mapper intended;
the shipped INI is what the game will read. Differences are lines or voice sets that failed a build check.
"""
import argparse
import csv
import os
import re
import sys
from collections import OrderedDict, defaultdict

_TOOLS_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _TOOLS_DIR not in sys.path:
    sys.path.insert(0, _TOOLS_DIR)
try:
    from sunpaths import GAME as ROOT, DEV as DEV_ROOT
except ImportError:
    ROOT = r"C:\Westwood\SUN"
    DEV_ROOT = r"C:\Westwood\SUN-dev"

GAME_SRC_E99 = os.path.join(DEV_ROOT, "game-src", "EXPAND99")
CH = os.path.join(DEV_ROOT, r"modernization\audio_library\renegade\chatter")
SOUND_LISTS = [os.path.join(DEV_ROOT, r"modernization\tools\mix\ini\TIBSUN.MIX_A8548FD9__SOUND.INI"),
               os.path.join(DEV_ROOT, r"modernization\tools\mix\ini\EXPAND01.MIX__SOUND01.INI")]

FALLBACK = {"SelectAlert": "Select", "SelectCombat": "Select", "GroupMove": "Move", "Escort": "Move", "Garrison": "Move",
            "Capture": "Move", "GroupAttack": "Attack", "NeedBackup": "UnderFire", "KillVehicle": "Kill", "KillStructure": "Kill",
            "KillStreak": "Kill", "KillStealth": "Kill"}
EXTRA = {"Select": ["SelectAlert", "SelectCombat"], "Move": ["GroupMove", "Escort", "Garrison", "Capture"], "Attack": ["GroupAttack"]}
EVENT_KEYS = {"Select", "SelectAlert", "SelectCombat", "Produced", "Move", "GroupMove", "Attack", "GroupAttack", "Escort", "Garrison",
              "Capture", "EnemySpotted", "Fighting", "UnderFire", "NeedBackup", "FriendlyFire", "AllyDown", "Kill", "KillVehicle",
              "KillStructure", "KillStreak", "KillStealth", "KillBurn", "KillChem", "Crush", "Promoted", "Idle", "IdleAlert", "AlertOver",
              "CombatOver", "IdleDamaged", "Panic", "BombingRun"}
COMMANDS = {"Select", "SelectAlert", "SelectCombat", "Move", "GroupMove", "Escort", "Garrison", "Capture", "Attack", "GroupAttack"}


def chain(ev):
    out = []
    e = ev
    while e and len(out) < 4:
        out.append(e)
        e = FALLBACK.get(e)
    base = out[-1]
    for x in EXTRA.get(base, []):
        if x not in out:
            out.append(x)
    return out


def read_ini(path, upper=False):
    """Sections in order, keys case-insensitive (the engine's INI is); a repeated section merges, a repeated key keeps the last."""
    secs = OrderedDict(); cur = None
    for raw in open(path, encoding="utf-8", errors="replace"):
        ln = raw.split(";", 1)[0].strip() if not raw.lstrip().startswith(";") else ""
        if not ln:
            continue
        m = re.match(r"^\[(.+?)\]", ln)
        if m:
            cur = secs.setdefault(m.group(1).strip().upper(), OrderedDict()); continue
        if cur is not None and "=" in ln:
            k, v = ln.split("=", 1)
            cur[k.strip().upper()] = v.strip()
    return secs


def merge(*layers):
    out = OrderedDict()
    for L in layers:
        for s, kv in L.items():
            out.setdefault(s, OrderedDict()).update(kv)
    return out


def sound_names():
    names = set()
    for p in SOUND_LISTS:
        sl = read_ini(p).get("SOUNDLIST", {})
        names |= {v.strip().upper() for v in sl.values()}
    return names


def voice_counts(rules, sounds, section):
    kv = rules.get(section.upper(), {})
    res = {}
    for key in ("VoiceSelect", "VoiceMove", "VoiceAttack"):
        v = kv.get(key.upper(), "")
        names = [t.strip().upper() for t in v.split(",") if t.strip() and t.strip().upper() != "<NONE>"]
        res[key] = sum(1 for n in names if n in sounds)
    return res


def parse_chatter(path):
    ini = read_ini(path)
    sets = OrderedDict()
    for name in ini.get("VOICESETS", {}).values():
        kv = ini.get(name.upper(), {})
        lines = defaultdict(list)
        for k, v in kv.items():
            base = k.split(".")[0]
            for ev in EVENT_KEYS:
                if ev.upper() == base:
                    lines[ev] += [t.split(":")[0].strip() for t in v.split(",") if t.strip()]
        sets[name] = dict(lines=lines)
    profs = OrderedDict()
    for name in ini.get("PROFILES", {}).values():
        kv = ini.get(name.upper(), {})
        units = []
        for u in kv.get("UNITS", "").split(","):
            u = u.strip()
            if u:
                t, _, s = u.partition("@")
                units.append((t.upper(), s.upper()))
        vs = []
        for one in kv.get("VOICESETS", "").split(","):
            one = one.strip()
            if one:
                n, _, w = one.partition(":")
                vs.append((n.strip(), int(w) if w else 1))
        evs = {e.strip() for e in kv.get("EVENTS", "").split(",") if e.strip()} if "EVENTS" in kv else None
        profs[name] = dict(units=units, sets=vs, share=int(kv["ORIGINALSHARE"]) if "ORIGINALSHARE" in kv else None, events=evs)
    general = ini.get("GENERAL", {})
    return sets, profs, int(general.get("ORIGINALSHARE", 50))


def answers(sets, name, ev):
    s = sets.get(name)
    return bool(s) and any(s["lines"].get(e) for e in chain(ev))


def simulate(sets, profs, default_share, rules, sounds, unit_side):
    """Returns {(type, side): dict(profile, eligible=[(set, weight)], rejected=[(set, why)], share, has_original)}."""
    out = OrderedDict()
    for pn, p in profs.items():
        for t, s in p["units"]:
            key = (t, s)
            if key in out:
                continue
            sections = [t]
            vc = voice_counts(rules, sounds, t)
            elig = []; rej = []
            for sn, w in p["sets"]:
                if sn not in sets:
                    rej.append((sn, "voice set missing")); continue
                miss = [ev for key_, ev in (("VoiceSelect", "Select"), ("VoiceMove", "Move"), ("VoiceAttack", "Attack"))
                        if vc[key_] > 0 and not answers(sets, sn, ev)]
                if miss:
                    rej.append((sn, "no " + "/".join(miss)))
                else:
                    elig.append((sn, w))
            has_orig = any(v > 0 for v in vc.values())
            share = p["share"] if p["share"] is not None and p["share"] >= 0 else default_share
            out[key] = dict(profile=pn, eligible=elig, rejected=rej, share=share, has_original=has_orig, vc=vc,
                            all_sets=[sn for sn, _ in p["sets"]])
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ini", default=os.path.join(GAME_SRC_E99, "CHATTER.INI"))
    ap.add_argument("--draft", default=os.path.join(CH, "CHATTER.draft.ini"))
    ap.add_argument("--csv")
    a = ap.parse_args()
    sounds = sound_names()
    rules_base = read_ini(os.path.join(ROOT, "rules.ini"))
    fs = read_ini(os.path.join(ROOT, "firestrm.ini"))
    yr = read_ini(os.path.join(GAME_SRC_E99, "YRPARITY.INI"))
    htol = read_ini(os.path.join(GAME_SRC_E99, "HTOL.INI"))
    stacks = OrderedDict([("rules+YRPARITY", merge(rules_base, yr)), ("rules+FIRESTRM+YRPARITY+HTOL", merge(rules_base, fs, yr, htol))])
    sets, profs, share = parse_chatter(a.ini)
    dsets, dprofs, dshare = parse_chatter(a.draft)

    # the engine takes the first profile that names a type; a type named by two profiles is a mapping error
    seen = defaultdict(list)
    for pn, p in profs.items():
        for t, s in p["units"]:
            seen[(t, s)].append(pn)
    dups = {k: v for k, v in seen.items() if len(v) > 1}
    print("types named by more than one profile:", dups if dups else "none")

    rows = []
    problems = []
    for stack, rules in stacks.items():
        sim = simulate(sets, profs, share, rules, sounds, None)
        dsim = simulate(dsets, dprofs, dshare, rules, sounds, None)
        for key, r in sim.items():
            d = dsim.get(key)
            ours = [s for s, _ in r["eligible"]]
            intended = [s for s, _ in d["eligible"]] if d else []
            tw = [s for s in ours if s.startswith("TW_")]
            tw_int = [s for s in intended if s.startswith("TW_")]
            lost = [s for s in intended if s not in ours]
            rows.append(dict(stack=stack, unit=key[0] + ("@" + key[1] if key[1] else ""), profile=r["profile"],
                             voices=len(ours), renegade=len(ours) - len(tw), tiberium_wars=len(tw), original=("yes" if r["has_original"] else "no"),
                             original_share=r["share"] if r["has_original"] else "", eligible=" ".join(ours),
                             rejected="; ".join("%s (%s)" % x for x in r["rejected"]),
                             intended_tw=" ".join(tw_int), lost_vs_draft=" ".join(lost),
                             select=r["vc"]["VoiceSelect"], move=r["vc"]["VoiceMove"], attack=r["vc"]["VoiceAttack"]))
            if lost:
                problems.append((stack, key, lost))
    # a unit is "answering with the original voice only" when no set is eligible
    for stack in stacks:
        print("\n== %s ==" % stack)
        print("%-16s %-18s %3s %4s %3s  %s" % ("unit", "profile", "all", "Ren", "TW", "voices (Select/Move/Attack names in rules)"))
        for r in rows:
            if r["stack"] != stack:
                continue
            print("%-16s %-18s %3d %4d %3d  orig:%s%s  S/M/A=%d/%d/%d  %s%s" % (
                r["unit"], r["profile"], r["voices"], r["renegade"], r["tiberium_wars"], r["original"],
                (" %s%%" % r["original_share"]) if r["original_share"] != "" else "", r["select"], r["move"], r["attack"],
                " ".join(s for s in r["eligible"].split() if s.startswith("TW_")),
                ("   REJECTED: " + r["rejected"]) if r["rejected"] else ""))
    print("\nvoice sets of a profile that lose eligibility between draft and shipped INI (a failed line removed a select/move/attack answer):")
    print(problems if problems else "none")
    # the stacks should agree
    a_rows = {r["unit"]: r for r in rows if r["stack"] == "rules+YRPARITY"}
    b_rows = {r["unit"]: r for r in rows if r["stack"] == "rules+FIRESTRM+YRPARITY+HTOL"}
    diff = [(u, a_rows[u]["eligible"], b_rows[u]["eligible"]) for u in a_rows if a_rows[u]["eligible"] != b_rows[u]["eligible"]]
    print("\nunits whose eligible sets differ between the two rules stacks:", diff if diff else "none")
    # event coverage: lines in a set that the profile's Events list silences (reactions only; commands are never silenced)
    print("\nlines of a voice set that no profile using it lets play (event not in the profile's Events, not an order):")
    silent = defaultdict(set)
    for pn, p in profs.items():
        if p["events"] is None:
            continue
        for sn, _ in p["sets"]:
            for ev, ls in sets.get(sn, {"lines": {}})["lines"].items():
                if ls and ev not in COMMANDS and ev != "BombingRun" and ev not in p["events"]:
                    silent[(pn, sn)].add(ev)
    for (pn, sn), evs in silent.items():
        if sn.startswith("TW_"):
            print("  %s / %s: %s" % (pn, sn, ",".join(sorted(evs))))
    if a.csv:
        with open(a.csv, "w", newline="", encoding="utf-8") as fh:
            w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
            w.writeheader(); w.writerows(rows)


if __name__ == "__main__":
    main()

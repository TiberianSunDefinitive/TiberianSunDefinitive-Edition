"""Writes the staged AI.INI of stage 3 (bigger attack teams) from the frozen reference's AI.INI.

The existing team types and triggers stay as they are. New task forces, team types and triggers are added at the end
of their lists, with skirmish-only triggers whose house is <none> (never offered in a campaign mission) and which are
listed in [AINewSeatTriggers], so only a "new" computer seat springs them (code/aitrig.cpp). A unified diff is written
beside the output.

    py -I tools/aimatch/stage3_teams.py --src <WORK>/_scratch/aiov/base-261213/AI.INI --out <folder>/AI.INI
"""

import argparse
import difflib
import os
import re

# side: 1 GDI, 2 Nod. style: the playing style the team is shaped for (by size and cost; the style's cost bias,
# AIPersonality::Trigger_Weight, does the rest). members: (count, type), all built by the war factory alone.
TEAMS = [
    # id suffix, side, style, name, members, script
    ('01', 1, 'raid', 'S3_GDI wolverine raid', [(6, 'SMECH')], '08462780-G'),
    ('02', 1, 'main', 'S3_GDI titan column', [(5, 'MMCH'), (3, 'SMECH')], '08462780-G'),
    ('03', 1, 'heavy', 'S3_GDI titan wave', [(8, 'MMCH'), (2, 'SMECH')], '07F7C5E0-G'),
    ('11', 2, 'raid', 'S3_Nod cycle raid', [(4, 'BIKE'), (2, 'BGGY')], '08462780-G'),
    ('12', 2, 'main', 'S3_Nod tick tank column', [(5, 'TTNK'), (3, 'BIKE')], '08462780-G'),
    ('13', 2, 'heavy', 'S3_Nod tick tank wave', [(8, 'TTNK'), (2, 'BIKE')], '07F7C5E0-G'),
]
SCRIPT_NAMES = {'08462780-G': 'Factories attack', '07F7C5E0-G': 'Base defense attack'}
# Start, lowest, highest (a guess). About 50 attack triggers of weight 40 to 60 are eligible at a pick (total about 3,000
# after the style's cost bias), and a Hard computer picks every 3,375 frames: at 500 the three new teams of a side take
# about half the picks.
WEIGHT = (500, 100, 1000)
HOUSE = {1: 'GDI', 2: 'Nod'}


def ids(suffix):
    return ('0F2410%s-G' % suffix, '0F2411%s-G' % suffix, '0F2412%s-G' % suffix)	# task force, team type, trigger


def section_span(lines, name):
    """First and one-past-last line index of a section's body."""
    start = None
    for i, line in enumerate(lines):
        if line.strip() == '[%s]' % name:
            start = i + 1
            continue
        if start is not None and line.startswith('['):
            return start, i
    return start, len(lines)


def append_to_list(lines, name, values):
    start, end = section_span(lines, name)
    last = start
    top = -1
    for i in range(start, end):
        m = re.match(r'^(\d+)=', lines[i])
        if m:
            last = i + 1
            top = max(top, int(m.group(1)))
    new = ['%d=%s' % (top + 1 + n, v) for n, v in enumerate(values)]
    lines[last:last] = new


def append_entries(lines, name, entries):
    start, end = section_span(lines, name)
    last = start
    for i in range(start, end):
        if lines[i].strip() and not lines[i].startswith(';'):
            last = i + 1
    lines[last:last] = entries


def build(src_text):
    lines = src_text.splitlines()
    existing = set(re.findall(r'^\[([^\]]+)\]', src_text, re.M))
    for suffix, *_ in TEAMS:
        for key in ids(suffix):
            assert key not in existing, key
    lines.insert(0, '; Stage 3 (lane attack-2410): bigger attack teams for "new" computer seats are added at the end of [TaskForces],')
    lines.insert(1, '; [TeamTypes] and [AITriggerTypes], listed in [AINewSeatTriggers]; written by tools/aimatch/stage3_teams.py.')
    append_to_list(lines, 'TaskForces', [ids(t[0])[0] for t in TEAMS])
    append_to_list(lines, 'TeamTypes', [ids(t[0])[1] for t in TEAMS])
    triggers = []
    for suffix, side, style, name, members, script in TEAMS:
        tf, tt, tr = ids(suffix)
        triggers.append('%s=%s,%s,<none>,1,-1,<none>,%s,%d.000000,%d.000000,%d.000000,1,0,%d,0,<none>,1,1,1'
                        % (tr, name, tt, '0' * 64, WEIGHT[0], WEIGHT[1], WEIGHT[2], side))
    append_entries(lines, 'AITriggerTypes', triggers)
    tail = ['']
    for suffix, side, style, name, members, script in TEAMS:
        tf, tt, tr = ids(suffix)
        tail += ['[%s]' % tf, 'Name=%d %s' % (sum(n for n, _ in members), name[3:])]
        tail += ['%d=%d,%s' % (i, n, t) for i, (n, t) in enumerate(members)]
        tail += ['Group=-1', '']
        tail += ['[%s]' % tt, 'Name=%s' % name, 'VeteranLevel=1', 'Loadable=no', 'Full=no', 'Annoyance=no', 'GuardSlower=no',
                 'House=%s' % HOUSE[side], 'Recruiter=no', 'Autocreate=no', 'Prebuild=no', 'Reinforce=no', 'Droppod=no',
                 'Whiner=no', 'LooseRecruit=no', 'Aggressive=yes', 'Suicide=no', 'Priority=12', 'Max=2', 'TechLevel=0',
                 'Group=-1', 'OnTransOnly=no', 'AvoidThreats=yes', 'IonImmune=no', 'TransportsReturnOnUnload=no',
                 'AreTeamMembersRecruitable=yes', 'IsBaseDefense=no', 'OnlyTargetHouseEnemy=yes',
                 'Script=%s' % script, 'TaskForce=%s' % tf, '']
    tail += ['[AINewSeatTriggers]'] + ['%s=yes' % ids(t[0])[2] for t in TEAMS] + ['']
    while lines and not lines[-1].strip():
        lines.pop()
    return '\r\n'.join(lines + tail)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--src', required=True)
    ap.add_argument('--out', required=True)
    a = ap.parse_args()
    with open(a.src, encoding='latin-1', newline='') as f:
        src = f.read()
    out = build(src)
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    with open(a.out, 'w', encoding='latin-1', newline='') as f:
        f.write(out)
    diff = difflib.unified_diff(src.splitlines(), out.splitlines(), 'reference/AI.INI', 'wave-2410/AI.INI', lineterm='')
    with open(a.out + '.diff', 'w', encoding='latin-1', newline='\n') as f:
        f.write('\n'.join(diff) + '\n')
    for suffix, side, style, name, members, script in TEAMS:
        print('%-4s %-6s %-26s size %2d  %s  script %s' % (HOUSE[side], style, name, sum(n for n, _ in members),
              '+'.join('%dx%s' % m for m in members), SCRIPT_NAMES[script]))


if __name__ == '__main__':
    main()

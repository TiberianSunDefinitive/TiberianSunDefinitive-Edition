#!/usr/bin/env python3
"""
Writes the list of every territory on the campaign mission-selection screens: per stage, the region(s)
on offer with the mission they lead to, and which provinces and countries each side holds.

Usage: py territory_list.py <report.json> <fs_report.json> <CAMPAIGNMAP.TXT> <out.txt>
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
import sys, os, re, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tcommon import *
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\mapsel'))
from mix import Mix

SRC = (_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code\\shellmapsel.cpp')


def places():
    out = {}
    for m in re.finditer(r'\{"([A-Z0-9]+)",\s*(-?[\d.]+),\s*(-?[\d.]+),\s*"([^"]+)",\s*(true|false)\}', open(SRC, encoding='latin1').read()):
        out[m.group(1)] = m.group(4)
    return out


def ini_stages(text):
    stages = {}
    cur = None
    for line in text.replace('\r', '').split('\n'):
        line = line.split(';', 1)[0].strip()
        m = re.match(r'^\[(.+)\]$', line)
        if m:
            cur = stages.setdefault(m.group(1).strip(), {})
        elif cur is not None and '=' in line:
            k, v = line.split('=', 1)
            cur[k.strip()] = v.strip()
    return stages


def main():
    report = json.load(open(sys.argv[1]))
    fs = json.load(open(sys.argv[2]))
    st = read_campaign(sys.argv[3])
    pl = places()
    tib = Mix(open(r'C:\Westwood\SUN\TIBSUN.MIX', 'rb').read())
    local = Mix(tib.get('LOCAL.MIX'))
    ini = ini_stages(local.get('MAPSEL.INI').decode('latin1'))
    ini.update(ini_stages(Mix(open(r'C:\Westwood\SUN\expand01.mix', 'rb').read()).get('MAPSEL01.INI').decode('latin1')))
    lines = []
    for label in sorted(st):
        s = st[label]
        keys = sorted({int(k[1:]) for k, _ in s['rings'] if k[0] == 'T'} | {t[0] for t in s['targets']})
        sec = ini.get(label, {})
        lines.append('%s' % label)
        if label in report:
            own = report[label]['owner']
            for side, val in (('GDI holds', 1), ('Nod holds', 2)):
                names = sorted(n for n, o in own.items() if o == val)
                countries = sorted({n.rsplit('(', 1)[1].rstrip(')') for n in names})
                lines.append('  %s: %d provinces in %s' % (side, len(names), ', '.join(countries)))
            for n, key in enumerate(keys):
                names = sorted(nm for nm, o in own.items() if o == 3 + n)
                leads = sec.get(str(key), '?')
                scen = ini.get(leads, {}).get('Scenario', '?').replace('.MAP', '')
                lines.append('  offered %d -> %s (%s, %s): %s' % (key, leads, scen, pl.get(scen, ''), '; '.join(names)))
        elif label in fs:
            lines.append('  held: %s' % ' | '.join(fs[label]['held']))
            key = keys[0]
            leads = sec.get(str(key), '?')
            scen = ini.get(leads, {}).get('Scenario', '?').replace('.MAP', '')
            lines.append('  offered %d -> %s (%s, %s): %s' % (key, leads, scen, pl.get(scen, ''), fs[label]['offered']))
    open(sys.argv[4], 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()

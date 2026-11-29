"""Compare every heal-related rules key: stock (MIX inis) vs current merged data vs snapshots."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import collections, glob, os
def parse(path, d):
    sec = None
    for line in open(path, 'rb').read().decode('latin-1').splitlines():
        line = line.split(';', 1)[0].strip()
        if not line: continue
        if line.startswith('['):
            sec = line[1:line.find(']')].strip().upper(); d.setdefault(sec, collections.OrderedDict())
        elif sec and '=' in line:
            k, v = line.split('=', 1); d[sec][k.strip().upper()] = v.strip()
    return d
I = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\mix\\ini') + os.sep
G = 'C:\\Westwood\\SUN\\'
stock = collections.OrderedDict()
parse(I + 'EXPAND01.MIX__RULES.INI', stock); parse(I + 'EXPAND01.MIX__FIRESTRM.INI', stock)
cur = collections.OrderedDict()
for f in ('rules.ini', 'firestrm.ini', 'YRPARITY.INI'): parse(G + f, cur)
KEYS = {'TIBERIUMHEAL', 'SELFHEALING', 'REPAIRSTEP', 'REPAIRPERCENT', 'REPAIRRATE', 'URepairRate'.upper(), 'IREPAIRRATE', 'IREPAIRSTEP',
        'SELFHEALINFANTRYFRAMES', 'SELFHEALINFANTRYAMOUNT', 'SELFHEALUNITFRAMES', 'SELFHEALUNITAMOUNT', 'CONDITIONGREEN',
        'CONDITIONYELLOW', 'VETERANABILITIES', 'ELITEABILITIES', 'HEALTHRATE', 'STRENGTH', 'HOSPITAL', 'ORGANIC', 'CYBORG',
        'ROBOT', 'TIBERIUMPROOF', 'IMMUNETOTIBERIUM', 'HEALCRATEHEALTH', 'VETERANHEAL', 'ELITEHEAL'}
rows = set()
for src in (stock, cur):
    for s, kv in src.items():
        for k in kv:
            if k in KEYS: rows.add((s, k))
for s, k in sorted(rows):
    a = stock.get(s, {}).get(k); b = cur.get(s, {}).get(k)
    if k == 'STRENGTH' and not any(x in ('yes', 'true') for x in (stock.get(s, {}).get('TIBERIUMHEAL', ''), cur.get(s, {}).get('TIBERIUMHEAL', ''))):
        continue
    flag = '' if a == b else '   <-- CHANGED'
    print('%-10s %-24s stock=%-10s now=%-10s%s' % (s, k, a, b, flag))
# which data files set the changed keys now
print('--- per-file current values for changed keys')
for f in ('rules.ini', 'firestrm.ini', 'YRPARITY.INI'):
    d = parse(G + f, collections.OrderedDict())
    for s, k in sorted(rows):
        if stock.get(s, {}).get(k) != cur.get(s, {}).get(k) and k in d.get(s, {}):
            print(f, s, k, d[s][k])

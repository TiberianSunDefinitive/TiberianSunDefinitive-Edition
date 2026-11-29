import re, sys
secs, cur = {}, None
for path in sys.argv[1:]:
    for line in open(path, encoding='latin-1'):
        line = line.split(';')[0].strip()
        if not line: continue
        m = re.match(r'\[(.+?)\]', line)
        if m: cur = m.group(1); secs.setdefault(cur, {}); continue
        if cur and '=' in line:
            k, v = line.split('=', 1); secs[cur][k.strip()] = v.strip()
for lst in ('InfantryTypes', 'VehicleTypes'):
    print('==', lst)
    for n in secs.get(lst, {}).values():
        s = secs.get(n, {})
        print(n, '|', s.get('Name',''), '| image', s.get('Image', n), '| loco', s.get('Locomotor','')[:9], '| civ', s.get('Civilian',''), '| cyborg', s.get('Cyborg',''), '| owner', s.get('Owner','')[:30], '| weapon', s.get('Primary',''))

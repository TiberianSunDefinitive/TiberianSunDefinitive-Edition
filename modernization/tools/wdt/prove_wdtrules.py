"""Proves that a generated WDTRULES.INI keeps the original three theatres (wave 3300): strips the keys of parts C and
H (CommanderGDI, CommanderNod, Style, Challenge), the [Theatres] section, the [Maps] lines of the new theatres and the
new theatres' sections with their banners, then compares byte for byte with the original file.

Usage: py -X utf8 -I prove_wdtrules.py <generated WDTRULES.INI> [<original WDTRULES.INI>]
       (default original: tools/wdt/original/WDTRULES_90.INI, the 90-territory file of release 26.12.16 as it stood in
       <DEV>/game-src/EXPAND99 until the world tour was merged on 2026-12-15; read only)
For the map file the proof is a prefix: the original WDTMAP_V2.TXT is the first part of the new one byte for byte
(build_world_map.py copies it); `cmp -n <size of the original> <original> <new>` shows it."""
import sys, re
NEW_KEYS = ('CommanderGDI=', 'CommanderNod=', 'Style=', 'Challenge=')
ORIG = ('NorthAmerica', 'Europe', 'Asia')
gen = open(sys.argv[1], 'rb').read().decode('latin-1').split('\r\n')
assert gen[-1] == ''
gen = gen[:-1]
org = open(sys.argv[2] if len(sys.argv) > 2 else 'F:/SUN-DEV/modernization/tools/wdt/original/WDTRULES_90.INI', 'rb').read()
out, sec, keys, new_sections = [], None, 0, set()
skip = False
for ln in gen:
    if ln.startswith('['):
        sec = ln[1:ln.find(']')]
        m = re.match(r'([A-Za-z]+)(\d\d)$', sec)
        skip = sec == 'Theatres' or (m is not None and m.group(1) not in ORIG)
        if skip and m: new_sections.add(m.group(1))
    if ln.startswith('; ') and re.match(r'[A-Za-z]+$', ln[2:]) and ln[2:] not in ORIG and out and out[-1].startswith('; ----'):
        out.pop()          # a new theatre's banner: '; ----', '; <Token>', '; ----'
        new_sections.add(ln[2:])
        skip = 'banner'
        continue
    if skip == 'banner':
        skip = True
        continue
    if skip:
        continue
    if sec == 'Maps' and re.match(r'(\d+)=', ln) and int(ln.split('=')[0]) >= 4:
        continue
    if any(ln.startswith(k) for k in NEW_KEYS):
        keys += 1
        continue
    out.append(ln)
# The new theatres' banner comments sit before their first section: drop a banner whose next section was skipped.
text = '\r\n'.join(out) + '\r\n'
for tok in new_sections:
    text = text.replace('; ----------------------------------------------------------------------------\r\n; %s\r\n; ----------------------------------------------------------------------------\r\n' % tok, '')
data = text.encode('latin-1')
print('keys removed', keys, 'new theatres', sorted(new_sections), 'bytes', len(data), len(org), 'SAME' if data == org else 'DIFF')
if data != org:
    a = data.split(b'\r\n'); b = org.split(b'\r\n')
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            print('first difference at line', i + 1, x[:120], y[:120]); break
sys.exit(0 if data == org else 1)

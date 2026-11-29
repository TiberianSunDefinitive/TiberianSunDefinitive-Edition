"""replace_ini.py (batch 15): swaps the generated Tiberium flora terrain block at the end of
YRPARITY.INI (from the '[TerrainTypes]' that lists 300=TREE01TI to the end of the file) for the
current yrparity_block.ini. The [TiberiumFlora] tunables above it are left untouched.
Backup first: snapshots\\batch15-data\\YRPARITY.INI."""
import os
P = r'C:\Westwood\SUN\YRPARITY.INI'
B = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'yrparity_block.ini')
cur = open(P, 'rb').read().decode('latin-1')
key = '[TerrainTypes]\r\n300=TREE01TI'
i = cur.find(key)
if i < 0:
    raise SystemExit('flora block not found')
tail = cur[i:]
if '[TREE25TC]' not in tail or tail.count('[TerrainTypes]') != 1:
    raise SystemExit('unexpected content after the flora block; refusing')
block = open(B).read().replace('\r\n', '\n').replace('\n', '\r\n')
new = cur[:i] + block + '\r\n'
open(P, 'wb').write(new.encode('latin-1'))
print('replaced', tail.count('\r\n'), '->', block.count('\r\n') + 1, 'lines')

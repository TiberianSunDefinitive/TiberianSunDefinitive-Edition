import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
p = (_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code\\tactical.cpp')
b = open(p, 'rb').read()
bom = b.startswith(b'\xef\xbb\xbf')
if bom: b = b[3:]
s = b.decode('utf-8')
s = s.replace('#include "infantry.h"\r\n#include "globals.h"\r\n', '#include "infantry.h"\r\n#include "infatype.h"\r\n', 1)
open(p, 'wb').write(s.encode('utf-8'))
print('bom removed' if bom else 'no bom', '| infatype included:', '#include "infatype.h"' in s)

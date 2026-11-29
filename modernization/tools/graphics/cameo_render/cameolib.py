"""cameolib -- shared helpers for the full cameo set: the 97-cameo list and access to the original 64x48 cameos."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, sys, re
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = (_SUN_DEV.replace("/", "\\") + '\\modernization')
GFX = ROOT + r'\graphics'
OUT = GFX + r'\_cameo_study\render_own\full_set'
GAME = r'C:\Westwood\SUN'
TOOLS_GFX = ROOT + r'\tools\graphics'

CAMEOS = """APCHICON APCICON APWRICON ARTYICON BGGYICON BRRKICON CHAMICON CHEMICON CLCKICON CRRYICON CYBCICON CYBIICON CYCLICON
DETNICON E1ICON E2ICON E4ICON EMPICON ENGNICON FIXICON FSDICON FSPICON FSTDICON GAT2ICON GATEICON GOSTICON HANDICON HARVICON
HELIICON HMECICON HOVRICON IONCICON JJETICON JUGGICON LASRICON LIMPICON LITEICON LPSTICON MCVICON MEDIICON MEMPICON MLTIICON
MMCHICON MSSLICON MSTLICON MUTCICON MWARICON NGA2ICON NGATICON NHPDICON NPWRICON NRADICON NSPTICON NTCHICON NWALICON NWEPICON
OBLIICON OBMBICON ORCAICON OTRNICON PAVEICON PLTICON PLUGICON PODSICON POWRICON PROICON PULSICON RAD1ICON RAD2ICON RAD3ICON
RADRICON RBOTICON REAPICON REFICON SAMICON SAPCICON SBAGICON SILOICON SMCHICON SONIICON SPOTICON STNKICON SUBTICON TECHICON
TICKICON TMPLICON TOWRICON TURBICON TWR1ICON TWR2ICON TWR3ICON UMAGICON WALLICON WASTICON WEAPICON WEATICON WEEDICON""".split()


def orig_cameo(name):
    """original 64x48 cameo as RGB PIL image (index 0 -> black)."""
    p = os.path.join(GFX, 'cameos', name, name + '.SHP', 'frame_0000.png')
    if os.path.exists(p):
        return Image.open(p).convert('RGB')
    if name in ('NSPTICON', 'OBLIICON'):
        sys.path.insert(0, TOOLS_GFX); sys.path.insert(0, ROOT + r'\tools\mix')
        import gcommon as gc
        d = open(GAME + r'\NSPTICON.SHP' if name == 'NSPTICON' else OUT + r'\_src\OBLIICON.SHP', 'rb').read()
        W, H, fr = gc.read_shp(d)
        pal = gc.pal_from_bytes(open(GFX + r'\palettes\CAMEO.PAL', 'rb').read())
        rgba, _ = gc.shp_frame_rgba_mask(fr[0], pal, False)
        return Image.frombytes('RGBA', (fr[0]['w'], fr[0]['h']), bytes(rgba)).convert('RGB')
    raise FileNotFoundError(name)

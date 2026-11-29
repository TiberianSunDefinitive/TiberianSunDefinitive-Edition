"""voxset -- voxel parts and poses for every voxel cameo.  pose = (heading deg, elevation deg); see make_full_set.py for use."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os
import vox_render as vr
Pt = vr.Part
SRC = (_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics\\_cameo_study\\render_own\\full_set\\_src')
VX = (_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics\\voxels')
vr.ALIASES['REPAIR'] = (SRC + r'\REPAIR.VXL', VX + r'\REPAIR\REPAIR.HVA')
vr.ALIASES['M_EMP'] = (VX + r'\M_EMP\M_EMP.VXL', SRC + r'\M_EMP.HVA')


def parts(cameo):
    return {
        'APCHICON': [Pt('APACHE')],
        'APCICON': [Pt('APC')],
        'ARTYICON': [Pt('ART2'), Pt('ART2TUR', offset=(-7, 0, 0)), Pt('ART2BARL', offset=(-7, 0, 0))],
        'BGGYICON': [Pt('BGGY')],
        'CRRYICON': [Pt('ORCATRAN')],
        'CYCLICON': [Pt('BIKE')],
        'HARVICON': [Pt('HARV')],
        'HMECICON': [Pt('HMEC', frame=0)],
        'HOVRICON': [Pt('HVR'), Pt('HVRTUR', offset=(-8, 0, 0))],
        'LPSTICON': [Pt('LPST')],
        'MCVICON': [Pt('MCV')],
        'MEMPICON': [Pt('M_EMP')],
        'MSTLICON': [Pt('SGEN')],
        'MWARICON': [Pt('MWAR_NOD')],
        'OBMBICON': [Pt('ORCAB')],
        'ORCAICON': [Pt('ORCA')],
        'OTRNICON': [Pt('TRNSPORT')],
        'PROICON': [Pt('SCRIN')],
        'RBOTICON': [Pt('REPAIR')],
        'SAPCICON': [Pt('SAPC')],
        'SONIICON': [Pt('SONIC'), Pt('SONICTUR', offset=(-8, 0, 0))],
        'STNKICON': [Pt('STNK')],
        'SUBTICON': [Pt('SUBTANK')],
        'TICKICON': [Pt('TTNK'), Pt('TTNKTUR', offset=(8, 0, 0)), Pt('TTNKBARL', offset=(8, 0, 0))],
        'WEEDICON': [Pt('WEED')],
    }[cameo]


VOXCAMEOS = ['APCHICON', 'APCICON', 'ARTYICON', 'BGGYICON', 'CRRYICON', 'CYCLICON', 'HARVICON', 'HMECICON', 'HOVRICON', 'LPSTICON', 'MCVICON',
             'MEMPICON', 'MSTLICON', 'MWARICON', 'OBMBICON', 'ORCAICON', 'OTRNICON', 'PROICON', 'RBOTICON', 'SAPCICON', 'SONIICON',
             'STNKICON', 'SUBTICON', 'TICKICON', 'WEEDICON']
SKY = {'APCHICON', 'CRRYICON', 'OBMBICON', 'ORCAICON', 'OTRNICON', 'PROICON'}

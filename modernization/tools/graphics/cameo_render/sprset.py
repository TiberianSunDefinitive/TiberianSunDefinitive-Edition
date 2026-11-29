"""sprset -- which game sprite (SHP frames) stands in for each sprite-only cameo.  None = no usable sprite (use the original-based route)."""
import os, json
import cameolib as cl

G = cl.GFX


def _shp(cat, grp, shp=None):
    shp = shp or grp
    return os.path.join(G, cat, grp, shp + '.SHP')


# bib (ground slab, drawn under the building) and animation overlays (drawn over it, frame 0), from art.ini BibShape / ActiveAnim*
BIB = dict(GADEPT='GADEPTBB', GAHPAD='GAHPADBB', NAHPAD='NAHPADBB')      # only the pads the cameos show (the factory bibs are not in the cameos)
ANIMS = dict(NAAPWR=['NAAPWR_A'], NASTLH=['NASTLH_A'], GADEPT=['GADEPT_A'], GAFIRE=['GAFIRE_C', 'GAFIRE_B'], GAHPAD=['GAHPAD_A'],
             NAHAND=['NAHAND_A', 'NAHAND_B'], NAPOST=['NAPOST_A', 'NAPOST_B'], NAMISL=['NAMISL_B'], NAHPAD=['NAHPAD_A'], NAPOWR=['NAPOWR_A'],
             NARADR=['NARADR_A'], GASPOT=['GASPOT_A'], NATECH=['NATECH_A'], NAOBEL=['NAOBEL_A', 'NAOBEL_B'], GAPLUG=['GAPLUG_A', 'GAPLUG_B', 'GAPLUG_C'],
             GAPOWR=['GAPOWR_A'], GARADR=['GARADR_A'], NAREFN=['NAREFN_C', 'NAREFN_B'], GASILO=['GASILO_B'], GATECH=['GATECH_A'],
             NATMPL=['NATMPL_A'], GACTWR=['GACTWR_A'], NAWAST=['NAWAST_A', 'NAWAST_B'], GAWEAP=['GAWEAP_A', 'GAWEAP_B', 'GAWEAP_C'])
NOANIM = set()      # building groups whose overlays looked wrong when checked (filled by hand)


def bld(grp, frame=0, shadow=None, extra=()):
    folder = _shp('buildings', grp)
    n = json.load(open(os.path.join(folder, 'meta.json')))['frame_count']
    sh = shadow if shadow is not None else (3 if n == 6 else None)
    layers = []
    bp = os.path.join(G, 'buildings', grp, BIB.get(grp, 'x') + '.SHP')
    if grp in BIB and os.path.exists(bp):
        layers.append(dict(shp=bp, frame=0, raw=True))
    layers.append(dict(shp=folder, frame=frame))
    if grp not in NOANIM:
        for a in ANIMS.get(grp, []):
            ap = os.path.join(G, 'anims', a, a + '.SHP')
            if os.path.exists(os.path.join(ap, 'meta.json')):
                layers.append(dict(shp=ap, frame=0, raw=True))
    layers += [dict(shp=_shp('buildings', g), frame=f) for g, f in extra]
    d = dict(layers=layers, kind='bld')
    if sh is not None:
        d['shadow'] = [dict(shp=folder, frame=sh)]
    return d


def unit(cat, grp, frame, extra=(), **kw):
    folder = _shp(cat, grp)
    n = json.load(open(os.path.join(folder, 'meta.json')))['frame_count']
    d = dict(layers=[dict(shp=folder, frame=frame)], kind='unit', shadow=[dict(shp=folder, frame=frame + n // 2, sub=True)])
    d.update(kw)
    return d


BLD = dict(APWR='NAAPWR', BRRK='GAPILE', CLCK='NASTLH', FIX='GADEPT', FSD='GAFIRE', GATE='GAGATE_A', GAT2='GAGATE_B', HELI='GAHPAD',
           HAND='NAHAND', LASR='NAPOST', MSSL='NAMISL', NGA2='NAGATE_B', NGAT='NAGATE_A', NHPD='NAHPAD', NPWR='NAPOWR', NRAD='NARADR',
           SPOT='GASPOT', NSPT='GASPOT', NTCH='NATECH', NWEP='NAWEAP', OBLI='NAOBEL', PLT='NALASR', PLUG='GAPLUG', POWR='GAPOWR',
           RADR='GARADR', REF='NAREFN', SAM='NASAM', SILO='GASILO', TECH='GATECH', TMPL='NATMPL', TOWR='GACTWR', WAST='NAWAST',
           WEAP='GAWEAP', LITE='GALITE', EMP='NAPULS', WALL='GAWALL', NWAL='NAWALL', SBAG='GASAND', FSP='GAFSDF')

# infantry: cameo -> (group, facing frame)
INF = dict(E1=('E1', 3), E2=('E2', 3), E4=('E3', 3), ENGN=('ENGINEER', 4), GOST=('GHOST', 3), JJET=('JUMPJET', 4), MEDI=('MEDIC', 4),
           CYBI=('CYBORG', 3), CYBC=('CYC2', 3), CHAM=('MHIJACK', 3), WEAT=('CHAMSPY', 3), UMAG=('UMAGON', 3))
UNITS = dict(SMCH=('SMECH', 84), MMCH=('MMCH', 3), JUGG=('JUGGER', 3), LIMP=('LIMPED', 0), REAP=('REAPER', 4))
# explicit per-cameo overrides: dict(frame=..) for buildings
BFRAME = {}


def spec(cam):
    k = cam[:-4]
    if k in BLD:
        d = bld(BLD[k], BFRAME.get(k, 0))
        if k in ('SPOT', 'NSPT'):       # the cameos show the searchlight beam: soft cone from the lamp toward the lower left
            d['beam'] = dict(lamp=(0.5, 0.05), angle=128, length=130)
        if k == 'SILO':                 # the cameo's dome is blue-grey; the sprite's dome is brown (not a remap colour): re-tint it by colour class
            d['recolor'] = 'silo_dome'
        return d
    if k in INF:
        g, f = INF[k]
        return unit('infantry', g, f)
    if k in UNITS:
        g, f = UNITS[k]
        return unit('units', g, f)
    return None

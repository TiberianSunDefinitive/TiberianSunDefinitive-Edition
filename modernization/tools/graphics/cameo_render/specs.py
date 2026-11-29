"""specs -- per-cameo subject table for the full 97-cameo set.

THEME  : which faction backdrop (gdi / nod / forgotten)
VOX    : voxel subjects: parts (model, offset), house colour side, pose (heading deg, elevation deg), framing
Everything else is a sprite subject (see SPR in sprites.py) or an original-on-new-backdrop subject.
"""
P = None  # filled by build (vr.Part)

# theme per cameo: gdi / nod / forgotten.  Rule: the cameo's depicted side (rules.ini Owner and house colour); items with
# both owners and super weapons without a side go by what they depict; Forgotten = mutants, neutral/shared infrastructure.
THEME = {}
for n in """BRRK TECH POWR RADR PLUG WEAP TOWR TWR1 TWR2 TWR3 FIX FSD FSP GATE GAT2 HELI WALL TURB RAD1 RAD2 RAD3 SPOT
APC HMEC HOVR MMCH SMCH SONI JUGG MEMP OBMB ORCA OTRN CRRY E2 GOST JJET MEDI UMAG FSTD IONC PODS""".split():
    THEME[n + 'ICON'] = 'gdi'
for n in """APCH APWR ARTY BGGY CHAM CLCK CYBC CYBI CYCL E4 HAND LASR LIMP MSSL MSTL MWAR NGA2 NGAT NHPD NPWR NRAD NSPT NTCH NWAL NWEP OBLI
PLT PRO RBOT REAP SAM SAPC STNK SUBT TICK TMPL WAST WEAT WEED CHEM MLTI""".split():
    THEME[n + 'ICON'] = 'nod'
for n in "E1 ENGN HARV LPST MCV EMP PULS PAVE SBAG SILO LITE REF MUTC DETN".split():
    THEME[n + 'ICON'] = 'forgotten'

# house-colour side for voxel renders: the originals use GDI gold for GDI and shared items, Nod red for Nod
SIDE = {c: ('Nod' if THEME[c] == 'nod' else 'GDI') for c in THEME}

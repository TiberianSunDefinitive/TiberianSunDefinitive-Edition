"""append_ini.py: appends the Tiberium flora section + generated terrain types to YRPARITY.INI
(once; refuses if already present). Backup: snapshots\\batch14-data\\YRPARITY.INI.pre-tibflora."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
P = r'C:\Westwood\SUN\YRPARITY.INI'
cur = open(P, 'rb').read().decode('latin-1')
if '[TiberiumFlora]' in cur:
    raise SystemExit('already present')
head = r"""
; ----------------------------------------------------------------------------
; 14. Tiberium flora (batch 14): trees and bushes mutate after Tiberium exposure
; ----------------------------------------------------------------------------
; Every TREE01..TREE25 near Tiberium accumulates exposure (cells within Radius,
; Tiberium growth stage 1-12 x closeness weight 3/2/1, veins = VeinExposure).
; At a randomized threshold (sim RNG, drawn on first exposure) it turns into
; TREEnnTI (infested), later TREEnnTC (crystallized). Mutated trees seed a
; stage-0 Tiberium patch in an empty adjacent cell now and then. Art: loose
; TREEnnTI/TREEnnTC .TEM/.SNO in the game folder (tools\tibflora\build_art.py).
; Timing at 15 logic frames/s with VisitInterval=45 (one visit per 3 s):
;   field-edge tree ~4-12 min to infest, ~6-20 min more to crystallize.
[TiberiumFlora]
Enabled=yes
VisitInterval=45                        ; frames between visits of one tree (slice of the list per frame)
Radius=2                                ; cells scanned around the tree
MinSample=12                            ; weaker exposure per visit does not count (and slowly decays)
VeinExposure=6                          ; a vein cell counts like a stage-6 Tiberium cell
InfestThresholdMin=18000                ; randomized threshold, normal -> infested
InfestThresholdMax=54000
CrystalThresholdMin=30000               ; randomized threshold, infested -> crystallized
CrystalThresholdMax=90000
InfestedSelfExposure=24                 ; infested trees keep ripening slowly on their own
InfestedSeedChance=4                    ; per-mille per visit (~1 seed / 12 min)
CrystalSeedChance=15                    ; per-mille per visit (~1 seed / 3.3 min)

"""
block = open((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\tibflora\\yrparity_block.ini')).read()
text = head + block + '\n'
if not cur.endswith('\n'):
    text = '\n' + text
text = text.replace('\r\n', '\n').replace('\n', '\r\n')
with open(P, 'ab') as f:
    f.write(text.encode('latin-1'))
print('appended', text.count('\r\n'), 'lines')

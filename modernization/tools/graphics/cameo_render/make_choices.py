"""make_choices -- the per-cameo method, grade and reason table (writes choices.json next to it). Edit here, then run make_full_set.py final."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cameolib as cl

VOX = {
    'APCHICON': ('acceptable', 'Harpy voxel (APACHE.VXL has no rotor section and the library has no rotor model) with a procedural rotor disc, motion-blurred blades and hub drawn at the mast; smaller and softer than the cameo.'),
    'APCICON': ('good', 'Clean smoothed render, same three-quarter pose and size as the cameo; less hull detail than the pre-rendered original.'),
    'ARTYICON': ('acceptable', 'Hull + turret + barrel assembled; pose approximates the cameo, the voxel barrel is shorter and blockier than the cameo gun.'),
    'BGGYICON': ('acceptable', 'Right subject and pose; the game voxel is a simpler buggy without the cameo track and guard detail.'),
    'CRRYICON': ('acceptable', 'Orca Transport voxel on the GDI sky backdrop; the cameo is a longer, more detailed pre-render, pose close.'),
    'CYCLICON': ('acceptable', 'Attack Cycle matches colours; the voxel bike is chunkier and seen from a different side than the cameo. No longer clipped by the frame.'),
    'HARVICON': ('good', 'Harvester with claws and hopper, framed like the cameo.'),
    'HMECICON': ('acceptable', 'Mammoth Mk II, all 13 sections from HVA frame 0; no longer clipped at the top; the cameo is a more spindly pre-render.'),
    'HOVRICON': ('weak', 'Hover MLRS: the game voxel really is a hull with a turret whose launchers are two upright tubes (HVRTUR); dark indices are lifted so they read as metal, but the red-lit rocket pods of the cameo are not in the game model and cannot be made without art the game does not have.'),
    'LPSTICON': ('weak', 'Folded crane truck: LPST.VXL is a single section, no mast part exists, so the raised mast of the cameo cannot be rendered; the original cut-out is used instead.'),
    'MCVICON': ('good', 'MCV with the large rear roll, framed like the cameo.'),
    'MEMPICON': ('weak', 'M_EMP.VXL is a different vehicle (flat platform with boxes), not the cameo tracked tank with the glowing dish; the original cut-out is used.'),
    'MSTLICON': ('acceptable', 'Mobile Stealth Generator in the Nod charcoal ramp (same as STNK); the blue emissive dome is a procedural overlay at the dome position.'),
    'MWARICON': ('acceptable', 'Mobile War Factory voxel, pose and size matched; blockier and a different silhouette than the cameo truck.'),
    'OBMBICON': ('acceptable', 'Orca Bomber on the sky variant; cockpit glass palette violet replaced by a dark blue-grey; the cameo is a lower, longer pre-render.'),
    'ORCAICON': ('acceptable', 'Orca Fighter on the sky variant with the shared GDI ramp; the voxel is compact so it fills less of the frame than the cameo.'),
    'OTRNICON': ('good', 'Carryall with four rotor pods, framed like the original.'),
    'PROICON': ('weak', 'Banshee: the SCRIN voxel is a thick, rounded slab, so it still reads as a soft red-grey craft rather than the swept wing of the cameo.'),
    'RBOTICON': ('acceptable', 'Repair vehicle from REPAIR.VXL; the cameo repair arm is not in the voxel, so it reads as a generic red tank.'),
    'SAPCICON': ('good', 'Subterranean APC with drill nose, pose close to the cameo.'),
    'SONIICON': ('acceptable', 'Disruptor hull + both SONICTUR layers; the cameo emitter dish is a pre-rendered effect the voxel only approximates.'),
    'STNKICON': ('acceptable', 'Lower pose (elevation 27) with cyan sensor lights added as emissive dots; still blockier than the cameo.'),
    'SUBTICON': ('weak', "Devil's Tongue: SUBTANK.VXL is a plain slab with simple tracks and has no flame tank or drill identity; the original cut-out is used."),
    'TICKICON': ('acceptable', 'Tick Tank with turret and barrel; 6x supersampling + unsharp; the cameo has far more battle-worn detail.'),
    'WEEDICON': ('acceptable', 'Weed Eater, correct model and Nod colours, no longer clipped by the left edge.'),
}
VOX_ALT = ('LPSTICON', 'MEMPICON', 'SUBTICON')     # the voxel is the wrong subject: use the original cut-out instead

SPR = {
    'APWR': ('good', 'Sprite with the power-station animation overlay, fills the frame.'),
    'BRRK': ('acceptable', 'Sprite is wide and low; fills the frame now; the cameo shows the flag.'),
    'CLCK': ('good', 'Dome and spikes from the building sprite plus its animation.'),
    'FIX': ('acceptable', "Pad drawn with the BibShape slab; looks different from the cameo's plain grey disc."),
    'FSD': ('good', 'Firestorm generator with its energy animation.'),
    'GATE': ('acceptable', 'Gate sprite, thin; fills the width.'), 'GAT2': ('acceptable', 'Gate sprite, thin; fills the width.'),
    'HELI': ('good', 'Helipad with its bib slab and animation parts.'),
    'MSSL': ('acceptable', 'Doors closed in the sprite; the cameo shows them open at a closer angle.'),
    'NGA2': ('acceptable', 'Gate sprite; fills the width.'), 'NGAT': ('acceptable', 'Gate sprite; fills the width.'),
    'NHPD': ('acceptable', 'Nod helipad with bib and animation, now scaled to the frame.'),
    'NPWR': ('good', 'Power plant sprite with animation.'), 'NRAD': ('good', 'Radar with the dish animation overlay.'),
    'NSPT': ('good', 'Light tower with the searchlight cone added (red-tinted).'), 'NTCH': ('good', 'Tech center with its overlay.'),
    'NWEP': ('good', 'War factory sprite, framed like the cameo.'),
    'OBLI': ('good', 'Obelisk with laser animation parts.'), 'PLUG': ('acceptable', 'Upgrade center scaled to about 92 percent of the width.'),
    'POWR': ('good', 'Power plant with its animation.'), 'RADR': ('acceptable', 'Radar tower scaled to the frame; the sprite is a lower view than the cameo.'),
    'SILO': ('acceptable', 'Silo sprite scaled to the frame; the sprite dome is brown, re-tinted blue-grey by colour class to match the cameo.'),
    'SPOT': ('good', 'Light tower with the searchlight cone added (warm).'),
    'TECH': ('good', 'Tech center.'), 'TOWR': ('good', 'Component tower.'),
    'WAST': ('acceptable', 'Waste facility sprite with animation overlays, now scaled to fill the frame (was 30 percent); the cameo also shows loose barrels.'),
    'WEAP': ('good', 'Weapons factory sprite, matches the cameo framing.'),
}

ALT = {
    'CHAM': 'Mutant Hijacker: sprite is a 15x30 px figure; the cameo is a close-up portrait, so the original cut-out is better.',
    'CYBC': 'Cyborg Commando: the sprite is far smaller than the close-up cameo; original cut-out used.',
    'CYBI': 'Cyborg: original cut-out with the median-backdrop subtraction; legs and rifle are now solid.',
    'E1': 'Light Infantry: sprite is a 15x20 px figure in another pose; original cut-out used (user directive: pose and zoom match the original).',
    'E2': 'Disc Thrower: original cut-out (sprite too small).', 'E4': 'Rocket Infantry: original cut-out.',
    'ENGN': 'Engineer: original cut-out.', 'GOST': 'Ghost Stalker portrait cut from its green grid with the exact grid palette.',
    'JJET': 'Jumpjet: original cut-out; the dark flame region is partly lost.',
    'MEDI': 'Medic: original cut-out.', 'UMAG': 'Umagon portrait cut from its green grid with the exact grid palette.',
    'WEAT': 'Chem spray infantry: original cut-out.', 'MUTC': 'Three mutant portraits: whole cameo kept, grid backdrop replaced.',
    'MMCH': 'Titan: the SHP is legs only (the gun is the voxel MMCHBARL), so the original cut-out is used; a few dark leg pixels lost.',
    'JUGG': 'Juggernaut: the sprite is a 20 px walker; original cut-out used, mud under the feet peeled, a few dark leg pixels lost.',
    'LIMP': 'Limpet drone: original cut-out.', 'REAP': 'Cyborg Reaper: original cut-out.',
    'EMP': 'EMP Cannon: the building sprite lacks its voxel turret, original cut-out used.',
    'FSP': 'Firestorm wall: the sprite is 29x16 px; original cut-out used.',
    'HAND': 'Hand of Nod: original cut-out; the sprite is sparse red outlines. A little floor-coloured debris remains under the right edge.',
    'LASR': 'Laser fence post: the sprite shows only the post, the cameo shows the beams; original cut-out.',
    'LITE': 'Light post: original cut-out.', 'NWAL': 'Nod wall: the sprite is a few pixels of wall pieces, original cut-out used.',
    'PLT': 'Nod laser turret: its gun is a voxel (LASER), the sprite is only the base; original cut-out used.',
    'REF': 'Refinery: original cut-out (the sprite is a smaller, different view).',
    'TMPL': 'Temple of Nod: original cut-out; the sprite is a different angle and smaller than the cameo crop.',
    'WALL': 'Concrete wall: the sprite is a few pixels, original cut-out used.',
    'SAM': 'SAM site: the sprite lacks its missile launcher; original cut-out; the base triangle is slightly speckled.',
    'SMCH': 'Wolverine: the sprite is 19x30 px, the original cut-out is far clearer.',
    'CHEM': 'Super weapon icon: the whole missile is kept, the grid is removed by its exact palette, so the solid green body survives.',
    'DETN': 'Hunter-Seeker special icon: droid cut-out, the reticle is redrawn as a clean vector overlay (ring, ticks, crosshair, red sector).',
    'FSTD': 'Super weapon icon, original cut-out.', 'IONC': 'Ion Cannon icon: original cut-out; the black patch is gone, thin struts intact.',
    'MLTI': 'Multi-Missile icon, original cut-out.',
    'PAVE': 'Pavement: grey slab only (the dark soil that read as table legs is dropped); the slab edge is slightly washed.',
    'PODS': 'Drop Pod icon: original cut-out; the black wall slab is gone, thin legs partly lost.',
    'PULS': 'E.M. Pulse icon, original cut-out; now on the neutral theme like the EMP Cannon.',
    'RAD1': 'Radar plug upgrade icon: whole building + pad + arrow kept; slight mud fringe at the bottom edge.',
    'RAD2': 'Radar plug upgrade icon: whole building + pad + arrow kept; slight mud fringe at the bottom edge.',
    'RAD3': 'Radar plug upgrade icon: whole building + pad + arrow kept; slight mud fringe at the bottom edge.',
    'TURB': 'Power turbine upgrade icon: all three turbines + arrow kept; slight mud fringe at the base.',
    'TWR1': 'Tower upgrade icon: gun, arrow and pad kept, but the near-black gun barrels are partly transparent because they match the old black wall, and the pad has floor-coloured flecks.',
    'TWR2': 'Tower upgrade icon: gun and arrow kept, but the pad is thinned by the mud peel and still has a few floor-coloured flecks at its sides, so it reads as damaged.',
    'TWR3': 'Tower upgrade icon: gun and arrow kept, but the pad is thinned by the mud peel and still has a few floor-coloured flecks at its sides, so it reads as damaged.',
    'LPST': 'Mobile Sensor Array: original cut-out (the voxel is the folded crane truck, no mast).',
    'MEMP': 'Mobile EMP: original cut-out (the voxel is a different vehicle).',
    'SUBT': "Devil's Tongue: original cut-out (the voxel is a plain slab).",
}
ALT_GRADE = dict(TWR1='weak', TWR2='weak', TWR3='weak')

ch = {}
for c, (g, n) in VOX.items():
    if c in VOX_ALT:
        ch[c] = dict(method='alt', grade='acceptable', note=ALT[c[:-4]])
    else:
        ch[c] = dict(method='vox', grade=g, note=n)
for c in cl.CAMEOS:
    k = c[:-4]
    if c in ch:
        continue
    if k in SPR:
        g, n = SPR[k]; ch[c] = dict(method='spr', grade=g, note=n)
    elif k == 'SBAG':
        ch[c] = dict(method='proc', grade='acceptable', note='Procedural: two courses of rounded pillow sandbags (height field, lit and ambient-occluded, tied ends), colours from the original; reads as sandbags but is a clean stand-in, not the cameo drawing.')
    else:
        ch[c] = dict(method='alt', grade=ALT_GRADE.get(k, 'acceptable'), note=ALT.get(k, 'Original cameo cut-out on the new backdrop.'))
json.dump(ch, open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'choices.json'), 'w'), indent=1)
print(len(ch), {m: sum(1 for v in ch.values() if v['method'] == m) for m in ('vox', 'spr', 'proc', 'alt')})

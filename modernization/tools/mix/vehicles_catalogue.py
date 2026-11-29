"""vehicles_catalogue -- write vehicles/CATALOGUE.md and vehicles/items.json for the abandoned-asset sweep (vehicles lane).

The per-item findings below were checked by hand (rules, art, maps, engine source; see CATALOGUE.md "Method").
File sizes, containers and ids are read from the info.json that vehicles_abandoned.py wrote beside each item.
Usage: py -I vehicles_catalogue.py
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import json, os

ROOT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\assets\\abandoned\\vehicles')
CNCNZ = 'https://cncnz.com/features/command-conquer-trivia/3/'
CNCNZ_C = ('CNCNZ trivia #24 "Residual Units in the Tiberian Sun Beta" lists light, medium and heavy tanks, a flame tank, '
           'Longbow and Hind helicopters, an APC, an MLRS, a mine-layer, a mobile radar jammer, a probe, a Chinook '
           '("wrong palette") and an unfinished Devil\'s Tongue as leftovers in TIBSUN.MIX (%s)' % CNCNZ)
EV_NONE = ('No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, '
           'AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team '
           'labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree')

# name: dict(cls, what, origin, covered, complete, missing, evidence, effort, effort_why, seen, abandoned)
I = {
 '1TNK': dict(cls='vehicle', abandoned=True, covered='B4',
   what='Light tank: tracked hull (section "B-BODY"), small turret with two whip antennas ("TURRET BODY01"), short barrel ("BARREL01").',
   origin='Red Alert 1 unit id 1TNK (Light Tank) reused for an early Tiberian Sun voxel; the model itself is a TS-era 3ds Max export (HVA header "C:\\3DSMAX\\MESHE"), not an RA asset. ' + CNCNZ_C,
   seen='Low tracked tank in remap yellow, grey/orange turret block with two black antennas and a thin black barrel; reads as a light tank at every facing.',
   complete='Body, turret and barrel voxels with valid one-frame HVAs. No rules, art, cameo or voice.',
   missing='rules and art sections, cameo, voice set, list entry', evidence=EV_NONE,
   effort='medium', effort_why='Rules/art are INI work, but a new cameo is needed and the unit needs a role/balance; ART TurretOffset has to be fitted (render assembles at offset 0).'),
 '2TNK': dict(cls='vehicle', abandoned=True, covered='B4',
   what='Medium tank: long hull ("MAIN HULL"), flat turret ("TURRET"), long barrel ("BARREL ASSEMBLY").',
   origin='Red Alert 1 id 2TNK (Medium Tank); TS-era voxel. ' + CNCNZ_C,
   seen='A modern MBT shape (Abrams-like) all in remap yellow with a long black gun; the most finished-looking of the tanks.',
   complete='Body, turret, barrel, HVAs present. No rules, art, cameo or voice.',
   missing='rules, art, cameo, voice', evidence=EV_NONE, effort='medium', effort_why='Same as 1TNK: INI work plus a cameo.'),
 '3TNK': dict(cls='vehicle', abandoned=True, covered='B4',
   what='Heavy tank with twin barrels: hull ("BMOUNTS"), turret ("TURRET"), twin-gun barrel part ("GBOOT01").',
   origin='Red Alert 1 id 3TNK (Heavy Tank); TS-era voxel. ' + CNCNZ_C,
   seen='Tracked hull with a twin-barrel turret and two large black blocks at the rear deck; recognisably a twin-gun heavy tank.',
   complete='Body, turret, barrel, HVAs present (cut_features.md B4 says 3TNKBARL.HVA is missing; it is present: TIBSUN.MIX/LOCAL.MIX, 88 bytes, 1 frame, 1 section). No rules, art, cameo or voice.',
   missing='rules, art, cameo, voice', evidence=EV_NONE, effort='medium', effort_why='INI work plus a cameo.'),
 'ARTY': dict(cls='vehicle', abandoned=True, covered='B4',
   what='Self-propelled artillery: tracked hull ("MOBILE ARTILLER") and a long howitzer on a pivot ("PIVOT CAM01", stored as the BARL part; there is no TUR).',
   origin='Tiberian Dawn / Red Alert 1 id ARTY (Artillery); TS-era voxel. Not named in the CNCNZ list; the shipped Nod Artillery is ART2 (art [ART2] Cameo=ARTYICON, so ARTYICON is used and is not this unit\'s).',
   seen='Flat tracked chassis with a large black gun on a raised mount; a clean SP-gun silhouette.',
   complete='Body and barrel with HVAs; no turret part (the gun would have to be the turret or a fixed barrel). No rules, art, cameo or voice.',
   missing='rules, art, cameo, voice; a decision on how the barrel is mounted', evidence=EV_NONE,
   effort='medium', effort_why='INI work and a cameo; the gun has no TUR so it fires fixed-forward or needs a re-split.'),
 'HELI': dict(cls='aircraft', abandoned=True, covered='B4, B10',
   what='Attack helicopter. Its only section is named "APACHE"; four-blade main rotor modelled into the voxel.',
   origin='Red Alert 1 id HELI is the Longbow (an AH-64 Apache); the internal section name "APACHE" agrees. CNCNZ #24 lists a "Longbow" (%s). cut_features.md B4 says no Longbow file was found: this is it.' % CNCNZ,
   seen='Orange (non-remap) fuselage with a static black four-blade rotor with yellow tips; the tail boom and stub wings are visible. The orange looks like a palette mismatch rather than intended colour.',
   complete='Body and HVA (one section, rotor fused into the hull). No rules, art, cameo, voice. The shipped Harpy uses APACHE.VXL, not this.',
   missing='rules, art, cameo, voice; a separate rotor part or the B10 rotor rig; palette fix', evidence=EV_NONE,
   effort='large', effort_why='Aircraft rules are INI work, but the rotor is baked in (no animation), the colours sit outside the remap range, and B10 rotor work is needed for it to look alive.'),
 'HIND': dict(cls='aircraft', abandoned=True, covered='B4, B10',
   what='Hind gunship ("FUSELAGE") with the main rotor modelled as a solid black disc.',
   origin='Red Alert 1 id HIND (Mi-24 Hind); TS-era voxel. CNCNZ #24 lists a Hind (%s).' % CNCNZ,
   seen='From the game camera the model is almost entirely a large black disc (the rotor blur, modelled as solid voxels); only the orange tail and the front sticks out. It cannot be shown as-is.',
   complete='Body and HVA only. No rules, art, cameo, voice.',
   missing='a fuselage without the disc (or a disc drawn translucent), rules, art, cameo, voice', evidence=EV_NONE,
   effort='large', effort_why='The voxel needs editing to remove the opaque rotor disc before anything else; then aircraft rules, cameo and the B10 rotor rig.'),
 'TRAN': dict(cls='aircraft', abandoned=True, covered='B4, B10',
   what='Tandem-rotor transport helicopter ("BODY") with both rotors modelled in.',
   origin='Tiberian Dawn / Red Alert 1 id TRAN (Chinook transport). CNCNZ #24 lists a Chinook "with the wrong palette" (%s). cut_features.md B4 says no Chinook file was found: this is it.' % CNCNZ,
   seen='Yellow (remap) hull with two static rotors whose blades render green; the green blades are the "wrong palette" CNCNZ mentions.',
   complete='Body and HVA. No rules, art, cameo, voice. TS already has the Orca Transport (ORCATRAN) and Carryall-like roles.',
   missing='rules, art, cameo, voice; rotor parts or the multi-rotor rig (B10); palette fix of the blades', evidence=EV_NONE,
   effort='large', effort_why='Static fused tandem rotors need the N-rotor rig of B10 or a re-split; plus palette and cameo.'),
 'JEEP': dict(cls='vehicle', abandoned=True, covered='B4',
   what='Hum-vee style jeep ("BODY") with a roof gun; JEEPTUR is the gun alone ("GUN01").',
   origin='Tiberian Dawn id JEEP (Hum-Vee) / Red Alert 1 Ranger; TS-era voxel. Not in the CNCNZ #24 list (its jeep entry is #25, about Red Alert 2) (%s).' % CNCNZ,
   seen='Boxy four-wheeled jeep in remap yellow with a grey round hatch and a black machine gun on the roof, wheels black.',
   complete='Body, turret and HVAs, but JEEP.VXL has two sections ("GUN01" and "BODY") while JEEP.HVA has one, so the engine would read a missing matrix for the second section (the preview fills it with identity). [VehicleTypes] 41=JEEP exists in RULES.INI with no [JEEP] section and no art section: the type object is created with defaults and is never buildable or placed. No cameo, no voice.',
   missing='a matching HVA, rules and art sections, cameo, voice',
   evidence='Listed as [VehicleTypes] 41=JEEP (RULES.INI, patch.mix) with no section; TechLevel/Owner absent, no CrateGoodie, not in any map. Engine: enum UNIT_JEEP (unit.hh, position 25, matching the list position, which is why the list entry cannot simply be dropped without shifting TRUCKA/TRUCKB...) is never used to create a unit; the current tree only uses it in drive.cpp track width and vehiclelights_data.h, neither spawns it.',
   effort='medium', effort_why='Rules and art are INI work and the list slot already exists, but the HVA must be regenerated for two sections and a cameo made.'),
 'M113': dict(cls='vehicle', abandoned=True, covered='B4',
   what='M113-style tracked APC ("APC BODY") with a .50 cal machine gun turret ("50 CAL").',
   origin='M113 is the real APC; CNCNZ #24 lists "an APC" (%s). TD and RA call their APC "APC"; the shipped TS APC is the amphibious APC (APC.VXL).' % CNCNZ,
   seen='Box-shaped tracked APC with a sloped front, rear ramp, a brown hatch and a black heavy MG on top.',
   complete='Body, turret and HVAs. No rules, art, cameo, voice.',
   missing='rules, art, cameo, voice', evidence=EV_NONE, effort='medium', effort_why='INI work and a cameo; it overlaps the shipped APC.'),
 'MNLY': dict(cls='vehicle', abandoned=True, covered='B4',
   what='Mine-layer placeholder. MNLY.VXL is the M113 "APC BODY" voxel: the voxel data are identical and only 2 header padding bytes (offsets 816-817) differ.',
   origin='Red Alert 1 id MNLY (Minelayer). CNCNZ #24 lists "a mine-layer" (%s).' % CNCNZ,
   seen='Exactly the M113 hull without its gun (preview identical to M113 minus the turret).',
   complete='Body and HVA only; no own model, no turret, no rules, art, cameo, voice. TS has no mine logic to lay.',
   missing='an own model, mine-laying logic and a mine object, rules, art, cameo, voice', evidence=EV_NONE,
   effort='large', effort_why='The art is a copy of M113 and Tiberian Sun has no mine-laying code; only the Limpet comes close.'),
 'MRJ': dict(cls='vehicle', abandoned=True, covered='B4',
   what='Mobile radar jammer: wheeled/tracked box body ("MOBCOM") with a small dish/plate turret ("RAD03").',
   origin='Red Alert 1 id MRJ (Mobile Radar Jammer). CNCNZ #24 lists "a mobile radar jammer" (%s). The section name MOBCOM (mobile command) suggests the hull was shared with a command vehicle; unconfirmed.' % CNCNZ,
   seen='Bulky vehicle with a raised cab and a thin white flat antenna/dish on the roof that turns as the turret.',
   complete='Body, turret and HVAs. No rules, art, cameo, voice; TS has no radar-jamming code.',
   missing='rules, art, cameo, voice, a jamming effect', evidence=EV_NONE,
   effort='large', effort_why='As a plain vehicle it is medium; as a jammer it needs new engine code (TS radar has no jam state).'),
 'MLRS': dict(cls='vehicle', abandoned=True, covered='B4',
   what='Tracked rocket launcher: hull ("BODY") with a large box launcher turret ("LAUNCH03").',
   origin='Tiberian Dawn id MLRS; CNCNZ #24 lists "an MLRS" (%s). The shipped GDI Hover MLRS is HVR, unrelated to this file.' % CNCNZ,
   seen='Tracked chassis carrying a big slab-sided launcher box; at offset 0 the turret sits on the rear half of the hull.',
   complete='Body, turret and HVAs. No rules, art, cameo, voice.',
   missing='rules, art, cameo, voice', evidence=EV_NONE + '. The word MLRS in AI.INI/RULES.INI only names the Hover MLRS (HVR).',
   effort='medium', effort_why='INI work and a cameo.'),
 'UTNK': dict(cls='vehicle', abandoned=True, covered='B4',
   what='Tracked vehicle whose tracks wrap the whole hull ("DUMMY01"): an early subterranean tank.',
   origin='CNCNZ #24 lists "an unfinished Devil\'s Tongue" (%s); cut_features.md B4 calls UTNK the old Devil\'s Tongue. The id (probably "Underground TaNK") fits; the match of this file to that line is likely but unconfirmed.' % CNCNZ,
   seen='Low tracked body with grey tread loops around it, a yellow remap frame and two yellow hatches; no drill and no flame projector, so it looks unfinished.',
   complete='Body and HVA only; no turret, weapon, rules, art, cameo, voice. The shipped Devil\'s Tongue is SUBTANK.',
   missing='weapon mount, drill, rules, art, cameo, voice', evidence=EV_NONE,
   effort='large', effort_why='The model is unfinished and duplicates the shipped Devil\'s Tongue; it would need new art work to be worth using.'),
 'PROBE': dict(cls='aircraft', abandoned=True, covered='B3, B4',
   what='Hovering probe ("CENTRAL SHAFT"): a vertical shaft with a drum, two arms or rotor housings at the top, an antenna and dangling legs. SEEKICON.SHP is its cameo.',
   origin='The probable voxel hunter-seeker (cut_features.md B3, citing TCRF). CNCNZ #24 lists "a probe" (%s). SEEKICON (A11) shows a brass flying droid with dangling legs that matches the voxel.' % CNCNZ,
   seen='Voxel: upright yellow (remap) body with black legs below and black arm/antenna pieces on top; palette indices 204-207 render bright magenta under UNITTEM.PAL (placeholder colours). Cameo (CAMEO.PAL): the same probe, brass, hovering in a dark cave.',
   complete='Body and cameo; PROBE.HVA is a 24-byte header-only stub (0 sections), so the engine has no matrix for the section (the preview uses identity). No rules or art for a voxel hunter-seeker; the shipped Hunter-Seeker is the SHP GGHUNT.',
   missing='a real HVA, rules and art (or an art swap for GHUNTER/NHUNTER), magenta indices recoloured, voice not needed',
   evidence=EV_NONE + '. SEEKICON.SHP is also named by nothing (index: unused). Map hits for "Probe" are team names ("AI Infantry Probe").',
   effort='medium', effort_why='A one-section identity HVA is trivial to make; swapping it in as the hunter-seeker image is INI work, but the magenta palette slots and the cameo palette need checking.'),
 'TRUK': dict(cls='vehicle', abandoned=True, covered=None,
   what='Six-wheeled covered cargo truck ("CHASIS").',
   origin='Red Alert 1 id TRUK (Supply Truck); TS-era voxel. Not in the CNCNZ #24 list and not in cut_features.md. The shipped civilian trucks are TRUCKA/TRUCKB.',
   seen='Military cargo truck: cab, long canvas-covered bed, six black wheels; all body in remap yellow.',
   complete='Body and HVA. No rules, art, cameo, voice.',
   missing='rules, art, cameo, voice', evidence=EV_NONE,
   effort='small', effort_why='A civilian/neutral vehicle needs only rules and art (civilian units need no cameo or voice); medium if it is to be buildable.'),
 'TRUCK2': dict(cls='vehicle', abandoned=True, covered=None,
   what='Small open-bed truck or pickup ("ICP34").',
   origin='Unknown. No TD/RA id matches; the name suggests a second truck design beside TRUK or the shipped TRUCKA/TRUCKB. "Truck2" appears in CITYSCAP.MAP only as a team/trigger label. Unconfirmed.',
   seen='Crude, flat-shaded pickup with a cab, an open box bed and black wheels; lower detail than TRUK.',
   complete='Body and HVA. No rules, art, cameo, voice.',
   missing='rules, art', evidence=EV_NONE + '. MULTI.MIX CITYSCAP.MAP lines 6163 and 6366 are "Name=Truck2" labels, not unit placements.',
   effort='small', effort_why='As a civilian vehicle only rules and art are needed.'),
 'AXLE': dict(cls='debris voxel', abandoned=True, covered=None,
   what='Debris piece: a single bar, "FRONT AXLE" (2x13x2 voxels).',
   origin='Same family as the shipped debris voxels TIRE, PIECE and GASTANK (DebrisTypes / BarrelDebris). Own reading of the section name; no web source.',
   seen='A plain dark grey bar; nothing else.',
   complete='VXL and HVA; needs only a [VoxelAnims] entry and a DebrisTypes= use.',
   missing='[VoxelAnims] type, a DebrisTypes user', evidence=EV_NONE + '. DebrisTypes in RULES.INI name only TIRE (and maps name PIECE).',
   effort='small', effort_why='INI only: a VoxelAnims entry copied from TIRE and DebrisTypes=TIRE,AXLE on wheeled vehicles.'),
 'MTRT': dict(cls='voxel anim (meteor)', abandoned=True, covered=None,
   what='Tiny rock ("SPHERE01", 5x4x3 voxels).',
   origin='Name pattern MTR+S/B/T: [METEOR01] Image=MTRS, [METEOR02] Image=MTRB and [PEBBLE] Image=MTRB are the used meteor voxels, so MTRT is most likely a third (tiny) meteor size. HVA header "D:\\PROJECTS\\SUN" (later export path). Inference, unconfirmed.',
   seen='A small dark brown/red/black lump, same colouring as a meteor rock.',
   complete='VXL and HVA.', missing='a VoxelAnims type with Image=MTRT (or use as a meteor Spawns= fragment)',
   evidence=EV_NONE, effort='small', effort_why='INI only.'),
 'MISL': dict(cls='projectile voxel', abandoned=True, covered=None,
   what='Plain missile ("CONE01", 10x2x2).',
   origin='Voxel projectile; the engine draws voxel bullets (bullet.cpp:929 IsVoxel) and the shipped MISLCHEM/MISLMLTI are used that way by ChemMissile/MultiMissile. MISL was probably a generic missile body. Inference.',
   seen='A white rod with a grey band and dark tail.',
   complete='VXL and HVA.', missing='a projectile art section with Voxel=yes and an Image= on a missile projectile',
   evidence=EV_NONE, effort='small', effort_why='INI only (art [MISL] Voxel=yes; Image=MISL on a projectile); visual check of scale needed.'),
 'MISLORCA': dict(cls='projectile voxel', abandoned=True, covered=None,
   what='Orca missile ("MISSILE ORCA", 6x3x3).',
   origin='Section name says it is the Orca\'s missile; same projectile family as MISL. HVA header "D:\\PROJECTS\\TSU" (the later TS path also seen in DSHP/ICBM).',
   seen='A short white missile with red and brown tail fins.',
   complete='VXL and HVA.', missing='art section Voxel=yes, Image= on the Orca\'s projectile', evidence=EV_NONE,
   effort='small', effort_why='INI only; it replaces an SHP missile with a voxel one.'),
 'MISLSAM': dict(cls='projectile voxel', abandoned=True, covered=None,
   what='SAM missile ("CYLINDER01", 12x5x5).',
   origin='Name says SAM missile; same family. HVA header "D:\\PROJECTS\\TSU".',
   seen='A grey cylinder with two sets of red fins (mid and tail).',
   complete='VXL and HVA.', missing='art section Voxel=yes, Image= on the SAM projectile', evidence=EV_NONE,
   effort='small', effort_why='INI only.'),
 # covered items whose files had not been extracted: used in the finished game
 '4TNK': dict(cls='vehicle', abandoned=False, covered='A6',
   what='Mammoth Tank (TD-style), body, turret with twin guns and tusk missile pods, barrel.',
   origin='Tiberian Dawn Mammoth Tank, rebuilt as a voxel; cut_features.md A6.',
   seen='Wide twin-barrel tank with side missile pods and two antennas; complete.',
   complete='Body, turret, barrel, HVAs, rules, art, voice; no cameo.', missing='cameo',
   evidence='USED: [4TNK] in RULES.INI, CrateGoodie=yes, placed in 4 campaign maps (index used_reasons); extracted for reference only.',
   effort='none', effort_why='Already in play; a cameo is optional (A6).'),
 'FTNK': dict(cls='vehicle', abandoned=False, covered='A8',
   what='Flame Tank (TD-style) image of FS [FLMTNK].',
   origin='Tiberian Dawn Flame Tank; cut_features.md A8. The older TIBSUN LOCAL ART.INI (shadowed by patch.mix) still has a commented ";[FTNK] ;Voxel=yes" block.',
   seen='Small tracked hull in remap yellow with two big white fuel tanks/projector drums on top.',
   complete='Body, HVA, rules (FIRESTRM [FLMTNK] Image=FTNK), art; no turret, no cameo.', missing='cameo',
   evidence='USED: FIRESTRM.INI [FLMTNK] Image=FTNK, CrateGoodie, 5 FS maps.', effort='none', effort_why='Already in play (A8).'),
 'ICBM': dict(cls='vehicle', abandoned=False, covered='A7',
   what='Missile launcher truck that deploys into GAICBM.',
   origin='cut_features.md A7.', seen='Long eight-axle dark grey launcher with a yellow frame and cyan lights.',
   complete='Body, HVA, rules, art; no cameo.', missing='cameo', evidence='USED: [ICBM] rules, placed in a campaign map.',
   effort='none', effort_why='Already in play (A7).'),
 'DSHP': dict(cls='aircraft', abandoned=False, covered='A1',
   what='Orca Dropship of the dropship loadout.', origin='cut_features.md A1.',
   seen='Large brown/gold remap dropship with four engine nacelles and a red cargo stripe.',
   complete='Body, HVA, rules, art, voices.', missing='nothing for the model; the loadout screen is the cut part (A1)',
   evidence='USED: [DSHP] in [AircraftTypes] and used by maps and engine (index).', effort='none', effort_why='Model in play; A1 covers the screen.'),
}

DEAD = {
 'DPOD (aircraft type)': dict(cls='rules type', covered=None,
   what='[DPOD] "Drop Pod" aircraft type (TechLevel -1, Owner GDI, Primary Vulcan2, Passengers 5).',
   evidence='Dead type: not buildable, no CrateGoodie, not placed in any map, no key spawns it. Its files are not abandoned: the engine loads DPOD.VXL/DPOD.HVA by name (init.cpp:2577, 2585) for the drop pod super weapon, which works without this type.',
   effort='none', effort_why='Nothing to restore; the type is vestigial.'),
 '4TNKTURRET (voxel anim)': dict(cls='rules type', covered=None,
   what='[4TNKTURRET] "Mammoth Tank Turret": a turret that flies off a destroyed Mammoth (ShareTurretData=yes, ShareSource=4TNK, Damage 30, ExpireAnim TWLT036).',
   evidence='Listed in [VoxelAnims] (position 5) but no DebrisTypes=, Explosion= or trigger names it; the index found no Meteor Impact trigger with that index. The engine reads ShareTurretData (vanimtype.cpp:133) and spawns VoxelAnims only from DebrisTypes (techno.cpp:4989) or trigger actions (taction.cpp:1893). It reuses 4TNKTUR.VXL, which is used.',
   effort='small', effort_why='INI only: DebrisTypes=4TNKTURRET on [4TNK]; check ShareTurretData draws the turret.'),
 'SONICTURRET (voxel anim)': dict(cls='rules type', covered=None,
   what='[SONICTURRET] "Disruptor Turret": flying turret debris for the Disruptor (ShareSource=SONIC, Damage 90).',
   evidence='Same as 4TNKTURRET ([VoxelAnims] position 4, nothing spawns it). SONICTUR.VXL is used by the Disruptor.',
   effort='small', effort_why='INI only: DebrisTypes=SONICTURRET on [SONIC].'),
}


def main():
    items = []
    md = []
    for name, d in I.items():
        info = json.load(open(os.path.join(ROOT, name, 'info.json')))
        files = [dict(file=f['file'], container=f['container'], id=f['id'], size=f['size'],
                      used_in_game=bool(f['used'])) for f in info['files']]
        items.append(dict(name=name, **{'class': d['cls']}, files=files,
                          complete='yes' if (d['effort'] == 'none') else 'no',
                          abandoned=d['abandoned'], covered=d['covered'], evidence=d['evidence'],
                          origin=d['origin'], restore_effort=d['effort'], restore_reason=d['effort_why'],
                          previews=['%s/%s' % (name, p) for p in info['previews']]))
        d['_files'] = files; d['_previews'] = info['previews']
    for name, d in DEAD.items():
        items.append(dict(name=name, **{'class': d['cls']}, files=[], complete='no', abandoned=True,
                          covered=d['covered'], evidence=d['evidence'], restore_effort=d['effort'],
                          restore_reason=d['effort_why']))
    json.dump(dict(lane='vehicles_aircraft', generated_by='modernization/tools/mix/vehicles_catalogue.py',
                   items=items), open(os.path.join(ROOT, 'items.json'), 'w'), indent=1)

    def entry(name, d):
        cov = ('covered in cut_features.md %s' % d['covered']) if d['covered'] else 'not covered by cut_features.md'
        out = ['### %s' % name, '',
               '- **What it is:** %s' % d['what'],
               '- **Where it comes from:** %s' % d['origin'],
               '- **Preview:** ' + ', '.join('`%s/%s`' % (name, p) for p in d['_previews']) + '. What it shows: ' + d['seen'],
               '- **Files** (all extracted to `vehicles/%s/`):' % name, '',
               '  | File | Container | Id | Bytes | Read by the game |', '  |---|---|---|---|---|']
        for f in d['_files']:
            out.append('  | %s | %s | %s | %s | %s |' % (f['file'], f['container'], f['id'], f['size'], 'yes' if f['used_in_game'] else 'no'))
        out += ['', '- **Completeness:** %s' % d['complete'],
                '- **Missing:** %s' % d['missing'],
                '- **Evidence:** %s' % d['evidence'],
                '- **Coverage:** %s.' % cov,
                '- **Restore:** %s. %s' % (d['effort'], d['effort_why']), '']
        return out

    head = open(os.path.join(ROOT, '_catalogue_head.md')).read() if os.path.exists(os.path.join(ROOT, '_catalogue_head.md')) else ''
    md.append(head)
    md.append('## Abandoned voxel vehicles and aircraft\n')
    for name, d in I.items():
        if d['abandoned'] and d['cls'] in ('vehicle', 'aircraft'):
            md += entry(name, d)
    md.append('## Abandoned debris, meteor and projectile voxels\n')
    md.append('The index put every unused voxel in this class. These four are not vehicles; they are listed here so they are not lost between lanes.\n')
    for name, d in I.items():
        if d['abandoned'] and d['cls'] not in ('vehicle', 'aircraft'):
            md += entry(name, d)
    md.append('## Dead rules types of this class (no files abandoned)\n')
    for name, d in DEAD.items():
        md += ['### %s' % name, '', '- **What it is:** %s' % d['what'], '- **Evidence:** %s' % d['evidence'],
               '- **Coverage:** not covered by cut_features.md.', '- **Restore:** %s. %s' % (d['effort'], d['effort_why']), '']
    md.append('## Covered items extracted for reference (used in the finished game)\n')
    md.append('These are cut_features.md items whose files had never been extracted. They are **not** abandoned; the files are here so the set is complete.\n')
    for name, d in I.items():
        if not d['abandoned']:
            md += entry(name, d)
    open(os.path.join(ROOT, 'CATALOGUE.md'), 'w', encoding='utf-8').write('\n'.join(md))
    print(len(items), 'items')


if __name__ == '__main__':
    main()

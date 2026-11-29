# Abandoned vehicles and aircraft: catalogue

Lane: vehicles and aircraft (voxel models and their HVA files, turrets and barrels, shadow and rotor sprites, cameos, and the rules or art sections of vehicles and aircraft that nothing can build). Built 2026-11-19 from the index in `../_index`. Every game file was read only; nothing was installed into the game folders and no INI the game reads was edited.

## Summary

| Item | Class | What | Abandoned | cut_features.md | Restore |
|---|---|---|---|---|---|
| 1TNK | vehicle | Light tank (RA1 id) | yes | B4 | medium |
| 2TNK | vehicle | Medium tank (RA1 id) | yes | B4 | medium |
| 3TNK | vehicle | Twin-barrel heavy tank (RA1 id) | yes | B4 | medium |
| ARTY | vehicle | SP artillery (TD/RA id) | yes | B4 | medium |
| HELI | aircraft | Longbow / Apache (RA1 id; section "APACHE") | yes | B4, B10 | large |
| HIND | aircraft | Hind, rotor modelled as an opaque disc | yes | B4, B10 | large |
| TRAN | aircraft | Chinook, tandem rotors, wrong-palette blades | yes | B4, B10 | large |
| JEEP | vehicle | Hum-vee; dangling list entry; HVA short one section | yes | B4 | medium |
| M113 | vehicle | Tracked APC with .50 cal | yes | B4 | medium |
| MNLY | vehicle | Mine-layer: a copy of the M113 hull | yes | B4 | large |
| MRJ | vehicle | Mobile radar jammer | yes | B4 | large |
| MLRS | vehicle | Tracked rocket launcher | yes | B4 | medium |
| UTNK | vehicle | Unfinished subterranean tank (early Devil's Tongue, likely) | yes | B4 | large |
| PROBE | aircraft | Voxel hunter-seeker + SEEKICON cameo; stub HVA | yes | B3, B4 (cameo A11) | medium |
| TRUK | vehicle | Six-wheel cargo truck (RA1 id) | yes | **new** | small |
| TRUCK2 | vehicle | Small pickup, unidentified | yes | **new** | small |
| AXLE | debris voxel | "FRONT AXLE" debris piece | yes | **new** | small |
| MTRT | meteor voxel | Probably a third (tiny) meteor size | yes | **new** | small |
| MISL | projectile voxel | Generic missile | yes | **new** | small |
| MISLORCA | projectile voxel | Orca missile | yes | **new** | small |
| MISLSAM | projectile voxel | SAM missile | yes | **new** | small |
| DPOD | rules type | Dead Drop Pod aircraft type; DPOD.VXL/HVA are loaded at startup but no reader of the loaded voxel was found (unconfirmed) | type only | **new** | none |
| 4TNKTURRET | rules type | Mammoth flying-turret debris, never spawned | type only | **new** | small |
| SONICTURRET | rules type | Disruptor flying-turret debris, never spawned | type only | **new** | small |
| 4TNK, FTNK, ICBM, DSHP | reference | Covered items in play, extracted for reference | no | A6, A8, A7, A1 | none |

"Complete" in `items.json` means drivable in game as shipped: body, HVA, turret/barrel where the design has one, cameo, rules and voice. **No abandoned item is complete.** Every abandoned vehicle lacks rules, art, cameo and voice; the bodies, turrets and barrels themselves are present with valid HVAs, except JEEP (HVA has one section for a two-section VXL) and PROBE (24-byte header-only HVA).

## Method

1. **Candidates.** `../_index/candidates.json` class `vehicles_aircraft` (64 files, 2 dead types). Every unused VXL/HVA record in `mix_index.json` is one of these 64 files; no VXL or HVA record in `mix_index.json` has an `overridden_by` entry (checked in the review pass: the overridden records are TMP, SHP, PCX, INI, VQA, AUD, LMD, PAL and MIX only), so no vehicle voxel is shadowed.
2. **Checks done by hand for every item:**
   - Word search for the name, with `TUR`/`BARL`, in every text entry of every archive (147 INI/MAP/TEXT records dumped read only to a scratch folder): RULES.INI + FIRESTRM.INI, ART.INI + ARTFS.INI, SOUND/SOUND01, AI/AIFS, THEME, all maps and missions. The only hits are JEEP (`[VehicleTypes] 41=JEEP`) and label text in maps ("AI Heli 1", "AI Infantry Probe", "Name=Arty", "Name=Truck2"), which are team and trigger names, not unit ids.
   - String literals in the original engine (`git show dbfbfbfa`) and the current OpenTS tree. Hits: `UNIT_JEEP` (enum position only), `vehiclelights_data.h` "JEEP" and `drive.cpp` track width (current tree, neither spawns a unit), `RROTOR.SHP`/`LROTOR.SHP` (airctype.cpp:161-162; neither file exists in the 2.03 data, as B10 says).
   - The loose modernization INIs in the install root (`rules.ini`, `art.ini`, `YRPARITY.INI`, ...): only `41=JEEP` and the 4TNKTURRET/SONICTURRET list entries, copied from the stock rules; "ARTY" in `art.ini` is only `Cameo=ARTYICON` of ART2.
3. **Missed by the index, found here:** the two dead voxel-anim types 4TNKTURRET and SONICTURRET (the index lists them under animations), the identity of HELI (Longbow) and TRAN (Chinook), and the fact that MNLY is the M113 voxel. No other unused vehicle cameo, shadow or rotor sprite exists: the only unused `*ICON.SHP` of this class is SEEKICON (filed with PROBE); `HELIICON` is the GDI Helipad cameo and `ARTYICON` is the Nod Artillery (ART2) cameo, both used. `SHIP.SHP` (CONQUER, 59x74, 1 frame) and `WAKE1.SHP` (boat wake) are left to the interface/animation lanes.
4. **Extraction and previews.** `modernization/tools/mix/vehicles_abandoned.py` extracts each file through `extract_abandoned.extract` (SHA-1 checked against the index) and renders the voxels with `tools/graphics/cameo_render/vox_render.py` (plain voxel faces, `UNITTEM.PAL`, GDI remap, neutral grey, 38 degree camera, eight facings 32 steps apart, turret and barrel assembled at offset 0 because no ART TurretOffset exists for them). A stub or short HVA is filled with identity matrices for the preview only; the extracted HVA is untouched. The cameo preview uses `modernization/graphics/palettes/CAMEO.PAL`. `info.json` in each folder holds the VXL section names and bounds and the HVA facts. Every preview was opened and is described below.
5. **Identification on the web:** CNCNZ trivia #24 (https://cncnz.com/features/command-conquer-trivia/3/), fetched 2026-11-19. Nothing was downloaded. TCRF and PPM were not re-fetched (the index README records that TCRF returned a bot-check page today).

## Corrections to cut_features.md B4 (for the merge step)

- `3TNKBARL.HVA` is **present** (TIBSUN.MIX/LOCAL.MIX, id 8A6E0EBC, 88 bytes, 1 frame, 1 section). B4 says it is missing.
- The Longbow and Chinook that CNCNZ names **are present**: `HELI.VXL` (section name "APACHE"; RA1's HELI is the Longbow) and `TRAN.VXL` (tandem-rotor transport). B4 says no files by those names were found.
- `MNLY.VXL` is the M113 "APC BODY" voxel byte for byte except two header padding bytes; the mine-layer never had its own model.
- `JEEP.VXL` has two sections (GUN01, BODY) but `JEEP.HVA` has one.
- The tank, truck, APC and helicopter VXL/HVA files carry the 3ds Max export header "C:\3DSMAX\MESHE"; MTRT, MISLORCA, MISLSAM, ICBM and DSHP carry "D:\PROJECTS\..." headers instead, so the header string says nothing about origin; the Red Alert/Tiberian Dawn connection is the unit **ids**, not the art.


## Abandoned voxel vehicles and aircraft

### 1TNK

- **What it is:** Light tank: tracked hull (section "B-BODY"), small turret with two whip antennas ("TURRET BODY01"), short barrel ("BARREL01").
- **Where it comes from:** Red Alert 1 unit id 1TNK (Light Tank) reused for an early Tiberian Sun voxel; the model itself is a TS-era 3ds Max export (HVA header "C:\3DSMAX\MESHE"), not an RA asset. CNCNZ trivia #24 "Residual Units in the Tiberian Sun Beta" lists light, medium and heavy tanks, a flame tank, Longbow and Hind helicopters, an APC, an MLRS, a mine-layer, a mobile radar jammer, a probe, a Chinook ("wrong palette") and an unfinished Devil's Tongue as leftovers in TIBSUN.MIX (https://cncnz.com/features/command-conquer-trivia/3/)
- **Preview:** `1TNK/1TNK_facings.png`. What it shows: Low tracked tank in remap yellow, grey/orange turret block with two black antennas and a thin black barrel; reads as a light tank at every facing.
- **Files** (all extracted to `vehicles/1TNK/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | 1TNK.VXL | TIBSUN.MIX/LOCAL.MIX | C47A1382 | 12537 | no |
  | 1TNK.HVA | TIBSUN.MIX/LOCAL.MIX | 32F0CCCB | 88 | no |
  | 1TNKTUR.VXL | TIBSUN.MIX/LOCAL.MIX | 36B0C51B | 3517 | no |
  | 1TNKTUR.HVA | TIBSUN.MIX/LOCAL.MIX | 3946B6F0 | 88 | no |
  | 1TNKBARL.VXL | TIBSUN.MIX/LOCAL.MIX | 90DF4F6A | 1164 | no |
  | 1TNKBARL.HVA | TIBSUN.MIX/LOCAL.MIX | 66559023 | 88 | no |

- **Completeness:** Body, turret and barrel voxels with valid one-frame HVAs. No rules, art, cameo or voice.
- **Missing:** rules and art sections, cameo, voice set, list entry
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4.
- **Restore:** medium. Rules/art are INI work, but a new cameo is needed and the unit needs a role/balance; ART TurretOffset has to be fitted (render assembles at offset 0).

### 2TNK

- **What it is:** Medium tank: long hull ("MAIN HULL"), flat turret ("TURRET"), long barrel ("BARREL ASSEMBLY").
- **Where it comes from:** Red Alert 1 id 2TNK (Medium Tank); TS-era voxel. CNCNZ trivia #24 "Residual Units in the Tiberian Sun Beta" lists light, medium and heavy tanks, a flame tank, Longbow and Hind helicopters, an APC, an MLRS, a mine-layer, a mobile radar jammer, a probe, a Chinook ("wrong palette") and an unfinished Devil's Tongue as leftovers in TIBSUN.MIX (https://cncnz.com/features/command-conquer-trivia/3/)
- **Preview:** `2TNK/2TNK_facings.png`. What it shows: A modern MBT shape (Abrams-like) all in remap yellow with a long black gun; the most finished-looking of the tanks.
- **Files** (all extracted to `vehicles/2TNK/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | 2TNK.VXL | TIBSUN.MIX/LOCAL.MIX | 4AF51461 | 14895 | no |
  | 2TNK.HVA | TIBSUN.MIX/LOCAL.MIX | BC7FCB28 | 88 | no |
  | 2TNKTUR.VXL | TIBSUN.MIX/LOCAL.MIX | 412E17EB | 5847 | no |
  | 2TNKTUR.HVA | TIBSUN.MIX/LOCAL.MIX | 4ED86400 | 88 | no |
  | 2TNKBARL.VXL | TIBSUN.MIX/LOCAL.MIX | E7419D9A | 2434 | no |
  | 2TNKBARL.HVA | TIBSUN.MIX/LOCAL.MIX | 11CB42D3 | 88 | no |

- **Completeness:** Body, turret, barrel, HVAs present. No rules, art, cameo or voice.
- **Missing:** rules, art, cameo, voice
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4.
- **Restore:** medium. Same as 1TNK: INI work plus a cameo.

### 3TNK

- **What it is:** Heavy tank with twin barrels: hull ("BMOUNTS"), turret ("TURRET"), twin-gun barrel part ("GBOOT01").
- **Where it comes from:** Red Alert 1 id 3TNK (Heavy Tank); TS-era voxel. CNCNZ trivia #24 "Residual Units in the Tiberian Sun Beta" lists light, medium and heavy tanks, a flame tank, Longbow and Hind helicopters, an APC, an MLRS, a mine-layer, a mobile radar jammer, a probe, a Chinook ("wrong palette") and an unfinished Devil's Tongue as leftovers in TIBSUN.MIX (https://cncnz.com/features/command-conquer-trivia/3/)
- **Preview:** `3TNK/3TNK_facings.png`. What it shows: Tracked hull with a twin-barrel turret and two large black blocks at the rear deck; recognisably a twin-gun heavy tank.
- **Files** (all extracted to `vehicles/3TNK/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | 3TNK.VXL | TIBSUN.MIX/LOCAL.MIX | 865F14FF | 17639 | no |
  | 3TNK.HVA | TIBSUN.MIX/LOCAL.MIX | 70D5CBB6 | 88 | no |
  | 3TNKTUR.VXL | TIBSUN.MIX/LOCAL.MIX | DA8B5B84 | 4876 | no |
  | 3TNKTUR.HVA | TIBSUN.MIX/LOCAL.MIX | D57D286F | 88 | no |
  | 3TNKBARL.VXL | TIBSUN.MIX/LOCAL.MIX | 7CE4D1F5 | 3582 | no |
  | 3TNKBARL.HVA | TIBSUN.MIX/LOCAL.MIX | 8A6E0EBC | 88 | no |

- **Completeness:** Body, turret, barrel, HVAs present (cut_features.md B4 says 3TNKBARL.HVA is missing; it is present: TIBSUN.MIX/LOCAL.MIX, 88 bytes, 1 frame, 1 section). No rules, art, cameo or voice.
- **Missing:** rules, art, cameo, voice
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4.
- **Restore:** medium. INI work plus a cameo.

### ARTY

- **What it is:** Self-propelled artillery: tracked hull ("MOBILE ARTILLER") and a long howitzer on a pivot ("PIVOT CAM01", stored as the BARL part; there is no TUR).
- **Where it comes from:** Tiberian Dawn / Red Alert 1 id ARTY (Artillery); TS-era voxel. Not named in the CNCNZ list; the shipped Nod Artillery is ART2 (art [ART2] Cameo=ARTYICON, so ARTYICON is used and is not this unit's).
- **Preview:** `ARTY/ARTY_facings.png`. What it shows: Flat tracked chassis with a large black gun on a raised mount; a clean SP-gun silhouette.
- **Files** (all extracted to `vehicles/ARTY/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | ARTY.VXL | TIBSUN.MIX/LOCAL.MIX | B3975237 | 11650 | no |
  | ARTY.HVA | TIBSUN.MIX/LOCAL.MIX | 451D8D7E | 88 | no |
  | ARTYBARL.VXL | TIBSUN.MIX/LOCAL.MIX | EE9A7F0B | 7443 | no |
  | ARTYBARL.HVA | TIBSUN.MIX/LOCAL.MIX | 1810A042 | 88 | no |

- **Completeness:** Body and barrel with HVAs; no turret part (the gun would have to be the turret or a fixed barrel). No rules, art, cameo or voice.
- **Missing:** rules, art, cameo, voice; a decision on how the barrel is mounted
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4.
- **Restore:** medium. INI work and a cameo; the gun has no TUR so it fires fixed-forward or needs a re-split.

### HELI

- **What it is:** Attack helicopter. Its only section is named "APACHE"; four-blade main rotor modelled into the voxel.
- **Where it comes from:** Red Alert 1 id HELI is the Longbow (an AH-64 Apache); the internal section name "APACHE" agrees. CNCNZ #24 lists a "Longbow" (https://cncnz.com/features/command-conquer-trivia/3/). cut_features.md B4 says no Longbow file was found: this is it.
- **Preview:** `HELI/HELI_facings.png`. What it shows: Orange (fixed palette index 186, 0 remap voxels) fuselage with a static black four-blade rotor with yellow tips; the tail boom and stub wings are visible. The orange looks like a palette mismatch rather than intended colour.
- **Files** (all extracted to `vehicles/HELI/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | HELI.VXL | TIBSUN.MIX/LOCAL.MIX | 81C4FC28 | 14210 | no |
  | HELI.HVA | TIBSUN.MIX/LOCAL.MIX | 774E2361 | 88 | no |

- **Completeness:** Body and HVA (one section, rotor fused into the hull). No rules, art, cameo, voice. The shipped Harpy uses APACHE.VXL, not this.
- **Missing:** rules, art, cameo, voice; a separate rotor part or the B10 rotor rig; palette fix
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4, B10.
- **Restore:** large. Aircraft rules are INI work, but the rotor is baked in (no animation), the colours sit outside the remap range, and B10 rotor work is needed for it to look alive.

### HIND

- **What it is:** Hind gunship ("FUSELAGE") with the main rotor modelled as a solid black disc.
- **Where it comes from:** Red Alert 1 id HIND (Mi-24 Hind); TS-era voxel. CNCNZ #24 lists a Hind (https://cncnz.com/features/command-conquer-trivia/3/).
- **Preview:** `HIND/HIND_facings.png`. What it shows: From the game camera the model is almost entirely a large black disc (the rotor blur, modelled as solid voxels); only small orange parts of the tail boom and a separate black tail-rotor ring stick out. None of the 1,579 voxels is remap colour (844 are index 63, black, the disc). It cannot be shown as-is.
- **Files** (all extracted to `vehicles/HIND/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | HIND.VXL | TIBSUN.MIX/LOCAL.MIX | F33CF3E6 | 20487 | no |
  | HIND.HVA | TIBSUN.MIX/LOCAL.MIX | 05B62CAF | 88 | no |

- **Completeness:** Body and HVA only. No rules, art, cameo, voice.
- **Missing:** a fuselage without the disc (or a disc drawn translucent), rules, art, cameo, voice
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4, B10.
- **Restore:** large. The voxel needs editing to remove the opaque rotor disc before anything else; then aircraft rules, cameo and the B10 rotor rig.

### TRAN

- **What it is:** Tandem-rotor transport helicopter ("BODY") with both rotors modelled in.
- **Where it comes from:** Tiberian Dawn / Red Alert 1 id TRAN (Chinook transport). CNCNZ #24 lists a Chinook "with the wrong palette" (https://cncnz.com/features/command-conquer-trivia/3/). cut_features.md B4 says no Chinook file was found: this is it.
- **Preview:** `TRAN/TRAN_facings.png`. What it shows: Yellow hull with two static rotors whose blades render green (index 170, 149 voxels); the green blades are the "wrong palette" CNCNZ mentions. Correction: the yellow is fixed palette index 181; the model has no remap voxels, so it will not take house colour.
- **Files** (all extracted to `vehicles/TRAN/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | TRAN.VXL | TIBSUN.MIX/LOCAL.MIX | 0617B5C2 | 21087 | no |
  | TRAN.HVA | TIBSUN.MIX/LOCAL.MIX | F09D6A8B | 88 | no |

- **Completeness:** Body and HVA. No rules, art, cameo, voice. TS already has the Orca Transport (ORCATRAN) and Carryall-like roles.
- **Missing:** rules, art, cameo, voice; rotor parts or the multi-rotor rig (B10); palette fix of the blades
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4, B10.
- **Restore:** large. Static fused tandem rotors need the N-rotor rig of B10 or a re-split; plus palette and cameo.

### JEEP

- **What it is:** Hum-vee style jeep ("BODY") with a roof gun; JEEPTUR is the gun alone ("GUN01").
- **Where it comes from:** Tiberian Dawn id JEEP (Hum-Vee) / Red Alert 1 Ranger; TS-era voxel. Not in the CNCNZ #24 list (its jeep entry is #25, about Red Alert 2) (https://cncnz.com/features/command-conquer-trivia/3/).
- **Preview:** `JEEP/JEEP_facings.png`. What it shows (redrawn in the review pass): Boxy four-wheeled jeep in remap yellow with a grey ring mount on the roof, the black gun seated on it, wheels black. The first preview floated the gun above the roof because it paired JEEP.HVA's single matrix with GUN01 instead of BODY.
- **Files** (all extracted to `vehicles/JEEP/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | JEEP.VXL | TIBSUN.MIX/LOCAL.MIX | 891E5F6E | 13063 | no |
  | JEEP.HVA | TIBSUN.MIX/LOCAL.MIX | 7F948027 | 88 | no |
  | JEEPTUR.VXL | TIBSUN.MIX/LOCAL.MIX | DA65DCB1 | 1202 | no |
  | JEEPTUR.HVA | TIBSUN.MIX/LOCAL.MIX | D593AF5A | 88 | no |

- **Completeness:** Body, turret and HVAs, but JEEP.VXL has two sections ("GUN01", "BODY") while JEEP.HVA has one, named BODY (z 45.45). JEEP.VXL's GUN01 is the same 7x3x3 gun as JEEPTUR.VXL, so the VXL predates the split and the HVA was exported after it. The preview now matches by name: BODY gets the BODY matrix and the duplicate GUN01 gets JEEPTUR's matrix. How the engine would pair them by index is unknown (unconfirmed). [VehicleTypes] 41=JEEP exists in RULES.INI with no [JEEP] section and no art section: the type object is created with defaults and is never buildable or placed. No cameo, no voice.
- **Missing:** a matching HVA, rules and art sections, cameo, voice
- **Evidence:** Listed as [VehicleTypes] 41=JEEP (RULES.INI, patch.mix) with no section; TechLevel/Owner absent, no CrateGoodie, not in any map. Engine: enum UNIT_JEEP (unit.hh, position 25, matching the list position, which is why the list entry cannot simply be dropped without shifting TRUCKA/TRUCKB...) is never used to create a unit; the current tree only uses it in drive.cpp track width and vehiclelights_data.h, neither spawns it.
- **Coverage:** covered in cut_features.md B4.
- **Restore:** medium. Rules and art are INI work and the list slot already exists, but the HVA must be regenerated for two sections and a cameo made.

### M113

- **What it is:** M113-style tracked APC ("APC BODY") with a .50 cal machine gun turret ("50 CAL").
- **Where it comes from:** M113 is the real APC; CNCNZ #24 lists "an APC" (https://cncnz.com/features/command-conquer-trivia/3/). TD and RA call their APC "APC"; the shipped TS APC is the amphibious APC (APC.VXL).
- **Preview:** `M113/M113_facings.png`. What it shows: Box-shaped tracked APC with a sloped front, rear ramp, a brown hatch and a black heavy MG on top.
- **Files** (all extracted to `vehicles/M113/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | M113.VXL | TIBSUN.MIX/LOCAL.MIX | D5DDE005 | 15562 | no |
  | M113.HVA | TIBSUN.MIX/LOCAL.MIX | 23573F4C | 88 | no |
  | M113TUR.VXL | TIBSUN.MIX/LOCAL.MIX | 7A4A8CCC | 1496 | no |
  | M113TUR.HVA | TIBSUN.MIX/LOCAL.MIX | 75BCFF27 | 88 | no |

- **Completeness:** Body, turret and HVAs. No rules, art, cameo, voice.
- **Missing:** rules, art, cameo, voice
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4.
- **Restore:** medium. INI work and a cameo; it overlaps the shipped APC.

### MNLY

- **What it is:** Mine-layer placeholder. MNLY.VXL is the M113 "APC BODY" voxel: the voxel data are identical and only 2 header padding bytes (offsets 816-817) differ.
- **Where it comes from:** Red Alert 1 id MNLY (Minelayer). CNCNZ #24 lists "a mine-layer" (https://cncnz.com/features/command-conquer-trivia/3/).
- **Preview:** `MNLY/MNLY_facings.png`. What it shows: Exactly the M113 hull without its gun (preview identical to M113 minus the turret).
- **Files** (all extracted to `vehicles/MNLY/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | MNLY.VXL | TIBSUN.MIX/LOCAL.MIX | ABC33134 | 15562 | no |
  | MNLY.HVA | TIBSUN.MIX/LOCAL.MIX | 5D49EE7D | 88 | no |

- **Completeness:** Body and HVA only; no own model, no turret, no rules, art, cameo, voice. TS has no mine logic to lay.
- **Missing:** an own model, mine-laying logic and a mine object, rules, art, cameo, voice
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4.
- **Restore:** large. The art is a copy of M113 and Tiberian Sun has no mine-laying code; only the Limpet comes close.

### MRJ

- **What it is:** Mobile radar jammer: wheeled/tracked box body ("MOBCOM") with a small dish/plate turret ("RAD03").
- **Where it comes from:** Red Alert 1 id MRJ (Mobile Radar Jammer). CNCNZ #24 lists "a mobile radar jammer" (https://cncnz.com/features/command-conquer-trivia/3/). The section name MOBCOM (mobile command) suggests the hull was shared with a command vehicle; unconfirmed.
- **Preview:** `MRJ/MRJ_facings.png`. What it shows: Bulky vehicle with a raised cab and a thin white flat antenna/dish on the roof that turns as the turret.
- **Files** (all extracted to `vehicles/MRJ/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | MRJ.VXL | TIBSUN.MIX/LOCAL.MIX | FACE3661 | 18758 | no |
  | MRJ.HVA | TIBSUN.MIX/LOCAL.MIX | F538458A | 88 | no |
  | MRJTUR.VXL | TIBSUN.MIX/LOCAL.MIX | 502B203B | 1478 | no |
  | MRJTUR.HVA | TIBSUN.MIX/LOCAL.MIX | 8044C0BF | 88 | no |

- **Completeness:** Body, turret and HVAs. No rules, art, cameo, voice; TS has no radar-jamming code.
- **Missing:** rules, art, cameo, voice, a jamming effect
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4.
- **Restore:** large. As a plain vehicle it is medium; as a jammer it needs new engine code (TS radar has no jam state).

### MLRS

- **What it is:** Tracked rocket launcher: hull ("BODY") with a large box launcher turret ("LAUNCH03").
- **Where it comes from:** Tiberian Dawn id MLRS; CNCNZ #24 lists "an MLRS" (https://cncnz.com/features/command-conquer-trivia/3/). The shipped GDI Hover MLRS is HVR, unrelated to this file.
- **Preview:** `MLRS/MLRS_facings.png`. What it shows: Tracked chassis carrying a big slab-sided launcher box; at offset 0 the turret sits on the rear half of the hull.
- **Files** (all extracted to `vehicles/MLRS/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | MLRS.VXL | TIBSUN.MIX/LOCAL.MIX | 4F305B57 | 14757 | no |
  | MLRS.HVA | TIBSUN.MIX/LOCAL.MIX | B9BA841E | 88 | no |
  | MLRSTUR.VXL | TIBSUN.MIX/LOCAL.MIX | 294FADEF | 8407 | no |
  | MLRSTUR.HVA | TIBSUN.MIX/LOCAL.MIX | 26B9DE04 | 88 | no |

- **Completeness:** Body, turret and HVAs. No rules, art, cameo, voice.
- **Missing:** rules, art, cameo, voice
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree. The word MLRS in AI.INI/RULES.INI only names the Hover MLRS (HVR).
- **Coverage:** covered in cut_features.md B4.
- **Restore:** medium. INI work and a cameo.

### UTNK

- **What it is:** Tracked vehicle whose tracks wrap the whole hull ("DUMMY01"): an early subterranean tank.
- **Where it comes from:** CNCNZ #24 lists "an unfinished Devil's Tongue" (https://cncnz.com/features/command-conquer-trivia/3/); cut_features.md B4 calls UTNK the old Devil's Tongue. CNCNZ #24 lists "Devil's Tongue WIP (UTNK)" by id (re-read 2026-11-19), so the identification comes from that page; the "Underground TaNK" expansion of the id is my guess.
- **Preview:** `UTNK/UTNK_facings.png`. What it shows: Low tracked body with grey tread loops around it, a yellow remap frame and two yellow hatches; no drill and no flame projector, so it looks unfinished.
- **Files** (all extracted to `vehicles/UTNK/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | UTNK.VXL | TIBSUN.MIX/LOCAL.MIX | 90DBBDC3 | 20927 | no |
  | UTNK.HVA | TIBSUN.MIX/LOCAL.MIX | 6651628A | 88 | no |

- **Completeness:** Body and HVA only; no turret, weapon, rules, art, cameo, voice. The shipped Devil's Tongue is SUBTANK.
- **Missing:** weapon mount, drill, rules, art, cameo, voice
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** covered in cut_features.md B4.
- **Restore:** large. The model is unfinished and duplicates the shipped Devil's Tongue; it would need new art work to be worth using.

### PROBE

- **What it is:** Hovering probe ("CENTRAL SHAFT"): a vertical shaft with a drum, two arms or rotor housings at the top, an antenna and dangling legs. SEEKICON.SHP is its cameo.
- **Where it comes from:** The probable voxel hunter-seeker (cut_features.md B3, citing TCRF). CNCNZ #24 lists "a probe" (https://cncnz.com/features/command-conquer-trivia/3/). SEEKICON (A11) shows a brass flying droid with dangling legs that matches the voxel.
- **Preview:** `PROBE/PROBE_facings.png`, `PROBE/SEEKICON_preview.png`. What it shows: Voxel: upright yellow (remap) body with black legs below and black arm/antenna pieces on top; 6 of its 564 voxels use palette indices 204-207, bright magenta in UNITTEM.PAL (the pink dots; faithful to the file, not a render fault). Only 131 voxels are remap colour; the yellow body is fixed index 178. Cameo (CAMEO.PAL): the same probe, brass, hovering in a dark cave.
- **Files** (all extracted to `vehicles/PROBE/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | PROBE.VXL | TIBSUN.MIX/LOCAL.MIX | 2744EE82 | 4906 | no |
  | PROBE.HVA | TIBSUN.MIX/LOCAL.MIX | 98DDE925 | 24 | no |
  | SEEKICON.SHP | TIBSUN.MIX/CONQUER.MIX | 945B9EAE | 3104 | no |

- **Completeness:** Body and cameo; PROBE.HVA is a 24-byte header-only stub (0 sections), so the engine has no matrix for the section (the preview uses identity). No rules or art for a voxel hunter-seeker; the shipped Hunter-Seeker is the SHP GGHUNT.
- **Missing:** a real HVA, rules and art (or an art swap for GHUNTER/NHUNTER), magenta indices recoloured, voice not needed
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree. SEEKICON.SHP is also named by nothing (index: unused). Map hits for "Probe" are team names ("AI Infantry Probe").
- **Coverage:** covered in cut_features.md B3, B4.
- **Restore:** medium. A one-section identity HVA is trivial to make; swapping it in as the hunter-seeker image is INI work, but the magenta palette slots and the cameo palette need checking.

### TRUK

- **What it is:** Six-wheeled covered cargo truck ("CHASIS").
- **Where it comes from:** Red Alert 1 id TRUK (Supply Truck); TS-era voxel. Not in the CNCNZ #24 list and not in cut_features.md. The shipped civilian trucks are TRUCKA/TRUCKB.
- **Preview:** `TRUK/TRUK_facings.png`. What it shows: Military cargo truck: cab, long canvas-covered bed, six black wheels; body yellow, about half of its voxels remap, the rest fixed colours.
- **Files** (all extracted to `vehicles/TRUK/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | TRUK.VXL | TIBSUN.MIX/LOCAL.MIX | 56B07A3F | 17625 | no |
  | TRUK.HVA | TIBSUN.MIX/LOCAL.MIX | A03AA576 | 88 | no |

- **Completeness:** Body and HVA. No rules, art, cameo, voice.
- **Missing:** rules, art, cameo, voice
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** not covered by cut_features.md.
- **Restore:** small. A civilian/neutral vehicle needs only rules and art (civilian units need no cameo or voice); medium if it is to be buildable.

### TRUCK2

- **What it is:** Small open-bed truck or pickup ("ICP34").
- **Where it comes from:** Unknown. No TD/RA id matches; the name suggests a second truck design beside TRUK or the shipped TRUCKA/TRUCKB. "Truck2" appears in CITYSCAP.MAP only as a team/trigger label. Unconfirmed.
- **Preview:** `TRUCK2/TRUCK2_facings.png`. What it shows: Crude, flat-shaded pickup with a cab, an open box bed and black wheels; lower detail than TRUK.
- **Files** (all extracted to `vehicles/TRUCK2/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | TRUCK2.VXL | TIBSUN.MIX/LOCAL.MIX | 3D196D77 | 10214 | no |
  | TRUCK2.HVA | TIBSUN.MIX/LOCAL.MIX | ED768DF3 | 88 | no |

- **Completeness:** Body and HVA. No rules, art, cameo, voice.
- **Missing:** rules, art
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree. MULTI.MIX CITYSCAP.MAP lines 6163 and 6366 are "Name=Truck2" labels, not unit placements.
- **Coverage:** not covered by cut_features.md.
- **Restore:** small. As a civilian vehicle only rules and art are needed.

## Abandoned debris, meteor and projectile voxels

The index put every unused voxel in this class. These four are not vehicles; they are listed here so they are not lost between lanes.

### AXLE

- **What it is:** Debris piece: a single bar, "FRONT AXLE" (2x13x2 voxels).
- **Where it comes from:** Same family as the shipped debris voxels TIRE, PIECE and GASTANK (DebrisTypes / BarrelDebris). Own reading of the section name; no web source.
- **Preview:** `AXLE/AXLE_facings.png`. What it shows: A plain dark grey bar; nothing else.
- **Files** (all extracted to `vehicles/AXLE/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | AXLE.VXL | TIBSUN.MIX/LOCAL.MIX | 5D72F70C | 1312 | no |
  | AXLE.HVA | TIBSUN.MIX/LOCAL.MIX | ABF82845 | 88 | no |

- **Completeness:** VXL and HVA; needs only a [VoxelAnims] entry and a DebrisTypes= use.
- **Missing:** [VoxelAnims] type, a DebrisTypes user
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree. DebrisTypes in RULES.INI name only TIRE (and maps name PIECE).
- **Coverage:** not covered by cut_features.md.
- **Restore:** small. INI only: a VoxelAnims entry copied from TIRE and DebrisTypes=TIRE,AXLE on wheeled vehicles.

### MTRT

- **What it is:** Tiny rock ("SPHERE01", 5x4x3 voxels).
- **Where it comes from:** Name pattern MTR+S/B/T: [METEOR01] Image=MTRS, [METEOR02] Image=MTRB and [PEBBLE] Image=MTRB are the used meteor voxels, so MTRT is most likely a third (tiny) meteor size. HVA header "D:\PROJECTS\SUN" (later export path). Inference, unconfirmed.
- **Preview:** `MTRT/MTRT_facings.png`. What it shows: A small dark brown/red/black lump, same colouring as a meteor rock.
- **Files** (all extracted to `vehicles/MTRT/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | MTRT.VXL | TIBSUN.MIX/LOCAL.MIX | A92155EE | 1243 | no |
  | MTRT.HVA | TIBSUN.MIX/LOCAL.MIX | 5FAB8AA7 | 88 | no |

- **Completeness:** VXL and HVA.
- **Missing:** a VoxelAnims type with Image=MTRT (or use as a meteor Spawns= fragment)
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** not covered by cut_features.md.
- **Restore:** small. INI only.

### MISL

- **What it is:** Plain missile ("CONE01", 10x2x2).
- **Where it comes from:** Voxel projectile; the engine draws voxel bullets (bullet.cpp:929 IsVoxel) and the shipped MISLCHEM/MISLMLTI are used that way by ChemMissile/MultiMissile. MISL was probably a generic missile body. Inference.
- **Preview:** `MISL/MISL_facings.png`. What it shows: A white square-section block (32 voxels, section "CONE01", so not a cone) with a grey band and dark tail.
- **Files** (all extracted to `vehicles/MISL/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | MISL.VXL | TIBSUN.MIX/LOCAL.MIX | 34E4A706 | 1194 | no |
  | MISL.HVA | TIBSUN.MIX/LOCAL.MIX | C26E784F | 88 | no |

- **Completeness:** VXL and HVA.
- **Missing:** a projectile art section with Voxel=yes and an Image= on a missile projectile
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** not covered by cut_features.md.
- **Restore:** small. INI only (art [MISL] Voxel=yes; Image=MISL on a projectile); visual check of scale needed.

### MISLORCA

- **What it is:** Orca missile ("MISSILE ORCA", 6x3x3).
- **Where it comes from:** Section name says it is the Orca's missile; same projectile family as MISL. HVA header "D:\PROJECTS\TSU" (the later TS path also seen in DSHP/ICBM).
- **Preview:** `MISLORCA/MISLORCA_facings.png`. What it shows: A tiny (15 voxels) grey-white missile with red and brown fins at one end.
- **Files** (all extracted to `vehicles/MISLORCA/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | MISLORCA.VXL | TIBSUN.MIX/LOCAL.MIX | 9FE5EB4F | 1171 | no |
  | MISLORCA.HVA | TIBSUN.MIX/LOCAL.MIX | 696F3406 | 88 | no |

- **Completeness:** VXL and HVA.
- **Missing:** art section Voxel=yes, Image= on the Orca's projectile
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** not covered by cut_features.md.
- **Restore:** small. INI only; it replaces an SHP missile with a voxel one.

### MISLSAM

- **What it is:** SAM missile ("CYLINDER01", 12x5x5).
- **Where it comes from:** Name says SAM missile; same family. HVA header "D:\PROJECTS\TSU".
- **Preview:** `MISLSAM/MISLSAM_facings.png`. What it shows: A grey cylinder with two sets of red fins (mid and tail).
- **Files** (all extracted to `vehicles/MISLSAM/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | MISLSAM.VXL | TIBSUN.MIX/LOCAL.MIX | AF77E6B9 | 1718 | no |
  | MISLSAM.HVA | TIBSUN.MIX/LOCAL.MIX | A0819552 | 88 | no |

- **Completeness:** VXL and HVA.
- **Missing:** art section Voxel=yes, Image= on the SAM projectile
- **Evidence:** No [section] in RULES.INI+FIRESTRM.INI or ART.INI+ARTFS.INI; no list entry; not named in SOUND01.INI, AI.INI/AIFS.INI, THEME, any of the 101 shipped maps/missions (map hits for the word are only trigger/team labels), nor as a string literal in the original engine (OpenTS-src dbfbfbfa) or the current tree
- **Coverage:** not covered by cut_features.md.
- **Restore:** small. INI only.

## Dead rules types of this class (no files abandoned)

### DPOD (aircraft type)

- **What it is:** [DPOD] "Drop Pod" aircraft type (TechLevel -1, Owner GDI, Primary Vulcan2, Passengers 5).
- **Evidence:** Dead type: not buildable, no CrateGoodie, not placed in any map, no key spawns it. Its files are not clearly abandoned: the engine loads DPOD.VXL/DPOD.HVA by name at startup (init.cpp:2397, 2405 in the current tree). Review caveat: the only other mention of the loaded `DropPodVoxel` is its declaration (globals.cpp:233; same in dbfbfbfa), no code reads it, `AIRCRAFT_DPOD` is only an enum entry, and `DropPodLocomotionClass` draws through the object's own art. Whether the pod model is ever drawn is unconfirmed; the files are treated as used because the engine names them. A map (FINAL CONFLICT, MAPS01 C6F2DA99) overrides `[DPOD] Primary=None` and `DropPodWeapon=None`: a rules override, not a spawn.
- **Coverage:** not covered by cut_features.md.
- **Restore:** none. Nothing to restore; the type is vestigial.

### 4TNKTURRET (voxel anim)

- **What it is:** [4TNKTURRET] "Mammoth Tank Turret": a turret that flies off a destroyed Mammoth (ShareTurretData=yes, ShareSource=4TNK, Damage 30, ExpireAnim TWLT036).
- **Evidence:** Listed in [VoxelAnims] (position 5) but no DebrisTypes=, Explosion= or trigger names it; the index found no Meteor Impact trigger with that index. The engine reads ShareTurretData (vanimtype.cpp:133) and spawns VoxelAnims only from DebrisTypes (techno.cpp:4989) or trigger actions (taction.cpp:1893). It reuses 4TNKTUR.VXL, which is used.
- **Coverage:** not covered by cut_features.md.
- **Restore:** small. INI only: DebrisTypes=4TNKTURRET on [4TNK]; check ShareTurretData draws the turret.

### SONICTURRET (voxel anim)

- **What it is:** [SONICTURRET] "Disruptor Turret": flying turret debris for the Disruptor (ShareSource=SONIC, Damage 90).
- **Evidence:** Same as 4TNKTURRET ([VoxelAnims] position 4, nothing spawns it). SONICTUR.VXL is used by the Disruptor.
- **Coverage:** not covered by cut_features.md.
- **Restore:** small. INI only: DebrisTypes=SONICTURRET on [SONIC].

## Covered items extracted for reference (used in the finished game)

These are cut_features.md items whose files had never been extracted. They are **not** abandoned; the files are here so the set is complete.

### 4TNK

- **What it is:** Mammoth Tank (TD-style), body, turret with twin guns and tusk missile pods, barrel.
- **Where it comes from:** Tiberian Dawn Mammoth Tank, rebuilt as a voxel; cut_features.md A6.
- **Preview:** `4TNK/4TNK_facings.png`. What it shows: Wide twin-barrel tank with side missile pods and two antennas; complete.
- **Files** (all extracted to `vehicles/4TNK/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | 4TNK.VXL | TIBSUN.MIX/LOCAL.MIX | 8C9A1DE6 | 23783 | yes |
  | 4TNK.HVA | TIBSUN.MIX/LOCAL.MIX | 7A10C2AF | 88 | yes |
  | 4TNKTUR.VXL | TIBSUN.MIX/LOCAL.MIX | AE13B20B | 11355 | yes |
  | 4TNKTUR.HVA | TIBSUN.MIX/LOCAL.MIX | A1E5C1E0 | 88 | yes |
  | 4TNKBARL.VXL | TIBSUN.MIX/LOCAL.MIX | 087C387A | 4007 | yes |
  | 4TNKBARL.HVA | TIBSUN.MIX/LOCAL.MIX | FEF6E733 | 88 | yes |

- **Completeness:** Body, turret, barrel, HVAs, rules, art, voice; no cameo.
- **Missing:** cameo
- **Evidence:** USED: [4TNK] in RULES.INI, CrateGoodie=yes, placed in 4 campaign maps (index used_reasons); extracted for reference only.
- **Coverage:** covered in cut_features.md A6.
- **Restore:** none. Already in play; a cameo is optional (A6).

### FTNK

- **What it is:** Flame Tank (TD-style) image of FS [FLMTNK].
- **Where it comes from:** Tiberian Dawn Flame Tank; cut_features.md A8. The older TIBSUN LOCAL ART.INI (shadowed by patch.mix) still has a commented ";[FTNK] ;Voxel=yes" block.
- **Preview:** `FTNK/FTNK_facings.png`. What it shows: Small tracked hull, yellow (37 percent remap voxels), with two big white fuel tanks/projector drums on top.
- **Files** (all extracted to `vehicles/FTNK/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | FTNK.VXL | TIBSUN.MIX/LOCAL.MIX | 62EF8B0B | 16597 | yes |
  | FTNK.HVA | TIBSUN.MIX/LOCAL.MIX | 94655442 | 88 | yes |

- **Completeness:** Body, HVA, rules (FIRESTRM [FLMTNK] Image=FTNK), art; no turret, no cameo.
- **Missing:** cameo
- **Evidence:** USED: FIRESTRM.INI [FLMTNK] Image=FTNK, CrateGoodie, 5 FS maps.
- **Coverage:** covered in cut_features.md A8.
- **Restore:** none. Already in play (A8).

### ICBM

- **What it is:** Missile launcher truck that deploys into GAICBM.
- **Where it comes from:** cut_features.md A7.
- **Preview:** `ICBM/ICBM_facings.png`. What it shows: Long multi-axle dark grey launcher with a yellow frame and cyan lights.
- **Files** (all extracted to `vehicles/ICBM/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | ICBM.VXL | TIBSUN.MIX/LOCAL.MIX | E1340E3C | 42958 | yes |
  | ICBM.HVA | TIBSUN.MIX/LOCAL.MIX | 17BED175 | 88 | yes |

- **Completeness:** Body, HVA, rules, art; no cameo.
- **Missing:** cameo
- **Evidence:** USED: [GAICBM] UndeploysInto=ICBM and a NOD12A team (trigger-dependent; unconfirmed).
- **Coverage:** covered in cut_features.md A7.
- **Restore:** none. Already in play (A7).

### DSHP

- **What it is:** Orca Dropship of the dropship loadout.
- **Where it comes from:** cut_features.md A1.
- **Preview:** `DSHP/DSHP_facings.png`. What it shows: Large brown/gold dropship (only 14 percent remap voxels, mostly fixed colours) with four engine nacelles and a red cargo stripe.
- **Files** (all extracted to `vehicles/DSHP/`):

  | File | Container | Id | Bytes | Read by the game |
  |---|---|---|---|---|
  | DSHP.VXL | TIBSUN.MIX/LOCAL.MIX | 2404F776 | 90396 | yes |
  | DSHP.HVA | TIBSUN.MIX/LOCAL.MIX | D28E283F | 88 | yes |

- **Completeness:** Body, HVA, rules, art, voices.
- **Missing:** nothing for the model; the loadout screen is the cut part (A1)
- **Evidence:** USED: [DSHP] in [AircraftTypes] and used by maps and engine (index).
- **Coverage:** covered in cut_features.md A1.
- **Restore:** none. Model in play; A1 covers the screen.

## Review pass corrections (2026-11-19)

Refutation search: every one of the 25 names was searched as a whole word in all 121 extracted text files (rules, art, sound, AI, themes, 101 maps and missions), the install-root INIs (`rules.ini`, `art.ini`, `firestrm.ini`, `YRPARITY.INI`, `AI.INI`, ...), the 39 maps in `Maps/`, the engine tree and the original engine (dbfbfbfa). No item turned out to be used: **the "Used after all" list is empty.** Hits checked and rejected: JEEP (`41=JEEP` list entry; `UNIT_JEEP` in drive.cpp:766 and vehiclelights_data.h:43; nothing spawns it), team names ("AI Heli n", "AI Arty n", "Name=Arty", "Name=MLRS", "AI ... Probe", "Truck2" in Firestorm/cityscap.map), `TRAN` in the string test at shaderfx.cpp:1411 (it excludes ORCATRAN; not a unit), TRUCKA/TRUCKB (different, used units), base64 map data. Debris: the only `DebrisTypes` value in any rules file is TIRE and the only spawn path is techno.cpp:5395, so 4TNKTURRET and SONICTURRET stay dead; METEOR01/02 use MTRS/MTRB, not MTRT. Novelty: none of TRUK, TRUCK2, AXLE, MTRT, MISL, MISLORCA, MISLSAM, DPOD, 4TNKTURRET, SONICTURRET appears in cut_features.md or changes_from_opents.md.

Files: all 28 records' files exist, none is empty, sizes match `items.json`, every VXL has the "Voxel Animation" magic, every HVA length matches its frame and section counts (PROBE.HVA: 24 bytes, 0 sections, as stated), every preview is a 1024x384 PNG (SEEKICON_preview 256x192). Every preview was opened.

Corrections made:
1. JEEP preview was mis-assembled (gun floating above the roof, body 45 units low): redrawn by section name with `tools/mix/vehicles_check_jeep.py`; text and `info.json` updated.
2. TRAN is not "remap": no remap voxels, yellow is fixed index 181 (same for HELI and HIND). DSHP (14 percent remap), FTNK (37), TRUK (49) and PROBE (23) were also described as remap; wording fixed.
3. HVA header strings: MTRT, MISLORCA, MISLSAM, ICBM and DSHP have "D:\PROJECTS\..." headers, not "C:\3DSMAX\MESHE"; the "all 3ds Max exports" claim is narrowed.
4. UTNK: CNCNZ #24 itself says "Devil's Tongue WIP (UTNK)"; the match is no longer "likely but unconfirmed".
5. DPOD: "the engine loads DPOD.VXL for the drop pod super weapon" is only half supported; the load is real, a consumer is not found. Marked unconfirmed (no files extracted).
6. Preview descriptions fixed for HIND, MISL, MISLORCA, ICBM, PROBE (6 magenta voxels) and the ICBM evidence line.
7. The "19 differing overrides" sentence could not be reproduced; replaced by the checked statement that no VXL/HVA is overridden.
8. Left as they were (weak): the MTRT meteor guess, TRUCK2's identity, the restore-effort grades. Regenerating with `vehicles_catalogue.py` would overwrite these corrections.

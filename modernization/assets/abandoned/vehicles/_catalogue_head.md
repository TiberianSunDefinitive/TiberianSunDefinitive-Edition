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


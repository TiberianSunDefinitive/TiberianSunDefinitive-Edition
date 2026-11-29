# Tiberian Sun / Firestorm: abandoned assets

Status: research only. Nothing listed here is installed in the game, and no INI the game reads was changed. Compiled 2026-11-19 from the sweep in `modernization/assets/abandoned`. This catalogue extends [cut_features.md](cut_features.md) and refers to its items by id (A1-A11, B1-B14, "section 4"). Each table links to the lane catalogue that holds the full evidence, file ids and preview notes.

## Method and limits

"Abandoned" means the file ships in the 2.03 + Firestorm archives but the finished game never reaches it. A file counts as used when the final rules or art (RULES.INI + FIRESTRM.INI, ART.INI + ARTFS.INI), SOUND01.INI, the theme or AI files, one of the 101 shipped maps and missions, or the original engine (OpenTS-src commit `dbfbfbfa`) names it in a way that can happen in play. Appearing only in a registration list such as `[Animations]` or `[SoundList]` does not count as use.

1. **Index.** `tools/mix/build_abandoned_index.py` walked all 44 archives, nested ones included: 7,016 records, 5,186 distinct ids, all but 4 named. It judged 4,845 records used and 2,171 unused. Of the unused, 1,644 are byte-identical copies shadowed by another archive and 4 are MIX containers. Its candidate table lists 526 files and 150 dead types or sections. That table does not add up to 2,171 − 1,644 − 4 = 523, and the gap of 3 was not traced. See [`_index/README.md`](../assets/abandoned/_index/README.md).
2. **Lanes.** Four lanes checked every candidate by hand against the rules, maps and engine, extracted the files with SHA-1 checks, and drew previews. They then ran a second pass that tried to prove each item used.

   | Lane | Catalogue | Entries | Raw files extracted |
   |---|---|---|---|
   | Vehicles and aircraft | [vehicles/CATALOGUE.md](../assets/abandoned/vehicles/CATALOGUE.md) | 21 abandoned file sets, 3 dead types, 4 covered items for reference | 65 abandoned + 12 reference |
   | Infantry and creatures | [infantry/CATALOGUE.md](../assets/abandoned/infantry/CATALOGUE.md) | 5 | 5 abandoned + 3 used, for reference (+3 palettes) |
   | Structures, terrain, overlays, animations, interface | [structures/CATALOGUE.md](../assets/abandoned/structures/CATALOGUE.md) | 15 sections, about 45 items | 164 |
   | Audio | [audio/CATALOGUE.md](../assets/abandoned/audio/CATALOGUE.md) | 16 (+1 dropped) | 291 AUD, 261 of them A9 speech |

3. **Refuted by the lanes.** These were checked and found used: `MEMPFX.SHP` (Mobile EMP AnimList), `ELECTRO.SHP` and `ELECTRO1.AUD` (anim enum entry 1, `infantry.cpp:472`), `NET_LOADGAME.SHP` (a CRC mis-name for the used `RG09D2.SHP`), and `EXPNEW03`/`KLAX1` (map "Play sound" triggers). The index's claim that the code never uses the anim enum is wrong for entries 0 and 1.

**Limits.**

- The engine model can miss names the code builds at run time. MEMPFX and ELECTRO were two such misses. Every "abandoned" verdict below is therefore as strong as the search, and no stronger.
- The verdicts assume Firestorm is installed. The Tiberian Sun takes of DEDMAN4/5 are abandoned only under that assumption.
- No sound was listened to. The words given for speech come from comments in the engine headers and SOUND.INI.
- Red Alert art was viewed in Tiberian Sun palettes only.
- Web identification rests on one page: CNCNZ trivia #24 (https://cncnz.com/features/command-conquer-trivia/3/). TCRF returned a bot-check page on 2026-11-19, and the PPM thread gave no file names.
- The `video_text_other` candidates were not catalogued. They are superseded data files rather than assets: the TS-era RULES/ART/AI/TEMPERAT/KEYBOARD/TUTORIAL INIs in LOCAL, XCC name databases, and MOVIES02's copy of `INTRO.VQA`. The one exception is `B09D6AE4` (see "Could not identify").

Effort: **S** means INI keys only. **M** means some new art, an HVA fix or a small code hook. **L** means new art or new engine logic. Folders are relative to `modernization/assets/abandoned/`.

## Vehicles and aircraft

Detail: [vehicles/CATALOGUE.md](../assets/abandoned/vehicles/CATALOGUE.md). One facing of each model: [vehicles_sheet.png](../assets/abandoned/vehicles_sheet.png).

| Name | What it is | Complete / missing | Covered | Effort | Folder |
|---|---|---|---|---|---|
| 1TNK | Light tank, body + turret + barrel | Model complete; no rules, art, cameo or voice | B4 | M | `vehicles/1TNK` |
| 2TNK | Medium tank (Abrams-like) | Same as 1TNK | B4 | M | `vehicles/2TNK` |
| 3TNK | Twin-barrel heavy tank | Same; `3TNKBARL.HVA` **is present**, although B4 says it is missing | B4 | M | `vehicles/3TNK` |
| ARTY | Self-propelled artillery | Body + barrel, no turret part; no rules, art, cameo or voice | B4 | M | `vehicles/ARTY` |
| M113 | Tracked APC with .50 cal | Model complete; no rules, art, cameo or voice | B4 | M | `vehicles/M113` |
| MNLY | Mine-layer | Byte copy of the M113 hull; no mine logic in TS | B4 | L | `vehicles/MNLY` |
| MLRS | Tracked rocket launcher | Model complete; no rules, art, cameo or voice | B4 | M | `vehicles/MLRS` |
| MRJ | Mobile radar jammer | Model complete; no jamming code | B4 | L | `vehicles/MRJ` |
| JEEP | Hum-vee with roof gun | JEEP.HVA has 1 section for a 2-section VXL; dangling `41=JEEP` list entry | B4 | M | `vehicles/JEEP` |
| UTNK | Early Devil's Tongue | Unfinished: no weapon or drill | B4 | L | `vehicles/UTNK` |
| HELI | Longbow (section "APACHE") | Rotor fused into the hull, colours outside the remap range | B4, B10 | L | `vehicles/HELI` |
| HIND | Hind gunship | Rotor modelled as a solid black disc that hides the hull | B4, B10 | L | `vehicles/HIND` |
| TRAN | Chinook, tandem rotors | Fused rotors, green "wrong palette" blades | B4, B10 | L | `vehicles/TRAN` |
| PROBE | Voxel hunter-seeker + SEEKICON cameo | HVA is a 24-byte stub; 6 magenta voxels | B3, B4, A11 | M | `vehicles/PROBE` |
| TRUK | Six-wheel cargo truck | Model complete; no rules or art | new | S (civilian) | `vehicles/TRUK` |
| TRUCK2 | Small pickup, identity unconfirmed | Model complete; no rules or art | new | S (civilian) | `vehicles/TRUCK2` |
| AXLE | "FRONT AXLE" debris voxel | Complete; needs a `[VoxelAnims]` entry | new | S | `vehicles/AXLE` |
| MTRT | Tiny rock, probably a third meteor size (inference) | Complete; needs a `[VoxelAnims]` entry | new | S | `vehicles/MTRT` |
| MISL | Generic voxel missile | Complete; needs art `Voxel=yes` and a projectile `Image=` | new | S | `vehicles/MISL` |
| MISLORCA | Orca missile | Same as MISL | new | S | `vehicles/MISLORCA` |
| MISLSAM | SAM missile | Same as MISL | new | S | `vehicles/MISLSAM` |
| 4TNKTURRET | Dead voxel-anim type: Mammoth turret flying off | Rules complete; nothing names it in `DebrisTypes` | new | S | none (files used) |
| SONICTURRET | Dead voxel-anim type: Disruptor turret flying off | Same | new | S | none (files used) |
| DPOD | Dead aircraft type "Drop Pod" | Vestigial; DPOD.VXL is loaded at startup but no reader was found (unconfirmed) | new | none | none |
| 4TNK, FTNK, ICBM, DSHP | In play; extracted for reference only | Lack cameos (A6, A8, A7) | A6, A8, A7, A1 | none | `vehicles/4TNK` etc. |

## Infantry and creatures

Detail: [infantry/CATALOGUE.md](../assets/abandoned/infantry/CATALOGUE.md). The voice items of this lane (15-I002, DEDGIRL3, DEDMAN4/5) are listed under Audio.

| Name | What it is | Complete / missing | Covered | Effort | Folder |
|---|---|---|---|---|---|
| F4F38B70 | Firestorm copy of civilian CIV2.SHP with the 48 standing-fire frames filled in, probably for FSGDI03's armed civilians | Complete, but the fire frames are placeholders (no gun, no flash); its name is unknown, so nothing can load it until it is served under a real name | section 4 (now identified) | S | `infantry/F4F38B70` |
| WEEDGUY | Chem Spray Infantry: rules and art keys only, no sprite or sequence; WEATICON is used by ELCAD | Already restored by this project | B1 | done | `infantry/WEEDGUY` |

The lane found no other abandoned infantry. CHAMSPY, ELCAD, HUEY and CIV4-6 are placed or redefined by stock maps.

## Structures, terrain and overlays

Detail: [structures/CATALOGUE.md](../assets/abandoned/structures/CATALOGUE.md), items 1-8.

| Name | What it is | Complete / missing | Covered | Effort | Folder |
|---|---|---|---|---|---|
| GTCOMMMK | Build-up of a GDI communications centre (lattice tower, dish, two pads); `GACOMM_*` anims commented out in RULES.INI | Build-up only: no main image, damage frames, snow art, cameo or rules | new | L | `structures/GTCOMM` |
| GTDROP, GTDROPMK, GTDROP_A/B, GBAYICON | Dropship Bay with build-up, rotating dish and pad lights | No snow art. B2 says "no rules"; in fact there is a full commented-out `;[GADROP]` block. The project's Orbital Drop uses GTDROP but not the build-up or anims | B2, A11 | S | `structures/GADROP_DROPSHIP_BAY` |
| TRTUNN01-04 | Train-tunnel portal overlays (`TRACKTUNNEL01-04`) | Temperate complete; the snow files are "TUNNEL" placeholders; no map places them | new | M (S temperate) | `structures/TRACKTUNNEL` |
| ISHORE01-48.TEM | Temperate-palette ice-shore tiles | Only SNOW.INI has the set; temperate ICE01-03 do not exist | new | M | `structures/ISHORE_TEM` |
| CLIFF41/42.TEM | Cliff tiles beyond the set count | Byte copies of CLIFF34/34A | new | nothing to restore | `structures/CLIFF41_42_TEM` |
| TUNNEX01.TEM (TS) | TS tunnel-exit tile | Superseded by the Firestorm copy (14 bytes differ) | new | nothing to restore | `structures/TUNNEX01_TS` |
| BTIB01-03 | Static big-blue Tiberium overlay images | Complete; the overlays use `Image=None` + `CellAnim=BIGBLUE` | new (related A10) | S | `structures/BTIB` |
| GOLD01-04, GEM01-04 | Red Alert ore and gems | Red Alert palette and scale | new | L | `structures/RA_ORE_GEMS` |
| HBOX, HBOXMAKE | Red Alert pillbox and build-up | Same | new | L | `structures/RA_HBOX` |
| MSLO, MSLOMAKE | Red Alert missile silo and build-up | Same | new | L | `structures/RA_MSLO` |
| GAP, GAPMAKE | Red Alert gap generator | Same | new | L | `structures/RA_GAP` |
| MINE | Red Alert ore mine | Same | new | L | `structures/RA_MINE` |
| BOXES01-09, ICE04/05, DUMMY*, V16-18, GAGREEN and other dead types | Rules entries with no art of their own | Nothing to extract | partly B6, B7, A2 | — | none |

## Animations and effects

Detail: [structures/CATALOGUE.md](../assets/abandoned/structures/CATALOGUE.md), items 9-10. Unless noted, each type is listed in `[Animations]` but nothing starts it.

| Name | What it is | Complete / missing | Covered | Effort | Folder |
|---|---|---|---|---|---|
| BURN-S/M/L | Ground fires in three sizes, chained by `Next=` | Complete | new | S | `structures/BURN_SML` |
| FIRE4 | Tiny flame | Complete | new | S | `structures/FIRE4` |
| CLDRNGL1/L2/MD/SM | Shockwave dust rings, four sizes | Complete | new | S | `structures/CLDRNG` |
| DIRTEXPL | Dirt-spray explosion (sound EXPDIRT1) | Complete | new | S | `structures/DIRTEXPL` |
| HEALONE | Spinning red-cross heal marker | Complete | new | S | `structures/HEALONE` |
| INFDIE | Soldier blown back into a puddle | Intended palette unconfirmed | new | S | `structures/INFDIE` |
| METLTRAL | Metal-debris trail puff | Complete | new | S | `structures/METLTRAL` |
| MLTIMISL | Rotating multi-missile launcher, top view | Complete | new | S | `structures/MLTIMISL` |
| SMOKLAND | Large burning smoke plume | Complete | new | S | `structures/SMOKLAND` |
| STEAMPUF | Tiny steam puff | Complete | new | S | `structures/STEAMPUF` |
| TREESPRD | Faint 144x122 speckle mask | Content unknown | new | S | `structures/TREESPRD` |
| TWINKLE1-3 | Star twinkles | Complete | new | S | `structures/TWINKLE` |
| WAKE1 (TEM, SNO) | Water wake ring; game uses WAKE2 | Complete | new | S | `structures/WAKE1` |
| FLAK, W_PIFF | Flak burst, bullet puff (TD/RA names) | Complete | new | S | `structures/FLAK`, `structures/W_PIFF` |
| 50CAL | Near-empty 24x24 frame | Name is a low-confidence brute-force match | new | — | `structures/50CAL` |
| PATRIOT | White missile in 32 facings | Needs a projectile | section 4 (now named) | M | `structures/PATRIOT` |
| LREDSMK1, SREDSMK1 | Red puff turning to grey smoke | Complete | section 4 (now named) | S | `structures/REDSMOKE` |
| FLAMTHRO | Flamethrower burst, 4 directions | Needs a weapon | section 4 (now named) | M | `structures/FLAMTHRO` |
| CTDAM_A/B | Dam lights and spray; disabled in ART.INI "to minimize bad palette problem" | Palette problem unresolved | new | S after palette check | `structures/CTDAM_ANIMS` |
| GAFIRE_A | Firestorm Generator ring lighting, both theaters | Complete; no art section | new | S | `structures/GAFIRE_A` |
| NAMISL_A | Nod Missile Silo doors and rising missile | Complete | new | S | `structures/NAMISL_A` |
| NAPULS_A | EMP cannon turret rotating, both theaters | Complete; the building uses `TurretAnim=PULSCAN` instead | new | S | `structures/NAPULS_A` |
| AB147FD5 | Green specks, 23x22, 5 frames | Unknown (see below) | new | — | `structures/AB147FD5` |

## Interface art

Detail: [structures/CATALOGUE.md](../assets/abandoned/structures/CATALOGUE.md), items 11-15.

| Name | What it is | Complete / missing | Covered | Effort | Folder |
|---|---|---|---|---|---|
| FACTICON | Construction Yard cameo | Complete; `[GACNST]` has no `Cameo=` | new | S | `structures/FACTICON` |
| METRICON, BATRICON, MUTCICON, SEEKICON | Cut superweapon cameos | Need superweapon logic (B8) | A11 | M | `structures/CUT_SW_CAMEOS` |
| CELLSEL | Isometric cell outline in 16 colours | Purpose unknown | section 4 (now named) | S | `structures/CELLSEL` |
| HLIGHT | Colour-band test chart | Purpose unknown | section 4 (now named) | S | `structures/HLIGHT` |
| ARROW, EBTN-UP/DN, E_ENHN | Red arrow, green arrow buttons, teal cell diamond | No use known | new | S | `structures/ARROW`, `structures/EBTN`, `structures/E_ENHN` |
| SHIP | Line drawing of a rocket or ship marked "GDI" | Purpose unknown | new | — | `structures/SHIP` |
| SELECT.SHP (TS) | TS selection brackets | Superseded; first 8 frames identical to the FS copy | new | nothing to restore | `structures/SELECT_TS` |
| TITLE.PCX (TS) | TS title screen without the Firestorm banner | Complete; shadowed by the FS copy of the same name | new | S (menu option, needs a renamed copy) | `structures/TITLE_TS` |
| E83FCE15 | WDT copy of the map-selection zooming target | Byte-identical to TARGET1.SHP | new | S | `structures/E83FCE15` |
| LOADOUT, DROP0001-3, DGREEN1-4, etc. | Dropship Loadout screen art | Complete | A1 | S-M | `structures/A1_LOADOUT_ART` |

## Audio

Detail: [audio/CATALOGUE.md](../assets/abandoned/audio/CATALOGUE.md). All files are 22,050 Hz mono IMA ADPCM. Every folder has decoded WAVs and waveform previews.

| Name | What it is | Complete / missing | Covered | Effort | Folder |
|---|---|---|---|---|---|
| EXPNEW02/04/08/16-19 | Seven explosion sounds; 02, 04 and 08 "with glass" | Complete | new | S | `audio/EXPNEW_EXPLOSIONS` |
| EXPDIRT1 | Dirt explosion, Report of the dead DIRTEXPL anim | Complete | new | S | `audio/EXPDIRT1` |
| FACBLD1 | "Factory goes online"; `;Report=FACBLD1` commented out on `[GACNST_D]` | Complete | new | S | `audio/FACBLD1` |
| WRONG1 | "Build queue full" buzz | Complete; needs a code hook | new | M | `audio/WRONG1` |
| DEDGIRL3 | Female death scream skipped by every `VoiceDie` list (DEDGIRL2 is listed twice) | Complete | new | S | `audio/DEDGIRL3`, `infantry/DEDGIRL3` |
| DEDMAN4/5 (TS takes) | Older takes shadowed by the Firestorm copies | Complete; abandoned only with Firestorm installed | new | S (under new names) | `audio/DEDMAN4_DEDMAN5_OLD_TAKES`, `infantry/DEDMAN4_DEDMAN5_TS` |
| 15-I002 | Infantry "Unit ready!" (SOUND.INI comment) | Complete | new (the index said A9) | S | `audio/INF_VOICE_15-I002`, `infantry/15-I002` |
| 70-N012 | Civilian technician "Looks like overtime" (header comment) | Complete | new (the index said A9) | S | `audio/CTECH_VOICE_70-N012` |
| COREFIR1 | Firestorm weapon sound, probably the Core Defender (name guess) | Complete | new | S | `audio/COREFIR1` |
| MOBEMP1 | Mobile EMP discharge, 5.1 s; the weapon uses PLSECAN2 | Complete | new | S | `audio/MOBEMP1` |
| MSG1 | Firestorm message chime; purpose unconfirmed | Complete | new | S | `audio/MSG1` |
| MOUSEON, MOUSEOFF | Campaign map hover sounds; code plays them but MAPSEL.INI comments the keys out | Complete | new | S | `audio/MAPSEL_MOUSEON_MOUSEOFF` |
| CLKTARG | Map-selection click (name guess) | Complete; whether a `Click=` key reaches it is unchecked | new | S-M | `audio/CLKTARG` |
| GUN11 | Gun sound stored in SCORES.MIX; not in any `[SoundList]` | Complete; the project's YRPARITY_COMPLETE.INI names it but it resolves to no sound | new | S | `audio/GUN11` |
| 00-W028/030, 01-W006/014/034 | Five World Domination Tour narrations | Complete; words unknown | new | S after listening | `audio/WDT_VOICEOVERS` |
| 249 speech lines (261 files) | EVA, CABAL and mission speech | Complete; taunts and 00-N156 already restored | A9, B11 | S per line | `audio/A9_SPEECH` |

No abandoned music was found. All 32 themes play. "Initiate" is absent, as cut_features.md section 4 says.

## New finds

These items are not in cut_features.md or changes_from_opents.md:

- **Vehicles:** the TRUK cargo truck and TRUCK2 pickup; the debris voxel AXLE, the meteor fragment MTRT and three projectile voxels (MISL, MISLORCA, MISLSAM); the dead debris types 4TNKTURRET and SONICTURRET, whose rules are complete but which nothing spawns; the vestigial DPOD aircraft type.
- **Infantry:** the section-4 SHP `F4F38B70` is identified as CIV2 with standing-fire frames, not a new infantry.
- **Structures and terrain:** the GTCOMM communications centre build-up; the train-tunnel portal overlays; the temperate ice-shore tiles; the BTIB images; the Red Alert ore, gems, pillbox, missile silo, gap generator and mine art in the theater archives; spare CLIFF and TUNNEX tiles.
- **Animations:** BURN-S/M/L, FIRE4, CLDRNG*, DIRTEXPL, HEALONE, INFDIE, METLTRAL, MLTIMISL, SMOKLAND, STEAMPUF, TREESPRD, TWINKLE, WAKE1, FLAK, W_PIFF; the building anims CTDAM_A/B, GAFIRE_A, NAMISL_A, NAPULS_A; the Dropship Bay's own build-up and anims (B2 named only the image).
- **Interface:** FACTICON, ARROW, EBTN, E_ENHN, SHIP, the TS SELECT and TITLE, and the WDT target copy.
- **Section-4 names:** the six CONQUER sprites are FLAMTHRO, CELLSEL, LREDSMK1, PATRIOT, HLIGHT and SREDSMK1. The names come from the game's own XCC databases.
- **Audio:** everything in the audio table except the A9 speech.

**Corrections to cut_features.md:**

- **B4:** `3TNKBARL.HVA` is present. HELI.VXL is the Longbow and TRAN.VXL the Chinook that B4 says were not found. MNLY is a copy of the M113 hull. JEEP's HVA has one section too few.
- **B2:** a complete commented-out `;[GADROP]` rules block and its `;[GADROP_A/B/BD]` art blocks exist.
- **A5:** stock maps place CHAMSPY (NOD10A, NOD12B), so it is not used only in TMCJ4F.INI.

## Could not identify

| File | Container | What is known |
|---|---|---|
| `F4F38B70` | EXPAND01/ECACHE01 | Content identified (armed CIV2, see Infantry). The name is still unresolved after every INI token, engine literal, XCC database, brute force to 5 characters and about 60 word guesses. |
| `AB147FD5` | TIBSUN/CONQUER | SHP, 23x22, 5 frames: scattered green specks and short vertical streaks. Possibly a sparkle or Tiberium glint. Name and use unknown. |
| `B09D6AE4` | TIBSUN/CONQUER | 32 bytes, almost all zero: a 16-bit 1 at offset 6 and 200 (0xC8) at offset 16. Format unknown; not a sprite, sound or text file. Raw copy in `_extracted/TIBSUN.MIX__CONQUER.MIX/B09D6AE4.bin`. |
| `E83FCE15` | WDT | Name unresolved, but the content is byte-identical to TARGET1.SHP, the map-selection zooming target. |
| `50CAL.SHP` (7B67F207) | TIBSUN/CONQUER | The only brute-force name, low confidence: 81 million guesses against 4 ids, so 0.08 chance matches were expected. A 24x24 frame that is nearly empty. |

Named but with unknown purpose or content: TREESPRD (faint speckles), SHIP (a "GDI" line drawing), HLIGHT and CELLSEL (test or marker charts), CTDAM_B (garbled by the palette problem), INFDIE (palette unclear), TRUCK2 (no TD or RA id matches), MTRT (the meteor reading is an inference), the five WDT narrations (words unknown), MSG1, COREFIR1 and CLKTARG (meanings guessed from the names), and GUN11 (how it got into SCORES.MIX).

## Ready to use

These need only INI keys (rules, art, sound or map INIs), with no new art and no code. They are **not installed**. A key that changes gameplay belongs in the Definitive ruleset. The rest can go in a project-owned art or sound layer.

- **Voxels:** AXLE (`[VoxelAnims]` entry + `DebrisTypes`), MTRT (a VoxelAnims entry or meteor `Spawns=`), MISL / MISLORCA / MISLSAM (art `Voxel=yes`, projectile `Image=`; check the scale), 4TNKTURRET and SONICTURRET (`DebrisTypes=` on 4TNK and SONIC; check that ShareTurretData draws the turret).
- **Civilian vehicles:** TRUK and TRUCK2 as non-buildable civilian units (rules + art, no cameo or voice needed). Each is one section, so no TurretOffset is needed.
- **Building anims:** GADROP_A / GADROP_B on the Orbital Drop bay (`ActiveAnim`, `ActiveAnimTwo`; the art blocks exist, commented out); GAFIRE_A, NAMISL_A and NAPULS_A (art keys). CTDAM_A/B only after the palette check.
- **Effects:** BURN-L/M/S, FIRE4, CLDRNG*, DIRTEXPL (+ EXPDIRT1), HEALONE, METLTRAL, SMOKLAND, STEAMPUF, TWINKLE1-3, WAKE1, FLAK, W_PIFF, LREDSMK1/SREDSMK1 (through `AnimList`, `Explosion=`, `Next=` or `Wake=`).
- **Overlays:** BTIB01-03 (uncomment the art, set `Image=BTIB0n`); TRTUNN01-04 on temperate maps (the types exist, so only map placement is needed).
- **Interface:** FACTICON (`Cameo=FACTICON` on `[GACNST]`); the WDT zooming target (`GDIZoomingTarget`/`NODZoomingTarget` in a WDTMAP.INI copy pointing at TARGET1.SHP).
- **Sounds:** EXPNEW02/04/08/16-19, FACBLD1 (uncomment `Report=` on `[GACNST_D]`), DEDGIRL3 (replace the duplicate DEDGIRL2), 15-I002, 70-N012, COREFIR1, MOBEMP1, MSG1 (`IncomingMessage=`), MOUSEON/MOUSEOFF (MAPSEL.INI keys), GUN11 (register it in `[SoundList]`; that also gives sound to the project's UCM1 garrison weapons).

**Close, but not rules alone:**

- F4F38B70 must be served under a real name.
- PROBE needs an HVA.
- JEEP needs a two-section HVA.
- WRONG1 needs a code hook.
- The WDT narrations need listening first.
- TITLE.PCX (TS) needs a renamed copy.
- The B4 tanks and APCs also need cameos.

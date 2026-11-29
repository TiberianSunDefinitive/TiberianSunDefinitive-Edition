# Abandoned structures, terrain, overlays, animations and interface art

This lane covers abandoned structures, terrain objects, overlays, tiles, animations, effects and interface art in Tiberian Sun 2.03 with Firestorm. It was compiled on 2026-11-19 from the index in `../_index`. Every claim below was checked again against the following sources:

- the final rules: RULES.INI from patch/expand01 plus FIRESTRM.INI, ART.INI plus ARTFS.INI, SOUND01.INI, THEME/THEME01, AI/AIFS, TEMPERAT.INI and SNOW.INI;
- the 101 shipped maps;
- the original engine source, OpenTS commit `dbfbfbfa`;
- the modernized engine in `OpenTS-src/code`, where it matters.

Every game file was opened read only. Nothing was installed and no game INI was changed.

**Tools.** The files were extracted with `modernization/tools/mix/structures_lane.py`, which uses `extract_abandoned.extract`. Previews were drawn by `modernization/tools/mix/abandoned_render.py`, which decodes TS SHP in every compression mode, TMP and PCX. Palettes come straight from the archives.

**Folders.** Each item has its own folder. It holds the raw files under their real names; an unresolved file is named `<container>__<ID>`. Beside them is one PNG frame sheet per file and palette (`<FILE>_<PALETTE>.png`). Files with `_compare_` in their name are renders of the *used* counterpart, for comparison only, and those files were not extracted. `_extract_log.txt` lists every extracted file with its container and size, and `items.json` holds one record per item for the merge step.

**Previews.** Building and unit-palette sheets draw the shadow half of the frames as translucent black. In a frame sheet, frames 0..N/2-1 are the image and the rest are shadows, unless stated otherwise.

**Restore effort.** S means INI or art keys only. M means some engine work or new art. L means new art or a new subsystem.

## Summary

| # | Item | Class | Complete | Covered | Effort |
|---|---|---|---|---|---|
| 1 | GTCOMM (GDI communications centre build-up) | structure | no | no (new) | L |
| 2 | GADROP Dropship Bay: build-up and active anims | structure | no (no snow art) | B2, A11 | S |
| 3 | TRACKTUNNEL train-tunnel overlays TRTUNN01-04 | overlay | no (snow art is placeholder) | no (new) | M |
| 4 | ISHORE*.TEM temperate ice-shore tiles | tile | no | no (new) | M |
| 5 | CLIFF41/42.TEM | tile | duplicates | no | S (nothing to restore) |
| 6 | TUNNEX01.TEM (TS version) | tile | superseded | no | S (nothing to restore) |
| 7 | BTIB01-03 big-blue Tiberium overlay images | overlay | yes | related to A10 | S |
| 8 | Red Alert leftovers: ore and gems, pillbox, missile silo, gap generator, ore mine | overlay/structure | no (RA palette) | no (new) | L |
| 9 | Unused animations (BURN, FIRE4, cloud rings and others, 17 items) | animation | yes | no (new), 3 in section 4 | S, M |
| 10 | Unused building active anims: CTDAM_A/B, GAFIRE_A, NAMISL_A, NAPULS_A | animation | yes | no (new) | S |
| 11 | FACTICON (Construction Yard cameo) | interface | yes | no (new) | S |
| 12 | Cut superweapon cameos | interface | yes | A11 | M |
| 13 | CELLSEL, HLIGHT, ARROW, EBTN, E_ENHN, SHIP | interface | yes | 2 in section 4 | S |
| 14 | TS-only SELECT.SHP and TITLE.PCX, WDT copy of TARGET1 | interface | superseded | no | S |
| 15 | A1 Dropship Loadout art | interface | yes | A1 | S |
| — | Dead types with no art of their own | rules | — | partly B6, B7, A2 | — |
| — | Dropped: MEMPFX, ELECTRO (used); NET_LOADGAME (misnamed, used) | — | — | — | — |

### The six section-4 sprites in CONQUER

cut_features.md section 4 lists six unresolved sprites by size. All six are identified, and all are extracted here:

| CRC | Size | Name (from the game's XCC database, per the index) | What the preview shows | Folder |
|---|---|---|---|---|
| `66CDABC2` | 34x34, 80 frames | FLAMTHRO.SHP | A flamethrower burst in 4 directions x 20 frames: it grows, holds, then breaks up. Orange and yellow in ANIM.PAL | FLAMTHRO |
| `686584AC` | 48x48, 16 frames | CELLSEL.SHP | One isometric cell outline per frame, in 16 colours (white, magenta, cyan, greens, yellow, reds, blues, black, greys). A cell-selection or placement marker | CELLSEL |
| `EFF4910C` | 26x23, 20 frames | LREDSMK1.SHP | A red puff that turns into a grey smoke cloud and disperses | REDSMOKE |
| `55CF6286` | 27x16, 32 frames | PATRIOT.SHP | A white missile with an orange exhaust in 32 facings (a projectile body) | PATRIOT |
| `5E6EFE0E` | 40x39, 1 frame | HLIGHT.SHP | An inverted triangle of horizontal colour bands, like a palette or highlight test chart | HLIGHT |
| `9178E381` | 14x14, 20 frames | SREDSMK1.SHP | The small version of LREDSMK1 | REDSMOKE |

None of these names appears in any INI, map or engine source. The seventh section-4 sprite, `F4F38B70` (61x61, 584 frames, ECACHE01), is an infantry sprite and belongs to the infantry lane.

---

## 1. GTCOMM: GDI communications centre build-up (new)

- **What.** The build-up of a GDI structure that was never finished. It shows a tall lattice tower with antennas over a stepped base and two round landing pads. A large satellite dish swings into place, and the final frames (18-19) add the GDI paint and red-ringed pads. It is a different building from the shipped GDI Radar (GTRADR, compare renders in the folder). The name, and the commented `GACOMM_A..D`, `GACOMM_AD` animation entries, point to a "communications centre". Tiberian Dawn's equivalent of the radar was the "Communications Center". The connection is a naming inference and is **unconfirmed**.
- **Files:** `GTCOMMMK.SHP`, EXPAND01.MIX/ISOTEMP.MIX, 88,608 bytes, 144x144, 40 frames (20 image frames and 20 shadows). An identical copy in TIBSUN.MIX/ISOTEMP.MIX is shadowed.
- **Parts that exist:**
  - build-up, temperate only.
- **Parts that are missing:**
  - main image (no GTCOMM or GACOMM SHP);
  - damaged frames;
  - active anims (only commented list entries remain);
  - snow variant;
  - cameo;
  - rules and art sections.
- **Evidence.**
  - RULES.INI `[Animations]` lines 1137-1141 have `;108=GACOMM_A` … `;112=GACOMM_AD`, commented out.
  - No INI, map, original engine or modern engine names GTCOMM or GACOMM otherwise.
- **Source.** Westwood TS data (EXPAND01/TIBSUN ISOTEMP).
- **Covered:** no.
- **Restore: L.** Only a build-up exists. One option is to use its last frame as a main image: the art is complete in frames 18-19, but there are no damaged frames. Snow art, a cameo and a role would all be needed. A cosmetic alternative is a GDI Radar build-up variant (S), but the final frame does not match GTRADR.

## 2. GADROP Dropship Bay: build-up and active anims (covered B2 / A11)

- **What.**
  - `GTDROP.SHP`: a large GDI pad complex with a hangar block, a landing pad with red and white chevrons and a crane. Frames 0-2 are healthy, damaged and destroyed; 3-5 are shadows.
  - `GTDROPMK.SHP`: its build-up, 17 image frames.
  - `GTDROP_A.SHP`: a small rotating sensor dish, 20 image frames (40 with shadows).
  - `GTDROP_B.SHP`: landing-pad lights blinking white and red around the pad, 40 image frames (80 in the file, the second half blank).
  - `GBAYICON.SHP`: the cameo.
- **Files** (EXPAND01.MIX):

  | File | Container | Size |
  |---|---|---|
  | GTDROP.SHP | TEMPERAT | 21,608 |
  | GTDROPMK.SHP | ISOTEMP | 93,168 |
  | GTDROP_A.SHP | TEMPERAT | 2,864 |
  | GTDROP_B.SHP | TEMPERAT | 11,848 |
  | GBAYICON.SHP | TIBSUN.MIX/CONQUER.MIX | 3,104 |

  TS copies of the first four are in TIBSUN, identical and shadowed.
- **Parts that exist:**
  - main image with damaged frames;
  - build-up;
  - two active anims;
  - cameo;
  - rules and art, both commented out.
- **Parts that are missing:**
  - snow variant;
  - damaged versions of the anims (`;[GADROP_BD]` reuses GADROP_B frames 20-39).
- **Evidence.**
  - RULES.INI 5470-5487 has `; Dropship bay (obsolete)` / `;[GADROP]` …, all commented out (Prerequisite DOME,GATECH, Strength 3000, TL9, Power -40, Cost 1000).
  - RULES.INI 3908 has `;Dock=GADROP` on the dropship.
  - ART.INI 4682-4710 has `;[GADROP_A]`, `;[GADROP_B]` and `;[GADROP_BD]`.
  - B2 says "no rules section"; in fact there is a complete one, commented out.
- **Modernization.**
  - `DROPSHIP.INI [GADROP]` restores the bay for Orbital Drop and draws GTDROP.SHP (changes_from_opents.md, "Orbital Drop").
  - It sets no `Buildup=` and no `ActiveAnim=`, so GTDROPMK, GTDROP_A and GTDROP_B are still never read.
  - The bay is placed at game start, so a build-up matters only if it is ever built.
- **Source.** Westwood TS data. TCRF notes that the graphics were recycled for the Upgrade Center (cited in cut_features.md B2).
- **Covered:** B2 (bay), A11 (GBAYICON). The build-up and anim files are newly extracted here.
- **Restore: S.** Add `ActiveAnim=GADROP_A` and `ActiveAnimTwo=GADROP_B` (with `[GADROP_A]`/`[GADROP_B]` art sections taken from the commented ones) to the Orbital Drop overlay. The art keys must name the temperate files the same way the bay already does.

## 3. TRACKTUNNEL: train-tunnel portal overlays (new)

- **What.**
  - Temperate `TRTUNN01-04.TEM`: concrete tunnel portals (a box mouth with a black opening, earth berm and rubble) for the rail line in four orientations, 240-288x192 px. Frame 0 is the image and frame 1 the shadow.
  - Snow `TRTUNN01-04.SNO`, 96x72: **placeholders**, a black blob with the word "TUNNEL".
- **Files:**

  | Files | Container | Sizes |
  |---|---|---|
  | TRTUNN01-04.TEM | EXPAND01.MIX/ISOTEMP.MIX | 10,784 / 11,544 / 12,632 / 13,248 |
  | TRTUNN01-04.SNO | TIBSUN.MIX/ISOSNOW.MIX | 840 / 1,056 / 960 / 1,064 |

- **Evidence.**
  - RULES.INI `[OverlayTypes] 58-61=TRACKTUNNEL01-04`, with sections `Name=Train Tracks, Image=TRTUNN0n, Land=Railroad` (lines 9780-9806).
  - ART.INI `[TRTUNN0n]` has `Theater=yes, DemandLoad=true` and `;TerrainPalette=yes` commented out.
  - None of the shipped maps places them. 96 of the 101 maps carry an OverlayPack (the other 5 carry none); all 96 were decoded again in verification and overlay ids 55-58 (the 0-based ids of TRACKTUNNEL01-04) never occur.
  - overlay.hh does declare `OVERLAY_TRAIN_TUNNEL_01..04` (lines 91-94), but no engine code uses those values. (An earlier version of this entry said the enum had no value for them; that was wrong.)
  - The track-tunnel *tiles* (`TrackTunnels`/`DirtTrackTunnels` sets) are used; only these overlay tops are not.
- **Source.** Westwood TS data.
- **Covered:** no.
- **Restore: M.** The temperate overlays are usable as they are (S: place them in maps or let the map editor offer them). Snow needs real art.

## 4. ISHORE*.TEM: ice-shore tiles in the temperate archive (new)

- **What.**
  - 48 ice-shore tiles (ice sheet edges meeting water), one 48x24 cell each.
  - Rendered in ISOTEM.PAL they look exactly like the used snow set ISHORE*.SNO does in ISOSNO.PAL. The pixel data are a different, temperate-palette conversion of the snow set.
  - Tiles 01 and 48 are blank, a flat water-colour diamond.
- **Files:** `ISHORE01-48.TEM`, EXPAND01.MIX/ISOTEMP.MIX, 1,224 bytes each (58,752 bytes). Identical copies in TIBSUN.MIX/ISOTEMP.MIX are shadowed.
- **Evidence.**
  - Only SNOW.INI `[TileSet0034] SetName=Ice shore, FileName=Ishore, TilesInSet=48` defines the set.
  - Neither TEMPERAT.INI (EXPAND01 or TIBSUN) has it, and no other ice set (ICE01-03) exists as .TEM.
  - The engine loads tiles only per theater INI set (isotype.cpp), so these are never read. No modern code names `ishore`.
- **Source.** Westwood TS data. The files suggest that ice on temperate maps was planned and dropped. That is an inference and is **unconfirmed**.
- **Covered:** no.
- **Restore: M.** A temperate tile set entry is easy, but the set is useless without temperate ICE01-03 sheets, which would have to be converted from snow.

## 5. CLIFF41.TEM, CLIFF42.TEM (new, nothing lost)

- **What.** Two temperate cliff tiles beyond the set's count.
- **Files:** EXPAND01.MIX/ISOTEMP.MIX, 1,226 bytes each.
- **Evidence.** TEMPERAT.INI `[TileSet0010] Cliff Set TilesInSet=40`. **Byte-identical** to CLIFF34.TEM and CLIFF34A.TEM (compare render in the folder).
- **Covered:** no.
- **Restore: S, not worth it.** They are spare copies, not missing art.

## 6. TUNNEX01.TEM, TS version (new, nothing lost)

- **What.** The temperate tunnel-exit tile (3x1 cells).
- **Files:** TIBSUN.MIX/ISOTEMP.MIX, 10,834 bytes.
- **Evidence.** It is shadowed by EXPAND01's ISOTEMP.MIX, whose TUNNEX01.TEM is read, and it differs from that copy in 14 bytes. The renders look identical.
- **Restore:** nothing to restore. Firestorm's version is a minor fix of it.

## 7. BTIB01-03: big blue Tiberium overlay images (related to A10)

- **What.** Small overlay sprites (48x24, 14 frames): a blob of crystal that grows in seven steps, followed by its shadows. In the theater palettes the crystal looks brown and its shadow cyan. The colours are likely meant for a remap, **unconfirmed**.
- **Files:**

  | Files | Container | Sizes |
  |---|---|---|
  | BTIB01-03.TEM | EXPAND01.MIX/TEMPERAT.MIX | 1,032 / 760 / 856 |
  | BTIB01-03.SNO | EXPAND01.MIX/SNOW.MIX | the same, byte-identical |

- **Evidence.**
  - RULES.INI `[BTIB01]` has `Tiberium=yes, CellAnim=BIGBLUE, Image=None`.
  - ART.INI has `;[BTIB01] ;Theater=yes` and the same for 02 and 03, commented out (line 2422).
  - The overlay types therefore draw the BIGBLUE cell anim instead, and these images are never loaded.
  - Verification note: the overlay *type* BTIB01 (id 27) is placed in 5 shipped maps; BTIB02-12 in none. The type is used, its BTIB0n image files are not (Image=None; overtype.cpp:529 falls back to the CellAnim image).
- **Covered:** related to A10 (Cruentus, BIGBLUE), whose own files are used. These images are not mentioned there.
- **Restore: S.** Uncomment the art and set `Image=BTIB0n`, if a static crystal stage is wanted instead of the animated BIGBLUE.

## 8. Red Alert leftovers in the theater archives (new)

All of these are Red Alert-sized art (24x24 px cells) stored as TS SHP. Their pixels are **Red Alert palette indices**, so every TS palette shows wrong colours, and the previews are only good for shape. The names come from the index's TD/RA type-name list and match the content. All are in EXPAND01.MIX TEMPERAT/SNOW, with byte-identical TEM/SNO pairs and shadowed identical copies in TIBSUN.MIX TEMPERAT/SNOW.

| Item / folder | Files (size) | What the preview shows |
|---|---|---|
| RA_ORE_GEMS | GOLD01-04.TEM/.SNO (4,616 / 4,608 / 5,104 / 4,776), GEM01-04.TEM/.SNO (1,240 / 1,184 / 1,032 / 1,072) | Ore patches in 12 growth stages; gem clusters in 3 stages (magenta in TS palettes) |
| RA_HBOX | HBOX.TEM/.SNO (1,752), HBOXMAKE.TEM/.SNO (4,408) | The camouflaged pillbox (healthy and damaged) and its 13-frame build-up |
| RA_MSLO | MSLO.TEM/.SNO (15,136), MSLOMAKE.TEM/.SNO (10,336) | The missile silo, 2x1 cells, 16 image frames (healthy then damaged; the colours are too garbled to read the door states), and its build-up |
| RA_GAP | GAP.SHP (53,712, EXPAND01 SNOW), GAPMAKE.SHP (9,024, TIBSUN ISOSNOW) | The gap generator: a dish on a coiled tower rotating through 32 frames, healthy and damaged (64 image frames, 64 empty) |
| RA_MINE | MINE.TEM/.SNO (632) | The ore mine, 1 frame and its shadow |

- **Evidence.**
  - No final INI, map or engine reference names any of them.
  - The `[OverlayTypes]` slots that overlay.hh still calls `OVERLAY_GOLD1..GEMS4` are filled with `DUMMY..DUMMY12`, and no code uses those enum values.
  - `[TerrainTypes]` keeps `;1=MINE` commented out.
- **Source.** Red Alert art carried in the TS theater archives as placeholders.
- **Covered:** no. cut_features.md B4 covers only the TD/RA *voxels*.
- **Restore: L.** They would need new palettes, a scale change to TS's 48x24 cells and gameplay roles. They have archival value only.

## 9. Unused animations and effects (new unless noted)

Each is listed in `[Animations]`, and most have an art section. Nothing starts any of them: no weapon, warhead, `AnimList`, rules key, `Next=` chain from a used anim, map trigger, team script or engine literal. Where the modern engine names one, it is a lighting table, which does not spawn anims. All are in TIBSUN.MIX/CONQUER.MIX unless stated, and were previewed in ANIM.PAL.

| Folder | Files (bytes) | What the preview shows | Notes |
|---|---|---|---|
| BURN_SML | BURN-S (4,280), BURN-M (7,960), BURN-L (12,352) | Small, medium and large ground fires: they flare up, burn for about 50 frames and die out | `[BURN-L] Next=BURN-M`, `[BURN-M] Next=BURN-S`; the chain is never started |
| FIRE4 | FIRE4 (504) | A tiny 7x7 flame, 15 frames | OnFire uses FIRE1-3 |
| CLDRNG | CLDRNGL1 (22,856), CLDRNGL2 (10,368), CLDRNGMD (10,408), CLDRNGSM (5,464) | Expanding white cloud rings (shockwave dust rings) in four sizes, fading out | |
| DIRTEXPL | DIRTEXPL (5,192) | A small dirt-spray explosion, 15 frames | |
| HEALONE | HEALONE (14,240) | A red cross in a white circle that grows, spins edge-on twice and shrinks (a heal marker) | |
| INFDIE | INFDIE (3,648) | A soldier blown backwards who falls into a puddle (blue in ANIM.PAL, so the colours are likely meant for another palette) | |
| METLTRAL | METLTRAL (1,440) | A small orange fireball, 8 frames (a metal-debris trail puff) | MetallicDebris uses DBRIS* |
| MLTIMISL | MLTIMISL (7,664) | A red multi-barrel missile launcher seen from above, rotating through 23 frames with muzzle flashes | |
| SMOKLAND | SMOKLAND (58,112) | A burning smoke plume growing from one corner of the cell, 92 frames | |
| STEAMPUF | STEAMPUF (400) | A tiny 9x9 steam puff, 4 frames | art `Flat, Translucent` |
| TREESPRD | TREESPRD (5,592) | 144x122, 8 frames, nearly invisible faint grey speckles in every palette tried | What it shows is **unconfirmed**. It may be a translucent tree-shadow or fire-spread mask |
| TWINKLE | TWINKLE1-3 (280 / 216 / 216) | 8x8 star twinkles, 5-6 frames | |
| WAKE1 | WAKE1.SHP from TIBSUN.MIX/TEM.MIX (2,072); `SNO.MIX__WAKE1.SHP` from TIBSUN.MIX/SNO.MIX (2,072, different bytes) | An oval water ring expanding and fading, 5 frames and 5 shadows | `[AudioVisual] Wake=WAKE2` |
| PATRIOT | PATRIOT (4,192) | See the section 4 table | Covered: section 4 |
| REDSMOKE | LREDSMK1 (7,592), SREDSMK1 (2,880) | See the section 4 table | Covered: section 4 |
| FLAMTHRO | FLAMTHRO (28,280) | See the section 4 table | Covered: section 4 |
| FLAK | FLAK (592) | A small orange-red flak burst breaking into fragments, 7 frames | TD/RA name |
| W_PIFF | W_PIFF (192) | A 6x5 bullet-impact puff | TD/RA name |
| 50CAL | 50CAL (40) | One nearly empty 24x24 frame | The name is a brute-force match, low confidence, **unconfirmed** |
| AB147FD5 | `TIBSUN.MIX__CONQUER.MIX__AB147FD5.shp` (824) | 23x22, 5 frames, scattered green specks and short vertical streaks (a sparkle or tiberium glint?) | Name unresolved; identification **unknown** |

- **Restore: S** for all (an `AnimList`, `Next=`, `Explosion=` or `ActiveAnim` key). For PATRIOT and FLAMTHRO, M: they need a projectile or weapon to use them.

## 10. Unused building active animations (new)

| Folder | Files (container, bytes) | What the preview shows | Evidence |
|---|---|---|---|
| CTDAM_ANIMS | CTDAM_A.SHP (EXPAND01 ISOTEMP, 4,464; 240x168, 20+20 frames), CTDAM_B.SHP (19,104; 16+16) | A: a few blinking light dots near the top of the dam. B: garbled in UNITTEM and TEMPERAT (white outlines and magenta specks near the spillway, probably water spray, but **unconfirmed**) | ART.INI `[CTDAM]`: `;ActiveAnim=CTDAM_A WST 7/16/99 commented out to minimize bad palette problem`, `;ActiveAnimTwo=CTDAM_B` (lines 1042-1045). The garbled colours in the previews match that "bad palette" note |
| GAFIRE_A | GTFIRE_A.SHP (EXPAND01 TEMPERAT, 35,304), GAFIRE_A.SHP (EXPAND01 SNOW, 35,304) | The whole Firestorm Generator with its ring lighting up in sequence, 20 frames | Art `[GAFIRE]` uses `ActiveAnim=GAFIRE_C`, `ActiveAnimTwo=GAFIRE_B`; `[Animations] 152=GAFIRE_A` has no art section |
| NAMISL_A | NTMISL_A.SHP (EXPAND01 TEMPERAT, 31,632), NAMISL_A.SHP (EXPAND01 SNOW, 30,208) | The Nod Missile Silo doors opening and a missile rising, then closing, in two 11-frame sequences | Art `[NAMISL]` uses `ActiveAnim=NAMISL_B`; NAMISL_A is never started |
| NAPULS_A | NTPULS_A.SHP (EXPAND01 TEMPERAT, 41,384), NAPULS_A.SHP (EXPAND01 SNOW, 41,384) | The EMP cannon turret on its red base rotating through a full circle, 61 frames | Art `[NAPULS]` has no ActiveAnim; its turret is `TurretAnim=PULSCAN` |

- **Parts.** Both theaters exist for GAFIRE_A, NAMISL_A and NAPULS_A. CTDAM is temperate only.
- **Restore: S.** These are art keys only. CTDAM needs its palette problem checked first.

## 11. FACTICON: Construction Yard cameo (new)

- **Already noted in the project (not as a restore item):** `modernization/docs/_triage/cameo-upgrade-path.md` lists FACTICON among unused cameos. It is absent from cut_features.md and changes_from_opents.md.
- **What.** A 64x48 cameo of a grey hangar with a curved, vented roof and a striped ramp. It matches the GDI Construction Yard art (GTCNST, compare render). "FACT" is the Tiberian Dawn / Red Alert name of the Construction Yard.
- **Files:** `FACTICON.SHP`, TIBSUN.MIX/CONQUER.MIX, 3,104 bytes.
- **Evidence.** It is named nowhere. `[GACNST]` has no `Cameo=` key; construction yards come from MCVs and are never built from the sidebar.
- **Covered:** no. It is not in A11's list.
- **Restore: S.** Add `Cameo=FACTICON` (for example for spy-intel or observer panels that show the yard).

## 12. Cut superweapon cameos (covered A11)

- **Files:** `METRICON`, `BATRICON`, `MUTCICON`, `SEEKICON`, TIBSUN.MIX/CONQUER.MIX, 3,104 bytes each. `GBAYICON` is filed under item 2.
- **What.** METRICON shows red meteors over a green grid; the others are as A11 describes.
- **Restore: M.** Each needs a superweapon type (B8).

## 13. Small interface sprites (new, except section 4)

All of these are in TIBSUN.MIX/CONQUER.MIX and were previewed in PALETTE.PAL. None is named by any INI, map or engine code (the engine's "arrow" matches are comments and keyboard names).

| Folder | File (bytes) | What the preview shows |
|---|---|---|
| CELLSEL | CELLSEL.SHP (4,720) | Section 4 (see the table above) |
| HLIGHT | HLIGHT.SHP (1,176) | Section 4 (see the table above) |
| ARROW | ARROW.SHP (376) | A red left-pointing arrow, 25x18 |
| EBTN | EBTN-UP.SHP, EBTN-DN.SHP (272 each) | 8x8 green up and down arrow buttons, 3 states (normal, pressed, lit) |
| E_ENHN | E_ENHN.SHP (744) | One dark teal 48x23 isometric diamond: a cell-sized highlight or panel |
| SHIP | SHIP.SHP (2,320) | A placeholder line drawing: a rocket or ship outline marked "GDI" in red, with a door and stairs. Purpose **unknown** |

- **Restore: S** each, where a use is found. None has an obvious one.

## 14. Superseded originals (new, little lost)

| Folder | File | Finding |
|---|---|---|
| SELECT_TS | SELECT.SHP (TIBSUN.MIX/CONQUER.MIX, 2,000; 8 frames) | The TS selection brackets. Shadowed by the FS ECACHE01 copy (16 frames), whose first 8 frames are identical. Nothing unique is lost |
| TITLE_TS | TITLE.PCX (TIBSUN.MIX/LOCAL.MIX, 778,386; 640x400) | The TS title screen: the C&C Tiberian Sun logo over the green radar dial with the GDI and Nod emblems. It is shadowed by EXPAND01's TITLE.PCX, which adds the "Firestorm" banner and a green grid border. A restore would be a menu option (S) |
| E83FCE15 | `WDT.MIX__E83FCE15.shp` (WDT.MIX, 104,072; 174x166, 16 frames) | Identified: **byte-identical to TARGET1.SHP** (SIDENC01/02, the map-selection zooming target: rings that spin and shrink to a cross-hair). The WDT selection code reads `<side>ZoomingTarget` (wdtsel.cpp:321), but WDTMAP.INI sets only the throbbing target, so this copy is never read. Restore S: set `GDIZoomingTarget`/`NODZoomingTarget` in WDTMAP.INI |

## 15. A1 Dropship Loadout art (covered A1)

- **What.**
  - LOADOUT.SHP: the 320x26 title strip, 6 frames.
  - PILOTLIT.SHP: pilot lights.
  - DROPUP.SHP and DROPDOWN.SHP: arrow buttons.
  - DROPSHIP.PAL: the palette.
  - DROP0001-3.SHP: 640x400 bay backdrops for one to three ships.
  - DGREEN1-4.SHP: 116x78 bay doors, each with a green light bar that narrows over 5 frames.
  - XXICON.SHP: the "no cameo" placeholder.
- **Files:**

  | Files | Container | Sizes |
  |---|---|---|
  | LOADOUT, PILOTLIT, DROPUP, DROPDOWN, DROPSHIP.PAL | TIBSUN.MIX/CACHE.MIX | 50,072 / 8,240 / 2,168 / 2,168 / 768 |
  | DROP0001-3 | TIBSUN.MIX/LOCAL.MIX | 256,032 each |
  | DGREEN1-4 | TIBSUN.MIX/LOCAL.MIX | 45,368 each |
  | XXICON | TIBSUN.MIX/CONQUER.MIX | 3,104 |

- **Evidence.**
  - dropship.cpp loads them, but `Dropship_Screen` runs only when `[Basic] StartingDropships>0`, and no shipped map sets it (A1).
  - The modernization's Orbital Drop bay HUD draws DROP0001-3 as a fallback picture (hud.cpp:5266). XXICON is also the engine's default cameo (techtype.cpp:942).
- **Restore:** as A1 says (S to M).

---

## Dead types with no abandoned art

These types are dead, but either no files exist for them or another path loads their files. Nothing was extracted for them.

| Types | List | Why there is nothing to extract |
|---|---|---|
| BOXES01-09, ICE04, ICE05 | TerrainTypes | No image files exist. mapgen.cpp picks terrain only by `FONA%02d`/`TREE%02d` names, so the generator never places them |
| DUMMY, DUMMY2-15, V16, V17, V18 | OverlayTypes | Placeholders in the slots of overlay.hh's TD/RA `GOLD1..GEMS4` and `V12..V18`. No files. No code uses `OVERLAY_V16..V18` |
| GATICK_A, PULSE, OBL1_CD, OBL2_CD, CTDAM_AD, CTDAM_BD, NAMISL_AD, NAPOST_AD, TWLT070T, TWLT100I | Animations | No files of those names |
| S_BANG16/24, S_BRNL20/30/40, S_TUMU22/30/42 | Animations | Their files are used by other types |
| SAM-N … SAM-S, FPLS | orphan art sections | No files |
| 4TNKTURRET, CRYSTAL01/02, SONICTURRET | VoxelAnims | Their files are used by units |
| GASCLOUD2, GASCLOUDD2, GASCLOUDM2, WEAKGASCLOUDM2 | Particles | Rules only |
| GAGREEN (B7), GAPLUG1 (A2, restored), GASAND (restored as sandbags), INORANLAMP, NEGRED, PURPLAMP, YELWLAMP (B6) | BuildingTypes | Their images (GALITE, GAPLUG_D, GASAND) are used elsewhere |

## Used after all (dropped candidates) and corrections to the index

- **MEMPFX.SHP is used.**
  - FIRESTRM.INI `[MobileEMPulse] AnimList=MEMPFX`.
  - The Mobile EMP's discharge (unit.cpp:6550, `Find_Or_Make("MobileEMPulseWeapon")`) detonates through `BulletClass::Detonate`, and `Combat_Anim` returns an `AnimList` entry for `IsEMEffect` warheads (combat.cpp:647).
  - The index did not follow a weapon named by an engine literal to its warhead's AnimList.
- **ELECTRO.SHP is used.**
  - infantry.cpp:472 creates `AnimTypes[ANIM_ELECT_DIE]` for infantry killed with `InfDeath=5`, which IonWH, IonCannonWH, PlasmaWH, Super and FS Stinger all have.
  - `ANIM_ELECT_DIE` is enum value 1, and heap entry 1 is the second `[Animations]` entry, `3=ELECTRO`. The list's comment says "There are internal tables that rely on this exact order."
  - Likewise `ANIM_NAPALM3` (cell.cpp:3810, napalm crate) is heap entry 0, `1=TWLT100`, which is used anyway.
  - The index README's statement that "the code does not use that enum" is therefore wrong for these two entries.
- **NET_LOADGAME.SHP (SIDENC01) is misnamed.** The name is a CRC collision taken from a packet-name string. Its recorded alternative, `RG09D2.SHP`, is named by MAPSEL.INI `[GDI24] Overlays=RG09D2.SHP,RN09D2.SHP`, so the file is used.

## Verification pass (2026-11-19)

Every claim above was re-checked independently.

- **Files.** 164 raw files exist (the summary said 162), none empty, sizes equal the log, headers match: TS SHP for sprites, isometric TMP for tiles (ISHORE, CLIFF, TUNNEX01), PCX for TITLE, 768-byte PAL.
- **References.** All 147 text entries of every game archive were searched for every item name as a whole token. Only commented lines, `[Animations]` list entries, the item's own art section and the `BURN-L>M>S` Next chain match. Also checked: 38 map PLAY_ANIM trigger actions (anim ids 217, 41, 38, 252, 222, 230 are GAPLUG_F, FIRE2, PIFF, DEATH_F, DIG, DBRIS2SM), team scripts (none use the play-anim mission), and the engine's `ANIM_` enum (only ANIM_NAPALM3 and ANIM_ELECT_DIE are used in code, matching the ELECTRO finding). No new item had to move to "Used after all".
- **Novelty.** None of the new items is in cut_features.md or changes_from_opents.md. FACTICON appears in a triage note only (see item 11).
- **Previews.** About 55 of 146 sheets were opened: GTCOMM, TRTUNN, ISHORE, CTDAM, GAFIRE_A, NAMISL_A, NAPULS_A, all GADROP parts, the RA items, anims, UI sprites and A1 art. All showed what the entries describe. No sheet was blank or mis-paletted beyond the known cases (RA art, CTDAM, INFDIE, BTIB, TREESPRD).
- **Byte identity** (index sha1): CLIFF41=CLIFF34, CLIFF42=CLIFF34A, E83FCE15=TARGET1.SHP (SIDENC01), GTCOMMMK copies identical. mapsel.cpp:297 reads TARGET1.SHP by literal name, so the image is used and only the WDT copy is not.

## Limits

- **Red Alert leftovers.** They are shown in TS palettes only; no Red Alert palette is installed and none was downloaded.
- **Palette choices.** Palettes for anims and interface sprites were chosen by use: ANIM.PAL for effects, PALETTE.PAL for UI, UNITTEM/UNITSNO for building parts, ISOTEM/ISOSNO for tiles, TEMPERAT/SNOW for overlays. Where colours look wrong (INFDIE, CTDAM, BTIB), the intended palette is **unconfirmed**.
- **Web research.** None was used. Every identification above comes from the shipped data, the engine source and the previews.
- **Engine scope.** Usage was judged from the original reconstructed source. Engine code that builds a name in a way that was not modelled could still reach a file. The MEMPFX and ELECTRO cases show that this happens.

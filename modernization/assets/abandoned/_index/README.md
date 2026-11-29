# Abandoned-asset index

This folder indexes every file in every Tiberian Sun / Firestorm MIX archive in `C:\Westwood\SUN`, nested archives included. For each file it records whether the finished game can reach it, and it lists the files and rules types that it cannot reach. The later extraction and preview lanes work from this index. Built 2026-11-19 by `modernization/tools/mix/build_abandoned_index.py`. Every game file was opened read only.

## Files

| File | Content |
|---|---|
| `mix_index.json` | One record per archive entry: `container`, `top_file`, absolute `offset`, `id` (CRC), `name` or null, `name_methods`, `name_confidence`, `size`, `type`, `info`, `sha1`, the override fields, `used`, `used_reasons` (up to 8) or `unused_reason`, `class` and `covered`. |
| `candidates.json` | Unused files and dead rules/art types, grouped by class, with coverage by `cut_features.md` / `changes_from_opents.md`. It also has `listed_types_used_only_as_art_keys` and `covered_items_files`, which lists every record (used or not) that matches a cut_features.md item, for extracting covered items. |
| `names.json` | Every candidate name that matched an id, and the methods that found it. |
| `type_reachability.json` | Each Infantry/Vehicle/Aircraft/Building type: reachable or not, with reasons and the mentions that do not spawn it. |
| `stats.json` | The counts below, plus the INI sources, brute-force statistics, engine enum mapping and the list of name files read from disk. |

### Record types and `info`

`type` comes from the file content, not from the name.

| Type | Detection | `info` |
|---|---|---|
| VXL | `Voxel Animation` header | `sections` |
| HVA | Frame and section counts match the file size; a 24-byte header-only HVA is also accepted | `frames`, `sections` |
| SHP | TS SHP header and frame table checked against the bounds | `width`, `height`, `frames`, `nonempty_frames` |
| AUD | Westwood AUD header (rate, sizes, codec 1 or 99) | `rate`, `channels`, `bits`, `codec`, `seconds` |
| TMP | Isometric tile header (48x24 blocks) | `blocks_x`, `blocks_y` |
| PAL | 768 bytes, every value below 64 | |
| PCX | ZSoft header | `width`, `height`, `bpp` |
| VQA | `FORM`/`WVQA`/`VQHD` | `frames`, `width`, `height`, `fps`, `seconds` |
| FNT | Westwood bitmap font (u16 length = size) | |
| WAV | RIFF/WAVE | `channels`, `rate`, `bits`, `seconds` |
| INI, MAP, TEXT | Printable text; MAP if it has `[Basic]`, `[Map]`, `[Preview]` or `[IsoMapPack5]` | |
| LMD | XCC local mix database | |
| MIX | A nested archive that parses | |
| other | None of the above (2 records) | |

Theater files named `.TEM`/`.SNO` can be SHP (overlays, anims) or TMP (tiles). The type field tells them apart.

## Counts

| | Count |
|---|---|
| Archives (top level and nested) | 44 |
| Records (archive entries) | 7,016 |
| Distinct ids | 5,186 |
| Records with a resolved name | 7,012 (5,182 ids) |
| Unresolved | 4 records (4 ids) |
| Used | 4,845 (4,823 excluding the MIX containers) |
| Unused | 2,171 |
| Records shadowed by an earlier archive (`overridden_by` set) | 1,663, of which 19 differ from the copy the game reads |

Of the 2,171 unused records, 1,644 are byte-identical copies shadowed by another archive, and 4 are MIX containers. `candidates.json` leaves both groups out and keeps the rest:

| Class | Candidate files | Covered | Dead types / sections | Covered |
|---|---|---|---|---|
| Vehicles and aircraft | 64 | 50 | 2 | 1 |
| Infantry and creatures | 1 | 1 | 1 | 1 |
| Structures, terrain objects, overlays | 98 | 2 | 39 | 5 |
| Animations, effects, interface art | 55 | 11 | 108 | 0 |
| Audio | 292 | 263 | 0 | 0 |
| Video, text, other | 16 | 1 | 0 | 0 |

The 108 animation entries count each dead type twice when it has both a `[Animations]` entry and an orphan art section (for example `BURN-S`). Audio is mostly the 261 speech files that only the engine speech table names (cut_features.md A9). There are also 5 WDT voice-overs, 24 sound effects and 2 shadowed copies.

Resolved names by first method: tile sets 2,688; ts-client and FinalSun INI name lists 3,612; engine string literals 226; engine sprintf patterns 175; XCC local mix databases 155; INI tokens 118; Tiberian Dawn / Red Alert type names 24; MIX container names 6; names quoted in the docs 4; modern-engine literals 3; brute force 1.

## Method

1. **Archives.** `abandoned_lib.walk_archives` walks every top-level MIX and every nested archive to depth 3. It parses plain, checksummed and Blowfish-encrypted headers. The Blowfish header uses ECB with no word swap, per the tooling note in `cut_features.md` section 0. A nested archive is accepted only if its entries fit its body and do not overlap.
2. **Types.** `abandoned_lib.sniff` classifies each entry from its bytes (table above).
3. **Names.** Candidate names are hashed with the TS MIX id function and kept only when the id exists and the extension fits the content type. The sources and their `name_methods` labels are:
   - `ini_token`: every identifier in every text entry in the archives, with the art suffixes `TUR`, `BARL`, `ICON`, `UICO`, `MK`, `MAKE`, `W`, `DM`, `BIB`, `UP`, `WAKE`, `TURRET`, `2`, `_A`..`_G`, `A`..`F` and `1`/`3`/`4`/`5`, and with the second letter switched to each theater letter (G/T/A/N/U/D).
   - `engine_literal` / `engine_pattern`: string literals in the original reconstructed engine (OpenTS-src commit `dbfbfbfa`, exported to `%TEMP%\abandoned_scan`). sprintf patterns are expanded with same-file literals, numbers 0-99 and letters A-Z.
   - Explicit run-time names:
     - Tile sets: `FileName` + `%02d` + optional letter + `.TEM`/`.SNO`/`.MMT`/`.MMS` for every `[TileSetNNNN]` (isotype.cpp).
     - `SLOP01Z`..`SLOP04Z` (isotype.cpp:744 patches the digit).
     - World Domination Tour art from `WDTMAP.INI` (`RegionPrefix` + `gr`/`nr` + `%02d.shp`, `GDI`/`NOD` + `RegionName` + `.vqa`/`.pal`/`.pcx`, `%sBack.PCX`).
     - WDT voices `00-W%03d.V00` / `01-W%03d.V01` (wdtvoice.cpp:167).
   - `disk_namelist`: every token in the ts-client INIs and the FinalSun INIs in `C:\Westwood\SUN\Extras\FinalSun` and `C:\Westwood\ts-client\Map Editor` (list in `stats.json`).
   - `xcc_local_mix_database`: the XCC name databases inside the game archives, the ts-client MIX files and FinalSun's MIX files.
   - `td_ra_typename`: about 370 Tiberian Dawn / Red Alert unit, structure, infantry, overlay and animation names, bare and with the suffixes above and the `G`/`N`/`C` + `A`/`T` prefixes.
   - `quoted_in_docs(web_sources)`: every name quoted in `cut_features.md` and `changes_from_opents.md`. These carry the web identifications cited there: TCRF, PPM, CNCNZ.
   - Brute force: speech `NN-LNNN.AUD`, cameos of 1-4 characters + `ICON.SHP`, and names of 1-5 characters (SHP, PAL) or 1-4 characters (VXL, HVA, AUD, TEM, SNO, PCX). It only targets ids still unresolved.

   Where several names fit, the order of preference is container name, then engine literal, then engine pattern, then tile set, then INI token, and so on (`METHOD_RANK`). The others are kept as `name_alternatives`.
4. **Mount order and overrides.** The model follows the engine's `init.cpp`. PATCH, EXPAND01, ECACHE01, TIBSUN, CACHE and LOCAL are mounted first, then CONQUER, MAPS*, MULTI, SOUNDS01, SOUNDS, SCORES and MOVIES*. Side, speech and theater archives are mounted per scenario. A lookup takes the first registered holder, so `overridden_by` names that holder. A nested archive is opened by name, so the whole archive is shadowed when an earlier parent holds an archive of the same name: TIBSUN's ISOTEMP, SNOW and TEMPERAT lose to EXPAND01's. A loose `GMENU.MIX` in the install root wins over EXPAND01's copy. `override_identical` compares SHA-1.
5. **Usage.** A record is used only if its own copy is the one the game reads and at least one reason below can occur in play.
   - **Rules model:**
     - RULES.INI (patch.mix) + FIRESTRM.INI as the engine layers them: type lists are a union and a FIRESTRM key overrides the RULES key. ART.INI + ARTFS.INI are layered the same way.
     - SOUND01.INI instead of SOUND.INI, because Firestorm is installed.
     - THEME.INI + THEME01.INI, and AI.INI + AIFS.INI.
   - **Reachable Infantry/Vehicle/Aircraft/Building types:**
     - buildable (TechLevel 0-10 with a GDI or Nod owner);
     - `CrateGoodie=yes`;
     - placed in any of the 101 shipped maps and missions;
     - redefined buildable by a map;
     - in a map team or base list;
     - named by a global rules key;
     - reached through `DeploysInto`/`UndeploysInto`/`FreeUnit`.

     AI task forces count only for types already reachable.
   - **Closure.** From those types and the engine-read sections, every rules, art and sound value is followed:
     - `Image`, voxel `TUR`/`BARL`/`W` parts with their HVA files, theater-letter variants;
     - weapons, warheads, projectiles, animation chains, particles, sound lists and voices.

     The registration lists (`[Animations]`, `[OverlayTypes]`, `[SoundList]` ...) are **not** followed. Being listed creates the type object but never puts it in play.
   - **Extra roots:**
     - String literals in the original engine. Code inside `#if 0` is ignored.
     - Engine enums that index a list by position, where the enum length matches the list. `overlay.hh` matches `[OverlayTypes]`: 85 of 180 entries are used directly or through `>= A ... <= B` range tests. The anim, voxel-anim and sound enums are never used by the code, so they add nothing.
     - Trigger actions in every map:
       - Play Speech, Movie, Music, Sound and Anim by index;
       - Meteor Impact (VoxelAnims index);
       - Particle Anim (ParticleSystems index).
     - Map `[Basic]` movies and themes. Map overlay packs are decoded (LCW) to count the overlay types placed.
     - Tile-set animations named in TEMPERAT.INI and SNOW.INI.
     - Map sections that redefine a reachable type.
     - The engine speech table (vox.cpp), but only for entries that code, a trigger or an INI plays. The `Random_Pick` ranges count.
     - Themes marked `Normal=yes` or named by a map or trigger.
   - **Data INIs the engine opens by name**, followed as a fixpoint: NEWMENU, MAPSEL, MAPSEL01, MISSION, MISSIONS.PKT, MULTI01.PKT, WDTMAP, WDTCHOICE, TUTORIAL and others. A map-selection movie (`MapVQ=`) also uses the PCX of the same name, because MSVQAnim loads it (msanim.cpp:624).
6. **Candidates and coverage.**
   - Unused files are grouped by the kind of type that owns their base name, then by content (voxels go to vehicles; 150+ frame SHPs of 30-90 px go to infantry).
   - Dead rules types are listed with the files they name, and `files_used_elsewhere` shows which of those files another path still loads.
   - The candidates also include unlisted rules sections with `Strength`, listed types that no live value names, and art sections nothing reaches.
   - `covered` carries the cut_features.md item id (A1-A11, B1-B14, `section 4`) or the changes_from_opents.md chapter / item ("Structures and units", "Added content and credits"). It is matched by name, by base name without the suffixes, and by the CRC ids quoted in section 4.

## What this run found against the earlier audit

- Six of the seven "unidentified SHPs" in cut_features.md section 4 now have names, from the game's own XCC databases:
  - `66CDABC2` = FLAMTHRO.SHP
  - `686584AC` = CELLSEL.SHP
  - `EFF4910C` = LREDSMK1.SHP
  - `55CF6286` = PATRIOT.SHP
  - `5E6EFE0E` = HLIGHT.SHP
  - `9178E381` = SREDSMK1.SHP

  `F4F38B70` (61x61, 584 frames, ECACHE01) is still unnamed.
- The 24-byte `98DDE925` in LOCAL is `PROBE.HVA` (header only, exporter path `C:\3DSMAX\MESHE`), as B3 describes.
- New uncovered candidates with direct evidence:
  - `CTDAM_A`/`CTDAM_B` (dam animations). ART.INI keeps `;ActiveAnim=CTDAM_A  WST 7/16/99 commented out to minimize bad palette problem`.
  - `BTIB01`-`03` theater images. Their overlays use `Image=None` + `CellAnim=BIGBLUE`.
  - `ISHORE01`-`48.TEM`. Ice-shore tiles exist in the temperate archive, but only SNOW.INI has the set.
  - `GTCOMMMK.SHP`. Its `GACOMM_*` entries are commented out in RULES.INI.
  - `GTDROP_A`/`_B` (the B2 drop bay's active anims).
  - Voxels `AXLE`, `MISL`, `MISLORCA`, `MISLSAM`, `MTRT`, `TRUK`, `TRUCK2`.
  - TD/RA leftovers in the theater archives: `GOLD01-04`, `GEM01-04`, `HBOX`, `MSLO`, `GAP`, `MINE`.
  - Unused sounds such as `FACBLD1`, `WRONG1` and `EXPNEW02/04/08/16-19`.

## Limits

- **Engine model.** Usage is judged from the original reconstructed source (`dbfbfbfa`) and the shipped data. The modernized engine's extra literals only add names; `named_by_modern_engine` flags them, but they do not make a file used. Engine code that builds a name in a way not modelled above is missed. The `SLOP0nZ` digit patching was such a case until it was added. Treat every "unused" claim as **unconfirmed until a lane checks it** against the source.
- **Bare engine literals.** A literal such as `"TYPE"` or `"ARMOR"` that matches an existing file counts as a use, and is marked "extension added at run time; unconfirmed". This over-counts use slightly.
- **Anim enum.** The anim enum (`anim.hh`, 320 entries) does not match the 315-entry `[Animations]` list, so positional anim indexing is not modelled. The code does not use that enum, so nothing should be missed.
- **Random map generator.** It is modelled only through its string literals. Terrain and overlay types it picks by list position are not modelled, and each such candidate says so in its evidence. The terrain candidates `BOXES01-09` and `ICE04-05` and the dummy overlays need a check against `mapgen.cpp`.
- **AI.** Task forces count only for types that are already reachable. A type the AI could only build through a script that bypasses TechLevel would be missed.
- **Mount order.** It follows the modernized `init.cpp`, which mounts every `MOVIES*.MIX` found, and assumes Firestorm is installed. With the original per-CD mounting, MOVIES02's INTRO.VQA (the one differing override) could be the copy read.
- **Name confidence.**
  - `50CAL.SHP` is the only brute-force name. About 81 million guesses were tried against 4 ids, so 0.08 false matches were expected. It is marked `low` and unconfirmed.
  - Names marked `high` come from a shipped file, the engine or an XCC database, and are very unlikely to be CRC collisions.
  - Tiberian Dawn / Red Alert names that matched only with a generated suffix are marked `medium`. None remain in this run.
- **Unresolved.**
  - `F4F38B70`: ECACHE01, SHP 61x61, 584 frames.
  - `AB147FD5`: CONQUER, SHP 23x22, 5 frames.
  - `E83FCE15`: WDT, SHP 174x166, 16 frames.
  - `B09D6AE4`: CONQUER, 32 bytes of unknown data.
- **Web research.** TCRF returned a bot-check page on 2026-11-19 instead of its content (https://tcrf.net/Command_%26_Conquer:_Tiberian_Sun), and the PPM thread (https://ppmforums.com/post-220587/command-and-conquer-deletedcut-assets/) gave no file names. The only web-sourced names are therefore the ones cut_features.md already quotes with its citations.
- **Class.** It is a heuristic from the owning type and the content; a few interface SHPs may land under animations.

## Rerun

```
cd C:\Westwood\SUN\modernization\tools\mix
py -I build_abandoned_index.py            # about 90 s; add --no-brute to skip brute force (about 40 s)
```

It needs `pycryptodome` (Blowfish) and `git` (to export OpenTS-src commit `dbfbfbfa` once into `%TEMP%\abandoned_scan`, or `ABANDONED_SCRATCH`). It reads `modernization/docs/cut_features.md` and `changes_from_opents.md` for coverage. It writes only this folder.

Extract a file:

```
py -I extract_abandoned.py <container> <id-or-name> [--out DIR] [--as NAME]
py -I extract_abandoned.py auto CTDAM_A.SHP          # the copy the game reads (or the first holder)
py -I extract_abandoned.py TIBSUN.MIX/LOCAL.MIX MLRS.VXL
py -I extract_abandoned.py WDT.MIX E83FCE15            # by id
py -I extract_abandoned.py --find WAKE1.SHP            # every container that holds it
```

Output defaults to `modernization/assets/abandoned/_extracted/<container with / as __>/`. The extractor refuses any path outside `modernization/assets/abandoned`, and it checks the bytes against the index SHA-1. It was tested on one file of each type: VXL, HVA, SHP, AUD, PAL, TMP, INI, MAP, FNT, PCX, VQA and MIX.

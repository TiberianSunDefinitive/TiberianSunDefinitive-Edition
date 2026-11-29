# Abandoned infantry, creatures and civilians

Lane: infantry, creatures and civilians (sprites with infantry or creature frame layouts, their sequences, cameos and voices, and types nothing can train or spawn). Prepared 2026-11-19 from the index in `../_index` (built the same day), checked by hand against the shipped rules (RULES.INI + FIRESTRM.INI, ART.INI + ARTFS.INI, SOUND.INI + SOUND01.INI), the shipped maps and missions, and the reconstructed engine in `C:\Westwood\SUN\OpenTS-src\code`. Every game file was opened read only. Nothing was copied into the game folders.

Tools: `modernization/tools/mix/extract_abandoned.py` (raw files) and the new `modernization/tools/mix/infantry_abandoned_sheets.py` (frame sheets labelled by sequence, previews, frame comparison against every shipped 61x61 sprite, AUD to WAV). Sprites are drawn with `UNITTEM.PAL` (extracted to `_ref/`), shadows at 43 % black. House-remap colours (indices 16-31) show as the palette's default red. The cameo uses `CAMEO.PAL`.

No web source was used. Every identification below comes from the shipped data.

## Summary

| Item | What it is | Complete | Covered | Restore |
|---|---|---|---|---|
| [F4F38B70](#f4f38b70--civ2-with-firing-frames-firestorm) | Firestorm copy of the civilian CIV2 sprite with 48 standing-fire frames added | yes (placeholder fire frames) | cut_features.md section 4 | small |
| [15-I002](#15-i002--unit-ready-voice-line) | Infantry voice line "Unit ready!" from voice set 15 | yes | no (the index tags it A9 by name pattern only) | small |
| [DEDGIRL3](#dedgirl3--female-death-scream) | Third female death scream, skipped by every `VoiceDie` list | yes | no | small |
| [DEDMAN4 / DEDMAN5 (TS)](#dedman4--dedman5--tiberian-sun-versions-shadowed-by-firestorm) | Tiberian Sun versions of two male death screams, shadowed by different Firestorm recordings | yes | no | small (and weak: they play in Tiberian Sun without Firestorm) |
| [WEEDGUY](#weedguy--chem-spray-infantry) | Chem Spray Infantry: rules and art keys only, no sprite | no | B1, changes_from_opents.md "Chem Spray Infantry" | already restored by the project |

Checked and dropped (used, or already covered and restored): CHAMSPY, ELCAD, HUEY, CIV4-CIV6, WEBGUY, FLAMEGUY, MOUSE.SHP and every other infantry type and sprite. See [Checked and dropped](#checked-and-dropped).

---

## F4F38B70 — CIV2 with firing frames (Firestorm)

- **What it is:** the shipped civilian sprite `CIV2.SHP` (man in a red shirt and dark trousers, bald) with its standing-fire block filled in. 244 of its 292 body frames, and the matching shadows, are pixel-identical to CONQUER's `CIV2.SHP`. The 48 frames that differ are exactly the FireUp block (164-211) and its shadows (456-503), which are empty in `CIV2.SHP`. The result has the same layout as `CIV1.SHP` and `CIV3.SHP`, which already have FireUp frames and are empty only at FireProne. The name is still unknown (see below), so this is an identification by content, not by name.
- **Why it was made (probable):** the Firestorm mission FSGDI03.MAP (MAPS03.MIX) redefines `[CIV1]`, `[CIV2]` and `[CIV3]` with `Primary=Pistola`, `Strength=150`, so the three civilians shoot. With the CONQUER `CIV2.SHP` the armed CIV2 has no frames while it fires standing (frames 164-211 are empty). This sprite fills that gap. That reading is an inference from the data; no note from Westwood says so.
- **The added fire frames are placeholders.** In each facing, fire frames 1, 3, 5 and 6 are identical to that facing's Ready frame; frames 2 and 4 are the Ready frame shifted down one pixel (a recoil dip of about 70-115 pixels). There is no weapon and no muzzle flash. Compare CIV1's FireUp, which shows an extended arm with a pistol and a yellow flash (checked side by side).
- **Files:**

  | File | Container | Size |
  |---|---|---|
  | `F4F38B70/ECACHE01.MIX__F4F38B70.SHP` | EXPAND01.MIX/ECACHE01.MIX, id F4F38B70 | 104,160 bytes; 61x61, 584 frames (292 body + 292 shadow), 488 non-empty |
  | `F4F38B70/ECACHE01.MIX__F4F38B70_sheet.png` | frame sheet, every body frame labelled by E1Sequence | |
  | `F4F38B70/ECACHE01.MIX__F4F38B70_preview.png` | Ready x8 facings, Walk, Crawl, FireUp, Idle1, Die1, Die2 at 3x | |

- **Animations the frame counts imply (E1Sequence, ART.INI):** Ready 0-7 (1 x 8 facings); Walk 8-55 (6 x 8); Idle1 56-70 (15); Idle2 71-84 (14); frame 85 unused by the sequence; Prone/Crawl 86-133 (6 x 8); Die1 134-148 (15); Die2 149-163 (15); FireUp 164-211 (6 x 8, the added block); FireProne 212-259 (empty, as for every civilian); Down 260-275 and Up 276-291 (2 x 8). Shadows 292-583 mirror the body.
- **What the previews show:** a bald man in a red shirt (remap red) and dark trousers. Ready: standing, arms at his sides, in all eight facings. Walk: a brisk walk/jog. Idle1/Idle2: he scratches his head and looks around. The Prone/Crawl slots (86-133) show him standing with both arms thrown up and waving, the civilian panic pose (`[CIV2] Crawls=no`). Die1: he is hit, sprays blood in all directions, crumples and lies in a pool of blood. Die2: he spins backwards and falls on his back with a blood splash. FireUp: standing still with the one-pixel dip; no gun. FireProne columns are empty. Down/Up show him standing.
- **Evidence it is abandoned:**
  - Its id resolves to no name. The index tried every INI token with suffixes, engine literals and patterns, XCC databases and all names of 1-5 characters. I also tried, with no hit, `CIV`/`CIV2`/`C`/`CV` + 0-4 characters + `.SHP`, 0-3 characters + `CIV2.SHP`/`CIV.SHP`, and about 60 word guesses (`CIV5`, `ARMCIV`, `MILITIA`, `CIV2F`, `CIV2GUN`...) with `.SHP`, `.SHA`, `.TEM`, `.SNO`, `.BAK`, `.OLD`, `.NEW`.
  - Nothing can therefore load it: no rules or art key, map, mission or engine literal names an id that matches. Because the id is not `CIV2.SHP`'s (5229DF6C is CIV3, 6F49F6DC is CIV2), it does not override CONQUER's `CIV2.SHP` either, although ECACHE01 is mounted before CONQUER.
  - `CIV2` is named by the engine only as a type name in `mapgen.cpp:9511` and `:10359` (random map civilians), which loads `CIV2.SHP`, not this file.
  - Weak point: an engine that builds a sprite name in a way the index does not model could still name it. Nothing of that kind was found.
- **Source:** Firestorm (`expand01.mix`), shipped data; content comparison by `infantry_abandoned_sheets.py compare`.
- **Covered:** cut_features.md section 4 lists it as "one unresolved 61x61 584-frame infantry-sequence SHP in ECACHE01 (FS), possibly an unused FS infantry". This entry identifies it: not a new infantry, but an armed CIV2.
- **Restoring it:** small. Serving it as `CIV2.SHP` (or as the `Image=` of an armed civilian type) makes armed CIV2 visible while firing in FSGDI03 and wherever else civilians are armed. Caveats: it would replace CIV2's art everywhere, which is harmless because the other 244 frames are identical; and its fire frames show no gun, so a proper fix would draw a pistol and flash from CIV1's FireUp (medium if done).

## 15-I002 — "Unit ready!" voice line

- **What it is:** a line from the infantry voice set 15 (the set E1, E3, SLAV, ELCAD and others answer with). The shipped Tiberian Sun `SOUND.INI` labels it: `95=15-I002 ;Unit ready!` (TIBSUN.MIX, `SOUND.INI` line 103), between `15-I000 ;Infantry reporting` and `15-I004 ;Awaiting order`.
- **Files:** `15-I002/15-I002.AUD` (TIBSUN.MIX/SOUNDS.MIX, id 3BD8AF32, 6,892 bytes, 22,050 Hz mono IMA ADPCM, 0.61 s); `15-I002/15-I002_preview.wav` (decoded).
- **What it contains:** 0.61 s of speech. I did not listen to it; the words are taken from the SOUND.INI comment.
- **Complete:** yes. SOUND01.INI keeps `[15-I002] Priority=100`.
- **Evidence it is abandoned:** every one of the other 24 lines of set 15 registered in SOUND.INI (000, 004-026, 032, 038-050, 058, 060, 064; the INI leaves 028-030, 034-036, 052-056 blank) is named by a `Voice*` key of a live type, a map redefinition or a trigger (index `used_reasons`); 15-I002 appears only in the `[SoundList]` registration and its own section, which create the sound but never play it. No map, trigger (Play Sound index), AI file or engine literal names it (grep of OpenTS-src: the only hit is the `VOC_15_I002` enum entry in `voc.hh:136`, which is the registration table, not a play).
- **Covered:** no. The index tags it `A9` because its name fits the speech pattern, but A9 is about EVA/CABAL speech and mission dialogue in the SPEECH and E01VOX archives; this is a unit response in SOUNDS.MIX.
- **Restoring it:** small. Add `15-I002` to a `VoiceSelect=` (E1 or a new infantry) or play it when a unit leaves the barracks.

## DEDGIRL3 — female death scream

- **What it is:** the third of four female death screams. Every female type uses `VoiceDie=DEDGIRL1,DEDGIRL2,DEDGIRL2,DEDGIRL4` (MWMN, OXANNA, TMCJ4F `[MARIA]`): DEDGIRL2 is listed twice and DEDGIRL3 never. The male list has the same shape (`DEDMAN1,DEDMAN2,DEDMAN2,DEDMAN4,...`), but DEDMAN3 is still reached through FSNOD02.MAP's `[SLAV] VoiceDie=DEDMAN3`; DEDGIRL3 has no such rescue. It looks like a copy-and-edit slip in the lists rather than a rejected sound (inference).
- **Files:** `DEDGIRL3/DEDGIRL3.AUD` (TIBSUN.MIX/SOUNDS.MIX, id 59460C22, 6,492 bytes, 22,050 Hz mono IMA, 0.58 s); `DEDGIRL3/DEDGIRL3_preview.wav`.
- **What it contains:** 0.58 s; not listened to.
- **Complete:** yes; SOUND01.INI has `[DEDGIRL3] Priority=50` and `[SoundList] 246=DEDGIRL3`.
- **Evidence:** no `VoiceDie`, map, trigger or engine reference (index; grep of OpenTS-src and the shipped INIs). The only engine hit is the `VOC_DEDGIRL3` enum entry in `voc.hh:316`, a registration table. Registration lists do not count.
- **Covered:** no.
- **Restoring it:** small. Replace the duplicate DEDGIRL2 with DEDGIRL3 in the female `VoiceDie=` lists.

## DEDMAN4 / DEDMAN5 — Tiberian Sun versions shadowed by Firestorm

- **What they are:** the original Tiberian Sun recordings of two male death screams. Firestorm's SOUNDS01.MIX carries different files under the same names, and SOUNDS01 is mounted before SOUNDS, so with Firestorm installed the TS copies are never read.

  | File | Container | Size | Length |
  |---|---|---|---|
  | `DEDMAN4_DEDMAN5_TS/DEDMAN4.AUD` | TIBSUN.MIX/SOUNDS.MIX, id 03F9ACF6 | 6,587 | 0.59 s |
  | `DEDMAN4_DEDMAN5_TS/DEDMAN5.AUD` | TIBSUN.MIX/SOUNDS.MIX, id C8A57F53 | 10,484 | 0.93 s |
  | `_firestorm_copy_in_use/DEDMAN4.AUD` (for comparison; used) | EXPAND01.MIX/SOUNDS01.MIX | 13,342 | 1.19 s |
  | `_firestorm_copy_in_use/DEDMAN5.AUD` (for comparison; used) | EXPAND01.MIX/SOUNDS01.MIX | 11,876 | 1.06 s |

  Each has a `_preview.wav` beside it. The Firestorm DEDMAN4 is about twice as long as the TS one, so it is a different take, not a re-encode. Not listened to.
- **Evidence:** index: "the game reads the copy in EXPAND01.MIX/SOUNDS01.MIX ... content differs". The mount order is the modernized `init.cpp` (see `_index/README.md`).
- **Weak:** these are abandoned only with Firestorm installed, which this install and the index assume. A Tiberian Sun install without Firestorm plays them. Also an audio item; the audio lane may list them too.
- **Covered:** no.
- **Restoring them:** small (they could be loose files under other names, added to `VoiceDie=` lists).

## WEEDGUY — Chem Spray Infantry

- **Covered in cut_features.md B1** and already restored by this project ("Chem Spray Infantry" in changes_from_opents.md, Structures and units; "Chem spray sprites" in Added content and credits). Listed here only for the extraction rule.
- **Shipped data:** rules `[WEEDGUY]` (RULES.INI: Owner GDI, TechLevel -1, Prerequisite BARRACKS, `Primary=MultiCluster`, voices 15-Ixxx) and art `[WEEDGUY] Cameo=WEATICON Sequence=WeedSequence`. (The project's own `horde.cpp` lines 168-169 name WEEDGUY in horde spawn tables; that is project code added later, not shipped data, and belongs to the restoration already covered by B1.) There is no `WEEDGUY.SHP` in any archive and no `[WeedSequence]` section, so the type has no sprite. Its voice lines are all used by other types.
- **Files:** `WEEDGUY/WEATICON.SHP` (TIBSUN.MIX/CONQUER.MIX, id EDCF880B, 3,104 bytes, 64x48, 1 frame) and `WEATICON_preview.png` (4x, CAMEO.PAL). The cameo is **used**: FS `[ELCAD] Cameo=WEATICON`.
- **What the preview shows:** a soldier in a sealed hazard suit and dome helmet with a cyan visor, in brown and tan armour, holding a long, thick sprayer barrel to the left with a hose running to a backpack; dark smoky background.
- **Evidence:** `type_reachability.json`: not buildable, no CrateGoodie, placed in none of the 101 maps, named by no spawn key.
- **Completeness:** no (no sprite, no sequence).
- **Restoring:** done by the project (Definitive rules), using a copy of the Elite Cadre sprite (`SLAV.SHP`).

## Checked and dropped

| Candidate | Why it is not abandoned |
|---|---|
| CHAMSPY (Chameleon Spy) | Covered by cut_features.md A5 and restored (trainable in Definitive). The index also shows that the stock game places it: NOD10A.MAP `[Infantry] 17=Nod,CHAMSPY,...` and NOD12B.MAP `0=Nod,CHAMSPY,...`, plus FSNOD01 and NOD12B task forces. A5's "used only in TMCJ4F.INI" is therefore incomplete. `CHAMSPY.SHP` (CONQUER, 85,784 bytes) is the same file as the loose `CHAMSPY.SHP` in the install root (equal SHA-1), so its origin is the shipped CONQUER.MIX. Like CIV2, its FireUp block is empty. |
| ELCAD (Elite Cadre) | `Image=SLAV`, `TechLevel=-1`, but FSNOD09.MAP redefines `TechLevel=5` and uses it in two task forces. |
| HUEY | `Image=CYBORG`; FSGDI08.MAP redefines it and uses it in task forces (whether the trigger fires was not checked). |
| CIV4, CIV5, CIV6 | Firestorm civilians with `Image=CIV1/2/3` and voices 67-69-Nxxx; placed in FSGDI08 and in FSGDI05/07/08 teams. Note: CIV5 shows CIV2's art, so it too would benefit from F4F38B70 if armed. |
| WEBGUY.SHP (61x61, 12 frames) | Used: `[AUDIOVISUAL] WebbedInfantry=WEBGUY` (Firestorm web launcher). |
| FLAMEGUY.SHP | Used: `[AUDIOVISUAL] FlamingInfantry=FLAMEGUY`. |
| MOUSE.SHP (55x43, 397 frames) | The mouse-cursor sprite, named in `init.cpp:3380`; it only has an infantry-like frame count. |
| Every other 61x61 infantry sprite, DOGGIE, the visceroids, FLOATER | Named by live art/rules (index `used_reasons`). |
| FLAMTHRO.SHP (34x34, 80 frames) | Unused, possibly a flamethrower soldier's flame (8 facings x 10?), but it is an effect sprite; left to the animations lane (cut_features.md section 4). |
| MUTCICON | Cameo for a cut mutant superweapon; A11/B8, interface lane. |
| Tiberian Dawn / Red Alert infantry names (E4-E7, C1-C10, RMBO, CHAN, DELPHI...) | The index hashed about 370 TD/RA type names with suffixes; none matched an infantry file. |

Searches done for missed items: every SHP of 20-100 px with 80+ frames in all 44 archives (frame-count layout test), every `NN-Ixxx` unit voice set and the `DED*` death sounds, every `*Sequence` section in ART/ARTFS (all five are used; `WeedSequence` is named but missing), and every `[InfantryTypes]` entry in RULES and FIRESTRM against `type_reachability.json`.

## Used after all

None. Every candidate in this lane was re-checked against the final rules, art, sound INIs, all extracted maps and missions, and the engine source, and no reference was found that lets the finished game reach F4F38B70, 15-I002, DEDGIRL3 or the Tiberian Sun DEDMAN4/DEDMAN5. The dropped items above are the ones found to be used.

## Corrections made in the verification pass

1. 15-I002: the voice set has 24 other registered lines, not 23; all 24 are named in rules, maps or task files (counted one by one).
2. 15-I002 and DEDGIRL3: the earlier "no match in OpenTS-src" was wrong as written. Both appear in `voc.hh` as enum entries (registration only, never played). Wording fixed; the abandoned verdict stands.
3. WEEDGUY: noted that the project's `horde.cpp` names it; shipped data still has no sprite.
4. Checked and confirmed without change: FSGDI03.MAP (MAPS03 E3F5D283) gives CIV1-3 `Primary=Pistola` and places CIV2 in team scripts, so the armed-CIV2 explanation holds; ELCAD is `TechLevel=5` in MAPS03 A72B5123 and in team `4,ELCAD`; HUEY is in a FSGDI08 team (MAPS03 89322240); CHAMSPY is placed in stock maps. None of the five items is in cut_features.md except F4F38B70 (section 4, already stated) or in changes_from_opents.md. All 22 files exist, are non-empty and have the stated type (AUD headers and sizes match; PNG and SHP opened).
5. Previews opened: the F4F38B70 sheet and preview and the WEEDGUY cameo (all correct: labelled frames, red-shirt civilian, FireUp block shows the standing pose, hazard-suit soldier with sprayer). The AUD previews are WAV files and were not listened to. No vehicles in this lane.

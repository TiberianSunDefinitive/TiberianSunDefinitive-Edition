# Abandoned audio: Tiberian Sun / Firestorm

This catalogue lists the audio in the shipped 2.03 data that the finished game never plays: sound effects, speech, unit voices and music. It was prepared on 2026-11-19 from the index in `../_index` (`candidates.json`, class `audio`). Every candidate was checked again by hand against the shipped INIs, the maps and the engine source.

**How the files were made.** `modernization/tools/mix/extract_abandoned_audio.py` (new) extracts each raw file with `extract_abandoned.extract`, which checks the index SHA-1. It decodes the file to WAV with `aud_decode` from `modernization/tools/audio/extract_ts_voices.py`. Every file is IMA ADPCM, 22,050 Hz, mono, 16 bit. It then writes a waveform preview (`preview*.png`) and a `manifest.json` (container, id, size, SHA-1, length, words and where the words come from) into each item folder. To rerun it: `py -I extract_abandoned_audio.py [ITEM ...]`. Set `ABANDONED_SCRATCH` to the folder that holds `openTS_dbfbfbfa` so that it can read the transcript comments.

**Where the words come from.** Nothing was listened to or transcribed. The words are the comments in the reconstructed engine headers `vox.hh` (speech) and `voc.hh` (sounds) at OpenTS-src commit `dbfbfbfa`, and the `[SoundList]` comments in SOUND01.INI. They are someone's written note of each line, not a checked transcript. They are quoted as given.

**Web.** I tried TCRF's unused-sounds page (https://tcrf.net/Command_%26_Conquer:_Tiberian_Sun/Unused_Sounds) on 2026-11-19. It returned no usable content, so nothing below relies on the web.

**What "used" means here.** The reference model is RULES.INI + FIRESTRM.INI, ART.INI + ARTFS.INI, SOUND01.INI (it replaces SOUND.INI), THEME/THEME01, AI/AIFS, the 101 shipped maps, MAPSEL/MAPSEL01, WDTMAP and the original engine `dbfbfbfa`. Being listed in `[SoundList]` does not count as a use, because it only registers the name. Every name was also checked against the modernized engine (`OpenTS-src/code`) and the install-root INIs (`SPATIAL.INI`, `art.ini` and others). None of the uncovered items below is played by the modernized game either.

## Summary

| # | Item | What | Files | Length | Covered | Restore |
|---|---|---|---|---|---|---|
| 1 | EXPNEW_EXPLOSIONS | 7 explosion effects | 7 AUD, SOUNDS | 12.4 s | no | small |
| 2 | EXPDIRT1 | dirt explosion effect | 1 AUD, SOUNDS | 1.4 s | no | small |
| 3 | FACBLD1 | "factory goes online" effect | 1 AUD, SOUNDS | 2.3 s | no | small |
| 4 | WRONG1 | "build queue full" interface sound | 1 AUD, SOUNDS | 0.3 s | no | small |
| 5 | DEDGIRL3 | civilian woman death scream | 1 AUD, SOUNDS | 0.6 s | no | small |
| 6 | DEDMAN4_DEDMAN5_OLD_TAKES | older takes of two used death screams | 2 AUD, SOUNDS (+2 used copies for comparison) | 1.5 s | no | none needed |
| 7 | COREFIR1 | Firestorm effect, probably a CABAL core weapon | 1 AUD, SOUNDS01 | 1.6 s | no | small |
| 8 | MOBEMP1 | Firestorm Mobile EMP firing sound | 1 AUD, SOUNDS01 | 5.1 s | no | small |
| 9 | MSG1 | Firestorm message chime | 1 AUD, SOUNDS01 | 1.8 s | no | small |
| 10 | MAPSEL_MOUSEON_MOUSEOFF | map-selection hover sounds | 2 AUD, SIDENC01/02 | 1.2 s | no | small |
| 11 | CLKTARG | map-selection click sound (probable) | 1 AUD, SIDENC01/02 | 0.8 s | no | small |
| 12 | GUN11 | stray gun sound in the music archive | 1 AUD, SCORES | 1.9 s | no | small |
| 13 | WDT_VOICEOVERS | 5 World Domination Tour narrations | 5 AUD, WDTVOX | 32.6 s | no | small |
| 14 | INF_VOICE_15-I002 | infantry response "Unit ready!" | 1 AUD, SOUNDS | 0.6 s | no (the index said A9) | small |
| 15 | CTECH_VOICE_70-N012 | civilian technician response | 1 AUD, SOUNDS01 | 1.8 s | no (the index said A9) | small |
| 16 | A9_SPEECH | 249 unused EVA, CABAL and mission speech lines (261 files on disk) | SPEECH01/02, E01VOX01/02 | 772 s | **A9** (taunts partly restored) | small per line |
| — | ELECTRO1_DROPPED | Tesla zap death sound: **used**, dropped | 1 AUD, SOUNDS | 0.9 s | — | — |

I found no abandoned music. All 32 THEME/THEME01 entries are present and played. The `Normal=no` themes are reached by code: `INTRO`, `SCORE` (score.cpp:139), `MAPS` (mapsel.cpp:246), `FSMAP`, `FSMENU` and `IONSTORM` (ion.cpp:1395). The only unused SCORES.MIX records are GUN11 (item 12) and byte-identical shadowed copies of INTRO.AUD and MAPS.AUD. The Firestorm track "Initiate" is absent, as cut_features.md section 4 says.

---

## 1. EXPNEW_EXPLOSIONS: unused explosion set

- **What:** weapon and explosion effects. `EXPNEW02` and `EXPNEW04` are commented `<BIG BUILDING EXPLOSION WITH GLASS>` and `EXPNEW08` `<LG/MD EXPLOSION WITH GLASS>` (SOUND.INI/SOUND01.INI `[SoundList]`). `EXPNEW16` to `EXPNEW19` have no comment.
- **Files** (`TIBSUN.MIX/SOUNDS.MIX`): EXPNEW02.AUD 25,916 B 2.31 s; EXPNEW04.AUD 29,556 B 2.64 s; EXPNEW08.AUD 21,404 B 1.91 s; EXPNEW16.AUD 11,603 B 1.03 s; EXPNEW17.AUD 16,929 B 1.51 s; EXPNEW18.AUD 19,156 B 1.71 s; EXPNEW19.AUD 14,396 B 1.28 s.
- **Preview:** seven waveforms. 02, 04 and 08 are long, dense bursts with a slow decay over 2 to 2.6 s; 04 still rings at the right edge. 16 has a short attack followed by a low, widely spaced oscillation (a rumble). 17 to 19 are 1.3 to 1.7 s bursts with a ragged tail, like debris.
- **Complete:** yes. All seven decode cleanly and have `[SoundList]` entries and sections (`Priority=50`).
- **Evidence:** they appear only in the `[SoundList]` and in their own empty sections in SOUND.INI/SOUND01.INI, and as enum comments in `voc.hh`. No `Report=`, `Sound=`, `Explosion=`, map trigger or engine literal names them in the final rules or art. The neighbouring `EXPNEW01/03/05-15` are used. The modernized `SPATIAL.INI` swaps only EXPNEW05-07 and 09-15.
- **Source:** shipped data only; there is no outside identification.
- **Covered:** no.
- **Restore:** small. Name them in an animation `Report=` (ART.INI, which is not part of the sync check) or add them to `SPATIAL.INI` as extra variations of the building-explosion sounds.

## 2. EXPDIRT1: dirt explosion

- **What:** an explosion effect, the `Report` of the dead animation `DIRTEXPL`.
- **File:** `TIBSUN.MIX/SOUNDS.MIX` EXPDIRT1.AUD, 15,483 B, 1.38 s.
- **Preview:** a sharp onset and a decaying burst lasting about 1.4 s.
- **Complete:** yes.
- **Evidence:**
  - ART.INI `[DIRTEXPL] Report=EXPDIRT1`. `DIRTEXPL` is only in `[Animations]` (RULES.INI `501=DIRTEXPL`), and no warhead `AnimList`, `Explosion=`, map or engine literal names it.
  - Its position in the list (index 225) is beyond the only animation enum values the code uses (`ANIM_NAPALM3` = 0, `ANIM_ELECT_DIE` = 1).
  - The animation lane lists `DIRTEXPL` itself as a dead type.
- **Covered:** no.
- **Restore:** small. Give a dirt-impact warhead `AnimList=DIRTEXPL`, or attach the sound to an animation that is used. Changing a warhead is a rules change, so it belongs to the Definitive ruleset only.

## 3. FACBLD1: "factory goes online"

- **What:** a building effect: the Construction Yard production sound.
- **File:** `TIBSUN.MIX/SOUNDS.MIX` FACBLD1.AUD, 25,563 B, 2.28 s.
- **Preview:** a steady, dense, machine-like body for about 2.3 s with a fade at each end.
- **Complete:** yes.
- **Evidence:**
  - It is `[SoundList] 2=FACBLD1 ;<FACTORY GOES ONLINE>`.
  - ART.INI `[GACNST_D]`, the Construction Yard's production animation, has the line commented out: `;Report=FACBLD1`. The same is true in the install-root `art.ini`, line 4365.
  - Nothing else names it.
- **Covered:** no.
- **Restore:** small. Uncomment the `Report=` in a project-owned art layer. Art is not synchronised. The modernized game also has its own building-select sounds (BUILDSEL.INI), which this would overlap.

## 4. WRONG1: "build queue full"

- **What:** an interface sound.
- **File:** `TIBSUN.MIX/SOUNDS.MIX` WRONG1.AUD, 2,919 B, 0.26 s.
- **Preview:** a short, flat-topped buzz of about 0.2 s with a quick fade (corrected from "a single short blip").
- **Complete:** yes.
- **Evidence:**
  - It is `[SoundList] 159=WRONG1 ;Build queue full`, and its section is empty.
  - No rules key names it. `ScoldSound=SCOLD8` is the generic refusal sound.
  - The original engine never calls `Sound_Effect` with it.
- **Covered:** no.
- **Restore:** small. Add one sound call where the queue refuses an item (the modernized queue code). As an option, it could replace the scold sound in that one case.

## 5. DEDGIRL3: civilian woman death scream

- **What:** a unit voice (death).
- **File:** `TIBSUN.MIX/SOUNDS.MIX` DEDGIRL3.AUD, 6,492 B, 0.58 s.
- **Preview:** one short burst.
- **Complete:** yes.
- **Evidence:**
  - Every female civilian in RULES.INI (lines 3359, 3481, 3565) and the map TMCJ4F.INI use `VoiceDie=DEDGIRL1,DEDGIRL2,DEDGIRL2,DEDGIRL4`.
  - `DEDGIRL2` is listed twice and `DEDGIRL3` is skipped, which looks like a typo for 3.
  - The file is in `[SoundList] 246=DEDGIRL3`.
- **Covered:** no.
- **Restore:** small. Change the second `DEDGIRL2` to `DEDGIRL3`. This is a rules value, so it belongs to the Definitive ruleset only, or to a sound-only override.

## 6. DEDMAN4_DEDMAN5_OLD_TAKES: superseded Tiberian Sun copies

- **What:** unit voices (death). These are the Tiberian Sun takes of two death screams that Firestorm replaced.
- **Files:**
  - Abandoned: `TIBSUN.MIX/SOUNDS.MIX` DEDMAN4.AUD, 6,587 B, 0.59 s, and DEDMAN5.AUD, 10,484 B, 0.93 s. Saved as `DEDMAN4__SOUNDS.AUD` and `DEDMAN5__SOUNDS.AUD`.
  - Used copies, extracted for comparison: `EXPAND01.MIX/SOUNDS01.MIX` DEDMAN4 (13,342 B, 1.19 s) and DEDMAN5 (11,876 B, 1.06 s).
- **Preview:** the old DEDMAN4 is a short spike that decays within 0.6 s. The Firestorm DEDMAN4 is twice as long and has a sustained body. The old DEDMAN5 is a rough 0.9 s burst, while the Firestorm DEDMAN5 is smoother and rises and falls. They are clearly different recordings or edits, not re-encodes.
- **Complete:** yes.
- **Evidence:** SOUNDS01.MIX is registered before SOUNDS.MIX, so the game reads the Firestorm copies (index `overridden_by`, content differs). The names themselves are used in many `VoiceDie=` lists. With Firestorm installed, the Tiberian Sun takes never play. **Weak point:** a Tiberian Sun-only install without EXPAND01 would play them. The project assumes Firestorm is installed.
- **Covered:** no.
- **Restore:** none needed. They could serve as extra death variations under a new name if wanted (small).

## 7. COREFIR1: Firestorm, probably a CABAL core weapon

- **What:** a weapon sound (probable).
- **File:** `EXPAND01.MIX/SOUNDS01.MIX` COREFIR1.AUD, 17,467 B, 1.56 s.
- **Preview:** a sharp attack followed by a ragged decay over about 1.5 s (corrected from "sustained burst").
- **Complete:** yes.
- **Evidence:**
  - It is in the Firestorm block of SOUND01.INI (`334=COREFIR1`, beside `335=COREUP1`, which is used by `[SGEN] UndeploySound`) and in `voc.hh`.
  - No weapon `Report=` names it. The Core Defender (`[DEFOB]`) uses `OBELCOR3`.
  - "Core fire" as the Core Defender's original report is a **guess from the name**.
- **Covered:** no.
- **Restore:** small. Set it as `[DEFOB] Report=` (rules), or as a spatial swap for OBELCOR3.

## 8. MOBEMP1: Mobile EMP discharge

- **What:** a weapon sound.
- **File:** `EXPAND01.MIX/SOUNDS01.MIX` MOBEMP1.AUD, 57,293 B, 5.12 s.
- **Preview:** a long 5 s body that swells in the first second and then decays slowly. The body stays level to about 4 s and then fades, rather than decaying from the start. It is far longer than an ordinary gun report and fits a pulse discharge.
- **Complete:** yes.
- **Evidence:**
  - It is `[SoundList] 343=MOBEMP1`.
  - FIRESTRM.INI `[MobileEMPulseWeapon]` has `Report=PLSECAN2`, the Tiberian Sun EMP cannon sound.
  - Nothing names MOBEMP1. Its meaning comes from the name only.
- **Covered:** no.
- **Restore:** small. Use it as the Mobile EMP weapon's `Report`, either in rules (Definitive) or as a spatial swap.

## 9. MSG1: Firestorm message sound

- **What:** an interface sound.
- **File:** `EXPAND01.MIX/SOUNDS01.MIX` MSG1.AUD, 20,471 B, 1.83 s.
- **Preview:** one burst of about 1.8 s.
- **Complete:** yes.
- **Evidence:**
  - It is `[SoundList] 344=MSG1` with `Priority=100`.
  - RULES.INI `IncomingMessage=Message1`, so the game plays MESSAGE1.
  - Nothing names MSG1. Its purpose is **unconfirmed**; the name suggests a new incoming-message chime.
- **Covered:** no.
- **Restore:** small. Point `IncomingMessage` at it, or use it for a modernized chat or beacon notice.

## 10. MAPSEL_MOUSEON_MOUSEOFF: campaign map hover sounds

- **What:** interface sounds.
- **Files:** `TIBSUN.MIX/SIDENC01.MIX` MOUSEON.AUD, 8,731 B, 0.78 s, and MOUSEOFF.AUD, 4,412 B, 0.39 s. SIDENC02 holds byte-identical copies.
- **Preview:** MOUSEON opens with a loud burst and then a long, quiet hiss-like tail (0.78 s); MOUSEOFF is half as long, low in level and uneven, more of a soft thump than a blip. (Corrected: the first version called MOUSEON a rising blip.)
- **Complete:** yes.
- **Evidence:**
  - The original `mapsel.cpp:538/540` calls `Play_Sound("MouseOnMap")` and `Play_Sound("MouseOffMap")`.
  - MAPSEL.INI comments out both keys for both sides (`;MouseOnMap=MOUSEON.AUD,50`, `;MouseOffMap=MOUSEOFF.AUD,100`).
  - MAPSEL01.INI (Firestorm) has no such key.
  - The code path exists, but the sounds were switched off in the data.
- **Covered:** no.
- **Restore:** small. Add the two keys to a project-owned map-selection INI, or play them from `shellmapsel.cpp` hover events.

## 11. CLKTARG: map-selection click (probable)

- **What:** an interface sound.
- **File:** `TIBSUN.MIX/SIDENC01.MIX` CLKTARG.AUD, 8,724 B, 0.78 s. SIDENC02 holds an identical copy.
- **Preview:** a short percussive blip.
- **Complete:** yes.
- **Evidence:**
  - It sits beside the map-selection sounds (GSWEEP, BESTBOX, EFFICIEN, MOUSEON, MOUSEOFF) and no file, INI or source names it.
  - `mapsel.cpp:601` plays `Play_Sound("Click")`, but MAPSEL.INI has only an empty `ClickRegion=` and no `Click=` key.
  - CLKTARG as the intended "click target" sound is a **guess** from the name and its neighbours.
- **Covered:** no.
- **Restore:** small. Wire it to a target click in the map screen.

## 12. GUN11: stray gun sound in SCORES.MIX

- **What:** a weapon sound.
- **File:** `SCORES.MIX` GUN11.AUD, 21,835 B, 1.95 s.
- **Preview:** a burst lasting about 2 s.
- **Complete:** yes.
- **Evidence:**
  - It is the only non-music file in the music archive.
  - It is in no `[SoundList]`, and no rules, map or original-engine reference names it.
  - The modernized `building.cpp:10337` mentions "GUN11" only in a comment, as a Red Alert 2 name that this game lacks.
  - The project's own Definitive overlay `modernization/ini/YRPARITY_COMPLETE.INI` (lines 513 and 522, weapons `UCM1Carbine` and `UCM1CarbineE`) names `Report=GUN11`. That name is not in any `[SoundList]`, so `VocClass::From_Name` returns VOC_NONE and the weapon is silent (`building.cpp:10337` says so). So the name is referenced, but nothing can play it: still abandoned. Registering GUN11 in SOUND01 would make those garrison weapons audible.
  - How it got into SCORES.MIX is **unknown**.
- **Covered:** no.
- **Restore:** small. Register it in SOUND01 and give it to a weapon, or to a spatial variation set.

## 13. WDT_VOICEOVERS: unused World Domination Tour narration

- **What:** announcer narration for the Firestorm World Domination Tour screens: GDI (`00-W*.V00`) and Nod (`01-W*.V01`).
- **Files** (`WDTVOX.MIX`): 00-W028.V00 84,205 B 7.52 s; 00-W030.V00 86,844 B 7.75 s; 01-W006.V01 54,291 B 4.85 s; 01-W014.V01 43,243 B 3.86 s; 01-W034.V01 96,211 B 8.59 s.
- **Preview:** all five are clearly speech, with phrase groups separated by silences: 00-W028 has three phrases, 00-W030 three, 01-W006 two, 01-W014 one continuous phrase, and 01-W034 four or five.
- **Words:** **unknown.** No text file carries them.
- **Guesses from neighbouring numbers:**
  - GDI 28 and 30 sit between the used evacuate lines 29 and 31, so they may be alternative evacuation lines.
  - Nod 6 matches the slot that GDI uses for StatusLose.
  - Nod 14 matches GDI's TerritoryLose; Nod uses 31 for that.
  - Nod 34 sits just below Nod's OldCycle numbers (36, 38, 40).
- **Complete:** yes.
- **Evidence:** the engine builds the name from the number only (`wdtvoice.cpp:167`, `sprintf("00-W%03d.v00")`). The only source of numbers is WDTMAP.INI `[VoiceOvers]`, which lists none of these five; this was checked against the shipped WDTMAP.INI, read in full. The modernized `wdtsel.cpp`/`wdtvoice.cpp` read the same section.
- **Covered:** no. cut_features.md B11 covers campaign dialogue, not the tour.
- **Restore:** small once someone has listened to them: add the numbers to the right `[VoiceOvers]` lists in a project-owned copy. Placing them without hearing them first would be guesswork.

## 14. INF_VOICE_15-I002: "Unit ready!"

- **What:** a unit voice from voice set 15, the GDI/Nod infantry responses.
- **File:** `TIBSUN.MIX/SOUNDS.MIX` 15-I002.AUD, 6,892 B, 0.61 s.
- **Words:** "Unit ready!", from SOUND01.INI `95=15-I002 ;Unit ready!`.
- **Preview:** one short phrase.
- **Complete:** yes.
- **Evidence:**
  - The infantry `VoiceSelect` lists use `15-I000,15-I004,15-I012,15-I048` (E1, E2, JUMPJET), and `15-I000,15-I006,...` for SMECH. No list or map names 15-I002.
  - The index filed it under A9 by its name pattern, but A9 covers EVA/CABAL speech; this is a unit voice in SOUNDS.MIX.
- **Covered:** no.
- **Restore:** small. Add it to an infantry `VoiceSelect`, or use it as the "leaving the factory" line of the modernized unit voices (CHATTER.INI).

## 15. CTECH_VOICE_70-N012: civilian technician

- **What:** a unit voice from the Firestorm civilian technician set 70.
- **File:** `EXPAND01.MIX/SOUNDS01.MIX` 70-N012.AUD, 20,427 B, 1.82 s.
- **Words:** "Looks like overtime", from the `voc.hh` comment (`VOC_70_N012`); not confirmed by listening.
- **Preview:** one phrase.
- **Complete:** yes.
- **Evidence:** FIRESTRM.INI `[CTECH]` uses `VoiceSelect=70-N000,002,004`, `VoiceMove=70-N006,008,010` and `VoiceAttack=70-N014,016,018`. Only 012 is skipped, although it is in `[SoundList] 330=70-N012`. The index filed it under A9 by its name pattern.
- **Covered:** no.
- **Restore:** small. Add it to `[CTECH] VoiceMove` (rules), or to the CTECH profile in CHATTER.INI.

## 16. A9_SPEECH: unused EVA, CABAL and mission speech (covered)

- **What:** announcer lines and mission dialogue. There are 249 unused speech names, extracted as 261 files: 10 names in SPEECH01/02 and 2 in E01VOX01/02 differ between the two archives, so both copies of those 12 are written, as `NAME__SPEECH01.AUD` and so on. Total 8.65 MB and 772 s.
  - `00-I*`: 12 EVA interface lines, 24 files because each has two takes (63 s). Examples: "player has resigned", "you have resigned", "base defenses offline", "build more powerplants to restore full power", "final objective complete".
  - `00-N*` and `01-N*`: 62 EVA and 58 CABAL mission lines (398 s). Examples: "warning, rogue ion storm forming directly over this sector, pilot, return to base"; "tiberium missile inbound".
  - Other speakers: 115 lines (311 s) from mission characters 10, 19, 22, 33, 35-39, 41, 44, 47, 52, 54-58, 61, 62 and 71. Examples: Valdez, Hassan, Tratos and the Trondheim civilians.
- **Words:** every file has a written line from the `vox.hh` comments. See `A9_SPEECH/manifest.json`, which lists every file with its words.
- **Files:** TIBSUN.MIX/SPEECH01.MIX 76, SPEECH02.MIX 66, EXPAND01.MIX/E01VOX01.MIX 75, E01VOX02.MIX 44.
- **Preview:** seven sheets (`preview_01.png` to `preview_07.png`). I read sheet 1 (40 rows). Every row is speech with phrase gaps, and the lengths fit the written lines: "quaternary objective achieved" is 1.9 s, and "warning: inbound tactical nuclear missile detected" is 4.0 s. The 10 SPEECH01/SPEECH02 pairs, and the 00-I502/00-I504 pairs in E01VOX01/02, are different recordings (different waveforms and lengths). That fits an EVA voice and a different reading of the same line for each side's archive.
- **Complete:** yes.
- **Evidence:** each one is only in the engine speech table (`vox.cpp`). No code, trigger or INI plays it, according to the index, which also models the `Random_Pick` ranges.
- **Restored in this project already:**
  - The taunts: 22 copies in `Taunts\` (`TAUNTS.INI`), per changes_from_opents.md "Taunts\".
  - `00-N156`, which the Horde mode speaks (`horde.cpp:1034`, `Speak(VOX_00_N156)`).
  - The other lines are still unplayed. They count as covered all the same.
- **Covered:** cut_features.md **A9**, with mission lines also under **B11**.
- **Restore:** small per line: a `Speak()` hook, or a trigger action in a mission.

## Used after all (dropped from the abandoned list)

### ELECTRO1 (used)

The index listed `ELECTRO1.AUD` (SOUNDS, 10,596 B, 0.94 s), the `Report` of ART.INI `[ELECTRO]`, as unused. It is used:

- `infantry.cpp:472` (original, `dbfbfbfa`) creates `AnimTypes[ANIM_ELECT_DIE]` for `InfDeath=5` warheads (four in RULES.INI and two in FIRESTRM.INI) and for any infantry killed by a laser fence (`IsLaserFence`).
- `ANIM_ELECT_DIE` is enum value 1, and the second `[Animations]` entry is `3=ELECTRO`. `cell.cpp:3810` uses `ANIM_NAPALM3` (= entry 0, `TWLT100`) the same way.

The index README's claim that "the anim enum is never used by the code" is therefore wrong for these two entries. The animations lane should also treat `ELECTRO.SHP` as used. The extracted file stays in `ELECTRO1_DROPPED/` for reference.

### EXPNEW03 and KLAX1 (used; raised by the second check, never in the catalogue)

A scan of every `[SoundList]` name against all rules, art and map text found two more names with no `Report=` or key reference: EXPNEW03 and KLAX1. Both are played by map trigger actions "Play sound" (action 19, sound index = position in the `[SoundList]`): EXPNEW03 (index 35) by NOD1A.MAP (MAPS02.MIX, trigger 06E90D50), KLAX1 (index 161) by GDI5C.MAP (MAPS01.MIX, trigger 071D7F80). The index records these as `used`. Action 99 (play sound at waypoint) in three maps uses indexes 85 and 10, which are not in this catalogue. None of the 16 items here is the target of any action 19/98/99 in the 60 extracted map files.

## Corrections made in the second pass

- MOUSEON/MOUSEOFF, WRONG1, COREFIR1 and MOBEMP1 preview descriptions rewritten to match the waveforms (see items 10, 4, 7, 8).
- GUN11: added the YRPARITY_COMPLETE.INI reference (named, but resolves to no sound).
- "Dropped" section turned into "Used after all"; EXPNEW03 and KLAX1 recorded there as refuted candidates.
- Checked and found correct, no change: all 624 files exist, are non-empty, match the stored size and SHA-1; all 291 WAVs are 22,050 Hz mono; the FACBLD1 comment is on `[GACNST_D]` (the `;[PULSGRNL]` block above it is a separate commented block); DEDGIRL3 lists; the WDT number gaps (GDI 28 and 30, Nod 6, 14 and 34 are in no `[VoiceOvers]` list); no A9 speech name is reached by a map "Play speech" action (action 21) or by code other than `horde.cpp` (00-N156); no item named in cut_features.md, changes_from_opents.md or the audio docs.
- Previews opened and compared: EXPNEW, WDT, DEDMAN, FACBLD1, A9 sheet 1, MOBEMP1, MAPSEL, GUN11, WRONG1, COREFIR1 (10 of 17 item folders); no blank, mis-scaled or mis-assembled sheet found.

## Checked and not abandoned

- **Score-screen sounds.** `BARGRAPH`, `TYPE`, `WIPE`, `EMBLEM` and `TEXT1-3` (score.cpp:206-211 and 1285-1303, msfont.cpp, ownrdraw.cpp:1705) are used by the end-of-mission score screen.
- **Duplicates.** `22-N104/106/108` in E01VOX01 and `CHOICE1.AUD` in EXPAND01's GMENU are byte-identical shadowed copies of used files.
- **Music.** `INTRO.AUD` and `MAPS.AUD` in SCORES.MIX are identical copies of the LOCAL.MIX files that are played.

# Sound assignment tool

A local browser page for choosing which sounds each unit, structure and weapon plays: voice responses, voice sets,
engine and step loops, structure select sounds and weapon reports. It also covers features that take sounds but are not
rules objects (announcer lines, superweapons, UI and world sounds, ambient layers, animation sounds), see Features below.
It records the choices in `assignments.json` and never edits a game file. `apply_assignments.py` turns that file into INI changes, and changes nothing unless it is run
with `--write`.

## Start

Double-click `C:\Westwood\SUN\Assign sounds.bat`, or run

```
py -I assign_sounds.py [--port 8775] [--no-browser] [--out FILE] [--game-dir DIR] [--verbose]
```

The server listens on 127.0.0.1 only, from port 8775 (or the next port no other program holds on any address), and
opens the default browser. Close its
window or press Ctrl+C to stop it. It needs Python 3 and the pycryptodome package that the project's AUD tools use (the
system `py` has it); the stock sounds are unavailable without it and the page says so.

* `--out FILE` reads and writes another assignments file; used for testing.
* `--game-dir DIR` reads another game folder laid out like `C:\Westwood\SUN`.

## What it reads

| Source | Shown as |
| --- | --- |
| `rules.ini`, `firestrm.ini`, `YRPARITY.INI`, merged in that order | Items: the union of `[InfantryTypes]`, `[VehicleTypes]`, `[AircraftTypes]`, `[BuildingTypes]` of the three files; weapons named by `Primary`, `Secondary`, `Elite`, `EliteSecondary`, `OccupyWeapon`, `EliteOccupyWeapon`, `DeathWeapon`, plus any section with `Report=`. Side from `Owner=` (Special is listed as Forgotten, Neutral as Civilian); a weapon takes the side of the types that carry it, "Unused" when none does. |
| Same, `VoiceSelect`, `VoiceMove`, `VoiceAttack`, `VoiceFeedback`, `VoiceDie` | Select, Move, Attack, Fear (hurt), Death. The source line names the file the key comes from. |
| `SOUND.INI` (`TIBSUN.MIX` > `LOCAL.MIX`) and `SOUND01.INI` (`expand01.mix`) | The stock sound list. A loose `SOUND.INI` or `SOUND01.INI` in the game folder wins; the copies in `tools/mix/ini` are the last fallback. Its comments are the words shown under stock sounds. |
| `CHATTER.INI` | Voice sets slot: the voice sets of the first profile that names the type (per side for `E1@GDI`/`E1@Nod`), one chip per weight. Select, Move and Attack also list the voice sets' lines for that event (show/hide). |
| `SPATIAL.INI` `[Units]`, `[Walkers]`, `[Infantry]` | Engine / movement loop: the samples of the loop or step profile; start, stop, accent and idle samples under show/hide. |
| `SPATIAL.INI` `[WorldSwap]`, `[WorldLoop]` | Fire: what is heard for each `Report` (`REPORT@Weapon` before `REPORT`, else the stock report). Rapid-fire loop: the loop sample, and the shot sample over it. |
| `art.ini`, `rules.ini` sections, `SPATIAL.INI` profiles, `Speech\`, `OpenTS-src\code\vox.hh` and `vox.cpp` | Features, see below. |
| Sound keys on units and structures (`CrushSound`, `AuxSound1`, `AuxSound2`, `UndeploySound`, ...) | One extra slot per key that the type's rules section defines, named after the key. |
| `BUILDSEL.INI` | Structure select: `[Types]`, else the `[Classes]` entry of the class the engine picks (`Building_Class_Name` in `unitchatter.cpp`, rebuilt here from the rules keys). |

Libraries (right column; the first six and Speech are on by default, the Reference ones load when ticked):

| Library | Folder |
| --- | --- |
| Stock | `<NAME>.AUD` in `TIBSUN.MIX` > `SOUNDS.MIX` and `expand01.mix` > `SOUNDS01.MIX`, decoded on demand by `extract_ts_voices.py` |
| Chatter voice sets | `Chatter\<voice set>\` (words from `audio_library\renegade\chatter\mapping.csv`) |
| Ambient | `Ambient\` |
| New Sounds (Renegade) | `New Sounds (Renegade)\` |
| BuildingSounds | `BuildingSounds\` |
| audio_library/renegade | `modernization\audio_library\renegade\` without `chatter\` and `_preview\` |
| Speech (EVA and CABAL lines) | `Speech\EVA\`, `Speech\CABAL\` (the loose Definitive announcer lines; the backup and work folders are skipped). On by default. |
| Announcer line names | The engine's announcer table (`vox.hh`): a name such as `00-I156` and its words, for the superweapon Voice keys. Lines with a loose file in `Speech\EVA\` play; the original recordings are on the game disc, not in the installed archives, so the rest show a name and words only. Always loaded. |
| Reference Renegade sfx, voice; Tiberium Wars voice | `Reference\Voices\Renegade\sfx`, `...\Renegade\voice`, `Reference\Voices\CNC3\voice` (read only) |

IMA ADPCM WAVs (most Renegade files), which browsers cannot play, are decoded to PCM by the server. Lengths come from
the WAV headers and are cached in `_cache\library.json` by file size and time; the first listing of
`Reference Renegade voice` takes about 20 seconds.

## Features

The left list has a **Features** button: items that are not rules objects. Each is `feature:<ID>`. How each list was
found (everything read only):

| Group (count) | How it was found | Slot and what applying it does |
| --- | --- | --- |
| Announcer lines, six groups (118) | `OpenTS-src\code\vox.hh`: the `VoxType` enum from `VOX_EXTENDED_FIRST` on, each line with its table name and comment; `vox.cpp` `ExtendedNames[]` (cross-checked: the same 118 names) and `MissingLines[]` (one CABAL-only line, `VOX_DROP_PODS_READY`). Spoken words from `Speech\lines.csv`. `VOX_RETIRED_I701` is left out. The group (ready and superweapon, lost and under attack, build and production, captured and garrison, game modes and match, other) is a guess from the line's name. | Announcer line, EVA voice and CABAL voice: one WAV each, copied to `Speech\<voice>\<VOX_NAME>.wav`, which is where `vox.cpp` `Loose_Speech_Path` looks. The old file is kept in `_history\ini\speech\<stamp>\`. The WAV must be mono 16-bit PCM, under 2.85 s: the tool does not check or convert it. The original (stock) announcer lines have no loose file, so they are not listed. |
| Superweapons (13) | `[SuperWeaponTypes]` of the merged rules; keys from `suprtype.cpp` (`RechargeVoice`, `ChargingVoice`, `ImpatientVoice`, `SuspendVoice` take announcer line names; `LaunchSound`, `ArriveSound`, `EffectSound` take stock sound names). | Writes `YRPARITY.INI [<Section>] Key=` (the overlay the voice keys already use). One name per key; adding a sound replaces the one there. |
| Command and UI sounds, World sounds, Weather and ion storm, Crates (1 each) | `[AudioVisual]` and `[CrateRules]` reads in `rules.cpp` (lines 999 to 1108): Stop, Guard, Scatter, Deploy, Scold, Sell; Dig, Cloak, Crumble, Blowup, Chute; Lightning, IceCrackSounds; HealCrateSound. `ion.cpp` also plays `Thunder1` or `Thunder2` by name first (noted on the item, not editable here). | `YRPARITY.INI [AudioVisual] Key=` and `[CrateRules]`. Stock sound names only; a WAV is skipped with a note (it needs a `[WorldSwap]` entry for the stock sound it replaces). An emptied key is written as `<none>` (an unknown name plays nothing in the engine, `Get_VocType`). |
| Garrison (Definitive) (1) | `GarrisonEnterSound`, `GarrisonJoinSound`, `GarrisonLeaveSound` (`building.cpp` line 2029 to 2043) and `BuildingAbandonedSound`, all defined only in `YRPARITY.INI`. | As above. `SPATIAL.INI [WorldSwap] GATEUP1@GarrisonEnter` and the like replace the sample after the name is looked up, so the sound heard can differ from the name. |
| Animation sounds (43) | `art.ini` sections that have `Report`, `StartSound`, `BounceSound`, `ExpireSound` or `StopSound` (`animtype.cpp`, `vanimtype.cpp`). | `YRPARITY.INI [<Anim>] Key=`, which the engine merges over `art.ini` (header of `YRPARITY.INI`). |
| Ambient (103, five groups) | Every `SPATIAL.INI` section with a `Sample=` that is not an engine or start/stop profile (`Eng_*`, `Shot_*`) and is not named by `[Units]`, `[Walkers]` or `[Infantry]` (those are the Engine slot of the unit). Grouped by name: weather and ion storm, base and structures, environment, ground and surfaces, other. | Ambient sample: `SPATIAL.INI [<Profile>] Sample=`; WAVs outside `Ambient\` are copied there. Volume and the other keys of the profile are not re-levelled. Empty is not written. |

Extra slots on units and structures: any of `CrushSound`, `AuxSound1`, `AuxSound2`, `DeploySound`, `UndeploySound`, `CloakSound`,
`UncloakSound`, `EnterTransportSound`, `LeaveTransportSound`, `GateUpSound`, `GateDownSound`, `VoiceComment` that the type's merged
rules section sets (found in the engine reads of `techtype.cpp`, `objtype.cpp`, `builtype.cpp`, `infatype.cpp`; today `CrushSound` on
28 types, `AuxSound1` and `AuxSound2` on 6, `UndeploySound` on 1). A type that does not set the key has no slot for it.

Not covered, because nothing in the data lets a sound be chosen: the original announcer recordings, the hard-coded `Thunder1`
and `Thunder2`, mission-script speech (`VOX_33_N000` and the like), music (`THEME01.INI`) and the WDT voice-overs
(`WDTChoice.ini`, which have their own tools).

## Filters, export and links

* **Unassigned**: items with at least one slot that has no sound, today and in your edits. Many units are empty in Fear or Death by
  design, so use it with a kind button.
* **New in Definitive**: an item or key that comes from `YRPARITY.INI` or other Definitive data rather than `rules.ini` and
  `firestrm.ini`: a type or weapon listed or defined only in `YRPARITY.INI`; a slot whose key line is in `YRPARITY.INI` (shown as
  "[new in Definitive]" on the slot); all the loose announcer lines, the garrison sounds and the ambient layer. The per-unit
  `SPATIAL.INI`, `CHATTER.INI` and `BUILDSEL.INI` slots do not count: those files describe every unit.
* **Export** saves first when there are unsaved changes, then writes the INI lines `apply_assignments.py` would make, from the saved
  file, to `proposed_sound_changes_<yyyy-mm-dd>_<hhmmss>.ini` in the folder of the assignments file (this folder by default) and shows its
  path and text. Each setting has a `;   was:` line under it; copies and notes follow as comments. Nothing is applied.
* **Caption review** link at the top of the left column, and **Sound assignment** link in the caption tool's list column. Each tool
  leaves its address in `modernization\tools\_running\<name>.url` while it runs (default runs only, never a test run with `--out` or
  `--game-dir`) and removes it on exit, so the link follows the other tool to a later port; with the other tool stopped, the link shows
  "not running" and points at its usual port (8765 captions, 8775 sound).

## Page

Left: search, kind filter, "Edited only", "Hide done", grouped by side then kind. Click picks one item, Ctrl+click adds
or removes, Shift+click picks a range, "pick" picks a whole group.

Middle, one item: a done tick and a free note, then one card per slot. Click a chip to hear it, &times; to remove it.
Click a card to make it the target of the **+** buttons in the library, or drag a library row onto any card. "Play all"
plays the slot's sounds in turn, "Play one" a random one. An edited slot shows what it was. A unit lists its weapons
with what they fire today; a name opens the weapon.

Middle, several items: each card shows the sounds all of them share ("in all", &times; removes from all) and a row per
item. Anything added goes to every picked item that has the slot. "Use for all" copies one item's list to the rest.
"Play group" plays one random sound of each picked item in turn. In the game a box-selected group answers with one
voice: the first unit's.

Side labels: every unit and every Chatter sound or voice set carries a small label (GDI, Nod, Mutant, Civilian,
shared). A voice set's label is the `Side=` line of its section in `CHATTER.INI`, the faction table `build_chatter.py`
writes (`Civ` is shown as Civilian, and as Mutant for the `Forgotten_*` sets); a unit's label comes from its `Owner=`
(both sides is "shared"). Sounds that are not voice sets have no label. A chip outlined in red, with a warning under
the slot, is a pick that crosses sides: a GDI voice on a Nod unit or the reverse, or a GDI or Nod voice on a unit both
sides build where the INI route makes one profile for both owners, so the voice would also speak for the other side.
A voice set in the Voice sets slot of a type with a profile per side (`E1@GDI`, `E1@Nod`) is not marked: the apply
script writes it to its own side's profile. Saving is unchanged; the warning only marks the pick.

Right: search by name, words or folder; Chatter folders have "hear" (a few Select lines) and "set" (adds the whole voice
set to the Voice sets slot; adding it twice doubles its weight; a voice set can also be dragged by its folder row).

For a key that takes one name (a superweapon Voice key, `CrushSound` and so on), **+** replaces the name there instead of adding a second.

Keys: Ctrl+S save, Ctrl+Z / Ctrl+Y undo / redo, Esc stop the sound, Ctrl+F search items, Ctrl+L search the library.
"Preview INI changes" shows the `apply_assignments.py` output for the saved file.

## assignments.json

```json
{
 "format": "sun-sound-assignments/1",
 "saved": "2026-11-19T22:56:51",
 "items": {
  "type:E1": {"kind": "infantry", "name": "Light Infantry", "note": "...", "done": true,
   "slots": {"select": ["stock:15-I000", "chatter:GDI_Officer/m00pori_001in_gomg.wav"],
             "voicesets": ["voiceset:GDI_Officer", "voiceset:GDI_Officer", "voiceset:TW_GDI_Rifleman"]}},
  "weapon:MINIGUN": {"kind": "weapon", "name": "Minigun", "note": "", "done": false,
   "slots": {"fire": ["ambient:rifle_fire.wav"]}}
 }
}
```

A slot holds the full chosen list and is present only when it differs from what the game plays now. A reference is
`<library>:<path inside it>` (`stock:<NAME>` for a stock sound, `voiceset:<name>` for a voice set); a repeated entry is a
weight. Item keys are `type:<ID>`, `weapon:<ID>` and `feature:<ID>`, upper case. Slots: `select move attack fear death voicesets engine
bselect fire loop ambient announce announce_cabal`, and `k:<Key>` for one rules key (`k:CrushSound`, `k:RechargeVoice`). Library roots
`speech` (a file under `Speech\`) and `vox` (`vox:<table name>`, an announcer line name) join the reference list. Files saved before these
additions load unchanged.

Saving needs the per-run token the server puts in the page (`X-Assign-Token`), refuses a file that changed on disk since
the page read it, and checks every key and reference. Before overwriting, it copies the old file to
`_history\assignments.<yyyymmdd-hhmmss>.json`, at most once every 10 minutes of a run. The server writes nothing else
except `_cache\library.json`, the dated `proposed_sound_changes_*.ini` files of Export and its address file in `modernization\tools\_running\`, and answers only requests whose `Host` (and `Origin`, when sent) is 127.0.0.1 or localhost.

## apply_assignments.py

```
py -I apply_assignments.py [--in assignments.json] [--only type:E1 weapon:MINIGUN ...] [--game-dir DIR] [--write]
```

Prints each INI line it would set or remove (with the line it replaces), each new section, each sample it would copy
and notes. With `--write` it first copies each INI file it changes to `_history\ini\<file>.<stamp>`, then copies the
samples and edits the INI lines in place, leaving every other line as it was.

| Slot | Change |
| --- | --- |
| Select, Move, Attack, Fear, Death | Stock names go to `YRPARITY.INI [TYPE] VoiceSelect=` (etc.); an empty list writes `<none>`. WAV files in Select, Move or Attack go to a voice set `User_<TYPE>` in `CHATTER.INI` (files copied to `Chatter\User_<TYPE>\`); its events with no chosen WAV get the current stock lines, decoded to WAV, so the engine's select/move/attack check passes. WAV files in Fear or Death are skipped: those keys take stock names only. |
| Voice sets | Type with a profile per side (`E1@GDI`, `E1@Nod`): the GDI sets of the list go to `VoiceSets=` of the GDI profile and the Nod sets to the Nod profile; no other line changes. Any other type: a profile `User_<TYPE>` (`Units=TYPE`, the other keys copied from its current profile) put first in `[Profiles]`. Held, with a note and nothing written: a set that is not in `[VoiceSets]`, a GDI set on a Nod type or the reverse, and a list on a shared type that cannot be split (no profile per side, a profile that also serves other types, a set of neither side in the list, or no set for one side). |
| Engine / movement loop | A profile `User_Eng_<TYPE>` copied from the current one with the new `Sample=`, added to `[Profiles]` and named in the type's `[Units]`, `[Walkers]` or `[Infantry]` line. Volume is not re-levelled. |
| Structure select | `BUILDSEL.INI [Types] TYPE=<sample>` (first file; copied into `BuildingSounds\` when it is elsewhere). |
| Fire | `SPATIAL.INI [WorldSwap] REPORT@Weapon=level,samples` for every report of the weapon; WAVs from outside `Ambient\` are copied there. Level as `gen_spatial_ini.py` sets it, from `trims.tsv`; without a row the old level is kept and a note says so. |
| Rapid-fire loop | `[WorldLoop] REPORT@Weapon=level,loop,frames[,shot,level]`, keeping the frames and shot fields. |
| Sound keys (`k:<Key>`) | `YRPARITY.INI [section] Key=` (see Features). Entries of the wrong kind are skipped with a note. |
| Ambient sample | `SPATIAL.INI [Profile] Sample=` (see Features). |
| Announcer line | WAV copied to `Speech\EVA\` or `Speech\CABAL\`; the file it replaces is kept in `_history\ini\speech\`. |

Limits:

* `SPATIAL.INI`, `CHATTER.INI` and `BUILDSEL.INI` are written by `gen_spatial_ini.py`, `build_chatter.py` and
  `build_buildsel.py`. A rerun of one of them drops these edits, and `build_chatter.py` also deletes `Chatter\User_*`
  WAVs, unless the generator's table gets the same change. The script says so whenever it touches one of them.
* `YRPARITY.INI` voice lists are rules data: every player of a multiplayer game needs the same file.
* WAV files in Select, Move or Attack of an item with per-side profiles (`E1@GDI`, `E1@Nod`) still make one profile
  `User_<TYPE>` for both sides.

## Tested

Features added 2026-11-26 (no browser, no sound played): over HTTP on a spare port with `--out` in a scratch folder (the old
`assignments.json` copied in, and it loaded): `/api/items` (630 items: 348 as before, 282 features), `/api/library/vox` and `speech`,
`/api/audio` of a `vox` name with a loose file (200, 60 KB WAV), of one without (404) and of a `speech` file, `/api/links`, a save with
feature, superweapon, ambient, announcer, garrison and `CrushSound` entries, unknown slot (422) and bad root (422), save and export
without the token (403), the export file and `/api/preview`. `apply_assignments.py --write` was run only on a scratch copy of the rules,
SPATIAL.INI, YRPARITY.INI, `art.ini`, `Speech\` and the engine's `vox` files: the INI lines landed where the preview said, the Speech file
was replaced and its old copy kept. The page script was run under Node with a stubbed DOM against the live server: list, filters, editor
for features, a multi-pick, `+` onto a Voice key (refused for a stock sound, accepted for a line name), onto an announcer slot (refused for
a stock sound).

Without a browser, on a spare port with `--out` in a scratch folder: the page (token present), `/api/items` (349
items), every library listing, a stock sound (`15-I000`, 1.02 s) and an IMA ADPCM WAV decoded (within 63 of 32767 of
ffmpeg's decode), path traversal and a foreign `Host` refused, a save with the token, refused without it (403), with a
stale revision (409) and with an unknown slot (422), and the preview. `apply_assignments.py --write` was run only on a
scratch copy of the game files; a second run reported no change.

In a browser (Chromium, 2026-11-19), with `--out` in a scratch folder: the three columns fill (349 items, all nine
libraries); item and library search; one item's slots; chips, library rows and voice set chips play (stock, plain WAV and
IMA ADPCM WAV from every library, checked on the audio element); **+**, drag of a row and of a voice set folder, &times;,
Play all / Play one / Play group, several items with "Use for all", "in all" &times; and "set"; the note and Done tick;
undo / redo; save with the button and with Ctrl+S while typing in the note; reload keeps everything; Preview INI changes.
The launcher started from a folder with a space in its name and skipped ports held by other programs. Fixed on the way:
a note typed and saved with Ctrl+S was dropped and the box emptied; typing in the library search within 150 ms of the
item search left the item list unfiltered; a voice set chip did not light up while its line played; a "Play all" gap
could skip the first sound of a list started during it; undoing back to the saved state still counted as unsaved; and on
Windows the server took port 8775 even while another program listened there on all addresses.

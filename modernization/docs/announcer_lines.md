# Announcer lines (Definitive Edition)

New EVA and CABAL lines for events that the original game announces only by text, by a
generic line, or not at all. The recordings are synthetic (OmniVoice, made at the user's request;
see `C:\Westwood\SUN\Speech\README.md` and `definitive_credits.md`). Four are the user's own
OmniVoice Studio clips: EVA and CABAL `VOX_STRUCTURE_GARRISONED`, CABAL `VOX_STRUCTURE_ABANDONED`
and EVA `VOX_KOTH_KING_OF_THE_HILL`. The wording follows the second voice pass
(`_triage/voice-lines-pass2.csv`): literal, and the same words for both voices. Built, not run.

## File convention

- `Speech\EVA\<VOX_ID>.wav` and `Speech\CABAL\<VOX_ID>.wav` under the game folder, named by
  the enum name (for example `Speech\CABAL\VOX_DROP_PODS_READY.wav`).
- Format: RIFF WAVE, PCM, mono or stereo, 8 or 16 bit, 4000 to 65535 Hz. The generated files
  are mono 16-bit 22050 Hz (the rate of the original speech), which needs no conversion; the
  engine wraps the PCM in an uncompressed AUD header in memory and plays it through the normal
  speech path (`Audio.Play_Sample`). Nothing is converted on disk.
- Size limit: header plus PCM must fit the 126,000-byte speech buffer (`SPEECH_BUFFER_SIZE`),
  which is 2.85 s of mono 16-bit 22050 Hz. A longer file is refused with a debug log line and
  the line stays silent. All 133 current files (66 EVA, 67 CABAL, pass 2) fit; the longest
  is 2.70 s (118,938 bytes of PCM). The t22 lines run up to 2.83 s (EVA `VOX_ION_STORM_ACTIVE`,
  124,682 bytes with the header) and fit.
- `Speech\lines.csv` lists every file with its text, status, duration, tool and settings.

## How the engine picks and plays a line

- Voice: `Prep_Speech_For_Side` calls `Set_Speech_Voice`; Nod uses `Speech\CABAL`, every other
  side `Speech\EVA`, the same choice that mounts the side's original speech archive. The WDT tour
  screen speaks with the voice of the last battle's side.
- New ids (`VOX_EXTENDED_FIRST` and up, stems `00-I600` to `00-I717` in `Speech[]`): the AUD of
  the stem is tried first (none exists), then the loose WAV. A Speak call for a new id is dropped
  at once when the option is off, the file for the mounted voice does not exist (looked up once
  per scenario and cached), or the same id was queued in the last 10 seconds.
- Original ids: the AUD in the archives always wins. A loose file is used only for an original
  line listed in `MissingLines` in `vox.cpp` for that voice, and only when the archive does not
  have it. The list holds one entry: CABAL `VOX_DROP_PODS_READY` (`00-I506`, missing from
  `E01VOX02.MIX`).
- Queue: one slot, as before. A queued new line gives way to an original line that arrives before
  it starts; a new line never replaces a queued original and never interrupts a playing one.
  `VOX_KOTH_VICTORY` and `VOX_KOTH_DEFEAT` stand in for the original victory and defeat lines, so
  they queue as an original line does (`Yields_In_Queue` in `speechqueue.h`). So do the rival
  superweapon warnings (`VOX_ENEMY_*_CHARGING`, `_READY`, `_LAUNCHED`, drop pods, firestorm) and
  `VOX_ACHIEVEMENT_UNLOCKED` (`Is_Priority_Extended`, 26.12.13): each is spoken once for an event that
  does not repeat, and giving way to routine lines lost them.
- Where the event had an original generic line, the call site uses `Extended_Voice_Or(new,
  original)`: the new line when its file exists, the option is on and its 10-second repeat delay
  has run out, the original otherwise (so a second event inside the delay still gets the original).
- A missing, unreadable or oversize file means the line is not spoken; nothing else changes.
  There is no fallback to the other announcer's file.
- Ruleset: the ids from `VOX_DEFINITIVE_ONLY_FIRST` (`VOX_ENEMY_UNITS_DETECTED`, stem `00-I666`)
  on count as absent unless `Rulesets::Is_Definitive()` (the campaign counts as Definitive). One
  test in `Is_Extended_Voice_Present` covers `Speak`, `Is_Extended_Voice_Ready` and
  `Extended_Voice_Or`, so in a Classic or CnCNet match these lines are silent and every call that
  has an original line plays the original. The 66 lines from `00-I600` to `00-I665` have no
  ruleset test.
- Captions: `Captions\en\speech.csv` holds the text of every stem, per voice. It is rebuilt from
  `Speech\lines.csv` and the `Speech[]` table by
  `modernization/tools/audio/captions/build_speech_captions.py`; rerun it after a line's wording
  or id changes.
- All calls are presentation only: `Speak` reads no simulation state it writes, and no call site
  changes game state for it.

## Option

Audio page, group VOICES: "New announcer lines" (`Options.IsExtendedAnnouncer`, SUN.INI
`[Audio] ExtendedAnnouncer=`, default on). Off plays only the original lines, exactly as before
(including no CABAL drop pods line).

## Lines wired

| Id | Trigger | Who hears it | Replaces |
|---|---|---|---|
| VOX_KOTH_HILL_CAPTURED | `hud.cpp Update_Hill`: "TAKES THE HILL" callout, holder is the player or an ally | Local player (not observers) | - |
| VOX_KOTH_HILL_ENEMY | same callout, holder is an enemy | Local player (not observers) | - |
| VOX_KOTH_HILL_CONTESTED | "HILL CONTESTED - TIMERS PAUSED" callout | Everyone with the tracker | - |
| VOX_TIME_30_SEC, VOX_TIME_10_SEC | the 0:30 and 0:10 remaining callouts | Everyone with the tracker | - |
| VOX_SURV_RESPAWN | `gamemode.cpp Survivor_AI`, "is back in the fight" for the local house | Local player | - |
| VOX_SURV_FINAL_KILL | a house's kills reach one below the kill limit | Everyone (the kill line is public) | - |
| VOX_SIEGE_TRUCE_START / _1MIN / _OVER | `Truce_AI`, the three truce messages | Everyone | - |
| VOX_MODE_UNHOLY | `GameModes::AI`, frame 2 of a DualFaction match | Local player | - |
| VOX_OBSERVER_JOIN | frame 2, local player is an observer | Observer | - |
| VOX_WDT_CAPITAL_SIEGE | frame 2 of a tour battle on a `Capital=yes` territory | Local player | - |
| VOX_WDT_STRIKE_FORCE | frame 2 of a tour battle on an `AllowMCV=no` territory | Local player | - |
| VOX_WDT_TERRITORY_WON / _LOST | `WDT_Note_Outcome` stores it; the tour screen speaks it on its next tick | Local player | - |
| VOX_WDT_CONTINENT_WON | as above, a win that leaves no contested territory on that continent | Local player | - |
| VOX_DROP_WAVE_INBOUND | `Dispatch_Wave`, "Dropship wave N inbound" | Local player | VOX_REINFORCEMENTS |
| VOX_DROP_ZONE_CAPTURED / _ENEMY | `Drop_Zones_AI`, "holds drop zone" (own team / other team) | Local player (not observers) | - |
| VOX_DROP_ZONE_CONTESTED | "Drop zone X is contested" | Everyone | - |
| VOX_DROP_WAVE_DELAYED | `hud.cpp Update_Drop`, readout turns to "READY - NEEDS CREDITS" | Local player | - |
| VOX_DROP_BAY_LOST | `BuildingClass::Death_Announcement` for the Orbital Drop bay type (see "Structure losses") | Owner | - |
| VOX_DERRICK_CAPTURED | `BuildingClass::Captured`, a `TSPIKE` taken by the player | Capturer | VOX_BUILDING_CAPTURED |
| VOX_SPY_RADAR_OFFLINE / _POWER_SABOTAGED / _FUNDS_STOLEN | `infantry.cpp` spy entry with SpyEffects, by building (radar, power plant, or credits taken) | Victim | VOX_BUILDING_INFILTRATED |
| VOX_ENEMY_ION_READY / _CLUSTER_READY / _CHEM_READY / _EMP_READY | `hud.cpp Update_Watch`, "<house> <weapon> READY" | Players the watch line reaches | VOX_INCOMING_TRANSMISSION |
| VOX_ENEMY_ION_LAUNCHED, _FIRESTORM_ACTIVE, _HUNTER_LAUNCHED, _DROPPODS_INCOMING | `SuperClass::Place` | Rivals of the firing house and observers, like the original missile launch warning (no text line exists) | - |
| VOX_HUNTER_SEEKER_READY | `SuperClass::AI` / `Forced_Charge` when the weapon's `RechargeVoice=` is empty and its type is HunterSeeker | Owner | - |
| VOX_BEACON_PLACED | `beacon.cpp`, "<house> placed a beacon" | Allies and observers who see the beacon | - |
| VOX_UPGRADE_NO_SLOT | `sidebar.cpp SelectClass::Action`, click on an upgrade with no free slot | Local player | VOX_NO_FACTORY |
| VOX_CHEAT_UNRATED | `cheats.cpp Show_Change`, "Cheats were used: this match is unrated." | Local player | - |
| VOX_DROP_PODS_READY (CABAL) | the original `RechargeVoice=00-I506` | Owner | - (fills the missing CABAL file) |
| VOX_KOTH_KING_OF_THE_HILL | `GameModes::AI`, frame 2 of a King of the Hill match (after the observer and tour lines, before the DualFaction line) | Local player (not observers) | - |
| VOX_CRATE_VETERAN | also `TechnoClass::Record_The_Kill`, when a kill raises the player's unit to veteran or elite | Owner | - |
| VOX_BASE_DEFENSES_UNDER_ATTACK | `HouseClass::Attacked`, the attacked structure is `IsBaseDefense=yes` or has a weapon; same radar event and `SpeakAttackDelay` | Owner | VOX_BASE_UNDER_ATTACK |
| VOX_POWER_RESTORED | `HouseClass::AI`, power back to full after the low power warning was spoken (once per warning) | Local player | - |
| VOX_HARVESTER_LOST / _MCV_LOST / _ENGINEER_LOST | `FootClass::Death_Announcement`: a harvester (`Harvester=yes`), a base unit (`Rule->Is_Base_Unit`), an engineer | Owner | VOX_UNIT_LOST |

### Lines added in h22 (Definitive ruleset only)

Stems `00-I666` to `00-I714`, in this order. "10 s" is the repeat delay every new id has. None
of these calls changes game state or draws a random number; each tests the local player
(`PlayerPtr`) only to decide who hears it.

| Id | Trigger | Who hears it | Rate | Replaces |
|---|---|---|---|---|
| VOX_ENEMY_UNITS_DETECTED | `AnnounceWatch::Sensor_AI`, an entrant that is neither cloaked nor underground | Local player, not observers | 45 s | - |
| VOX_ENEMY_SPOTTED | `AnnounceWatch::Light_Caught` | Owner of the light tower | 30 s | - |
| VOX_ENEMY_TECH_CAPTURED | Unused since 0.2.23: an enemy's capture of a structure that was not the player's is not announced. The id, stem and files stay so later stems do not shift. | - | - | - |
| VOX_KOTH_HILL_LOST | `hud.cpp Update_Hill`, "HILL ABANDONED" callout, the last holder was the player's team | Local player, not observers | on a holder change; 10 s | - |
| VOX_KOTH_VICTORY / VOX_KOTH_DEFEAT | `Match_End_Voice` (`matchresult.cpp`), used by `Flag_To_Win`, `Flag_To_Lose`, `MPlayer_Defeated` and `Match_Announce_End` when `GameModes::Hill_Won_By_Hold()` | Winners / losers | latched per ending, so a second call cannot swap it for the original | VOX_YOU_ARE_VICTORIOUS / VOX_YOU_HAVE_LOST |
| VOX_SURV_START, VOX_MEGA_START, VOX_MODE_LANDRUSH, VOX_MODE_MEATGRINDER, VOX_MODE_DUEL, VOX_MODE_TEAM_ALLIANCE, VOX_MODE_FFA | `GameModes::AI` frame-2 opening line, after the Unholy Alliance branch, in this order: `SoleSurvivor`, `DerrickEconomy`, `Start=Cluster`, then mode ids `MeatGrinder`, `Duel`, `TeamAlliance`, `FreeForAll` | Local player, not observers | once | - |
| VOX_SURV_ENEMY_RESPAWN | `Survivor_AI`, "is back in the fight" for a house that is not the player's ally | Local player, not observers | 10 s | - |
| VOX_SURV_CHAMPION | `Survivor_AI`, kill limit reached | Everyone | once | - |
| VOX_CRATE_DARKNESS | `Goodie_Check`, `CRATE_DARKNESS` | Owner of the opening unit | 10 s | - |
| VOX_CRATE_TRAP | `Goodie_Check`, `CRATE_GAS`, `CRATE_EXPLOSION`, `CRATE_NAPALM`, spoken before the damage | Owner of the opening unit | 10 s | - |
| VOX_DERRICK_UNDER_ATTACK | `Announce_Structure_Attacked`, a `TSPIKE` | Owner | `SpeakDelay` minutes, then 10 s | VOX_TECH_UNDER_ATTACK |
| VOX_DERRICK_LOST | `Structure_Lost_Line`, a `TSPIKE` taken or destroyed | Owner | 10 s | VOX_TECH_LOST / VOX_TECH_DESTROYED |
| VOX_ENEMY_ION_CHARGING / _CLUSTER_ / _CHEM_ / _EMP_CHARGING | `SuperClass::Enable`, the weapon becomes present after frame 2, not a one-time weapon | Rivals and observers (`Speak_To_Rivals`) | once each time the weapon becomes present; 10 s | - |
| VOX_ENEMY_EMP_LAUNCHED | `SuperClass::Place`, `SUPER_EM_PULSE`, a launch site was found | Rivals and observers | 10 s | - |
| VOX_ENEMY_FIRESTORM_READY | `hud.cpp Update_Watch`, a Firestorm turns READY | Players the watch line reaches | 10 s | VOX_INCOMING_TRANSMISSION |
| VOX_BEACON_UPDATED | `Beacon_Execute_Event`, `BEACON_TEXT`, a label completes more than 5 s after the beacon was placed | Allies and observers who see it, not the placer | 10 s | - |
| VOX_BEACON_REMOVED | `Beacon_Execute_Event`, `BEACON_REMOVE`, "removed a beacon" | Allies and observers who saw it | 10 s | - |
| VOX_OBSERVER_MATCH_END | `Match_Announce_End`, observer branch | Observer | once | - |
| VOX_WDT_CONTINENT_LOST | `WDT_Note_Outcome`, a loss that leaves the player's side no territory on that continent; spoken by the tour screen | Local player | once | VOX_WDT_TERRITORY_LOST |
| VOX_WDT_TOUR_WON | `WdtScreenClass::Tick`, a win line while no territory is contested over the whole tour | Local player | once | VOX_WDT_CONTINENT_WON / _TERRITORY_WON |
| VOX_UPGRADE_INSTALLED | `BuildingClass::Unlimbo`, upgrade branch, not during scenario load | Owner | 10 s | - |
| VOX_TRANSMISSION_ABORTED | the player's skip: Escape over a running network game (`Hud_Input`) and the skip in the solo transmission loop | Local player | once per transmission | - |
| VOX_TRANSMISSION_ENDED | `Tx_Step`, the last queued movie finished by itself | Local player | once per transmission | - |
| VOX_BUILDING_QUEUE_FULL | `SelectClass::Action`, structure queue full, only with `RuleGate::Structure_Queue()` | Local player | per click; 10 s | VOX_NO_FACTORY |
| VOX_CANNOT_SELL | `DisplayClass::Mouse_Left_Release`, `ACTION_NO_SELL` in sell mode over an object the player owns | Local player | per click; 10 s | - |
| VOX_RETIRED_I701 | never spoken: the slot of a retired line, kept so the later ids do not move (`00-I701`, no file ships) | - | - | - |
| VOX_ACHIEVEMENT_UNLOCKED | `Update_Achievement_Toast`, a notice that starts more than 1 s after the previous notice's gap ended | Local player | one per run of notices; 10 s | - |
| VOX_DROP_NO_BAY_NO_ZONE | `hud.cpp Update_Drop`, the player turns to no bay and no zone held (the first pass only records) | Local player, not observers | on the change; 10 s | - |
| VOX_DROP_LZ_SET | `GameModes::Drop_Set_LZ`, a legal landing zone stored for the player | Local player | 10 s | - |
| VOX_SPY_FUNDS_ACQUIRED | `infantry.cpp` spy entry, with `SpyEffects` and credits taken; the spy owner's line is now spoken after `Spied_By` | Spy's owner | 10 s | VOX_BUILDING_INFILTRATED |
| VOX_HORDE_APPROACHING | Horde level start, when the archives lack `VOX_00_N156` (`Is_Original_Voice_Present`) | Every player on the machine | once per level | VOX_00_N156 is preferred when present |
| VOX_HORDE_LEVEL_CLEARED | `Level_Cleared`, rest branch, on a level that did not raise the tech level | Every player on the machine | once per level | - |
| VOX_HORDE_TECH_UP | `Set_Tech`, the tech level rose | Every player on the machine | once per step | VOX_NEW_CONSTRUCT |
| VOX_SUDDEN_DEATH | `Arena_Decide` and `Timed_AI`, sudden death starts | Everyone | once per match | - |
| VOX_TIME_EXPIRED | `Arena_Decide` and `Timed_AI`, a winner at time up without sudden death | Everyone | once per match | - |
| VOX_TACITUS_FRAGMENT_LOST | Tacitus `Drop` and a completed raid, the owner on the player's team | Local player's team | 10 s | - |
| VOX_TACITUS_FRAGMENT_RECOVERED | Tacitus `Store`, the owner on the player's team | Local player's team | 10 s | - |
| VOX_TACITUS_BASE_RAIDED | Tacitus `Stores`, a raider latches on a store of the player's team | Local player's team | 30 s | - |
| VOX_TACITUS_ENEMY_DECODING | Tacitus `Decode`, another team starts decoding | Players not on that team, not observers | once per decode start | - |

Not wired, and given no id: `VOX_WDT_FRONT_ADVANCED` (no event apart from "Territory secured"),
`VOX_CHAT_MESSAGE` (would speak on every chat line), `VOX_BEACON_DISARMED` (no such event).

`VOX_CRATE_VETERAN` and `VOX_CRATE_CLOAK` are spoken in `CellClass::Goodie_Check` when the
player's unit opens the crate. `VOX_CRATE_INVULN` has an id and files but no trigger: the
invulnerability crate does nothing in the engine.

### Lines added in t22 (Definitive ruleset only)

Stems `00-I715` to `00-I717`, after `VOX_DEFINITIVE_ONLY_FIRST`, so silent on Classic and CnCNet. Files and
how they were made: `_triage/done/t22-voice.md`; wiring: `_triage/done/u22-ion-storm.md`. Every call is a
`Speak`; none changes game state. The storm calls run inside `Ion_Storm_Begin` and `Ion_Storm_End`, which
every machine runs on the same frame, so each player and observer hears the line once on their own machine.

| Id | Trigger | Who hears it | Rate | Replaces |
|---|---|---|---|---|
| VOX_RALLY_POINT_SET | `BuildingClass::Active_Click_With`, both `ACTION_RALLY_TO_POINT` branches, when `Assign_Rally_Point` submits the rally event (the construction yard's own-centre fallback does not count) | Owner, at the click (`House == PlayerPtr`); never another player or a computer house | one per click however many factories are selected; 10 s | - |
| VOX_ION_STORM_ACTIVE | `IonStormClass::Ion_Storm_Begin`, the storm breaks, beside "Warning: Ion Storm here!"; `RuleGate::Ion_Storm_Rules()` (not the campaign), not during scenario load | Every player and observer | once per storm; 10 s | - (neither voice has an original line for the break) |
| VOX_ION_STORM_CLEAR | `IonStormClass::Ion_Storm_End`, with the message "Ion Storm abating: aircraft and radar restored."; `Ion_Storm_Rules()`, not when a scenario is cleared | Every player and observer | once per storm; 10 s | - |

The warning before a storm is the original `VOX_ION_STORM_APPROACHING` (`00-I176`, both voices), unchanged.
Since y22 the weather cycle raises a gameplay storm in a skirmish or network match only with the lobby's "Ion
storms" on (`weather_audit.md`); the regular storm in its place says nothing. Scripted storms speak as before.
The all-clear is the new line in both voices; EVA's original "Ion storm abating" (`00-N070`, which CABAL
lacks) is not used, so both sides hear the same words. `VOX_ION_STORM_CLEAR` shows no caption, as the
message prints in the same tick (`Caption_Voice`); `VOX_ION_STORM_ACTIVE` does, as it says more than the
message.

### Captures and garrisons

`BuildingClass::Captured` speaks when the local player is the new or the old owner, as the
original "Building captured" did; `Capture_Voice` picks the line, each with that original line
as the fallback.

| The local player | Structure | Line |
|---|---|---|
| takes it | garrison type (`CanBeOccupied=yes`): soldiers enter a neutral building, or an occupier-assaulter clears an enemy garrison | VOX_STRUCTURE_GARRISONED |
| takes it | `TSPIKE` | VOX_DERRICK_CAPTURED |
| takes it | tech structure: hospital (`Hospital=yes`, CAHOSP, HOSP), armory (`Armory=yes` or `GrantsVeterancy=`), mech bay (ABAN16, CITY19, CAMACH; Definitive ruleset only, as the mech bay effect), mutant hovel (CA0008), Civilian Array (CAARAY, where the threat sensor message prints) | VOX_HOSPITAL_CAPTURED, _ARMORY_, _MECH_BAY_, _MUTANT_HOVEL_, _ARRAY_CAPTURED, else VOX_TECH_CAPTURED |
| takes it | any other `TechBuilding=yes` type | VOX_TECH_CAPTURED |
| loses it | garrison emptied by the owner's evacuate order or the red-health auto-evacuate (reverts to neutral) | VOX_STRUCTURE_ABANDONED |
| loses it | garrison cleared by an enemy assaulter (reverts to neutral or to the assaulter's house) | VOX_GARRISON_LOST |
| loses it to another house | construction yard, war factory, refinery | VOX_CONYARD_LOST, VOX_WAR_FACTORY_LOST, VOX_REFINERY_LOST |
| loses it to another house | tech structure | VOX_TECH_LOST |
| loses it to another house | anything else | VOX_OUR_BUILDING_CAPTURED |
| loses it to another house | the house has one structure left | VOX_LAST_STRUCTURE (takes priority) |

A capture that does not involve the local player is not announced: no line, no message, no
caption, no radar event. That covers an enemy taking a neutral tech structure and an enemy taking
an enemy's or an ally's structure (until 0.2.22 the tech structure cases printed "Enemy captured
<name>." and spoke VOX_ENEMY_TECH_CAPTURED). The structure's colour, flag and radar dot still change.

### Structure losses

The original game never announced the player's destroyed structures: `BuildingClass::Death_Announcement`
existed but nothing called it. `BuildingClass::Take_Damage` now calls it when a structure is
destroyed with a known attacker, and it speaks only a new line, never the original
`VOX_STRUCTURE_DESTROYED` (whose recording says "GDI structure destroyed"): the Orbital Drop bay
(VOX_DROP_BAY_LOST), a garrison the player holds (VOX_GARRISON_LOST), construction yard, war
factory, refinery (the three `_LOST` lines), a tech structure (VOX_TECH_DESTROYED), and
VOX_LAST_STRUCTURE in place of any of them when one structure is left. With the option off or no
file, a destroyed structure stays silent, as before.

"One structure remaining" counts the owner's other structures that are active, not
`Insignificant=yes` and not counted as vehicles, the same set the short-game defeat check counts
(`CurBuildings`), so walls, tech structures and garrisons never count and never trigger it.

### Under attack

Garrison and tech structure types are `Insignificant=yes`, so `HouseClass::Attacked` never sees
them. `BuildingClass::Take_Damage` calls `Announce_Structure_Attacked` for them instead: an
enemy hit on a garrison the player holds with soldiers inside speaks VOX_GARRISON_UNDER_ATTACK,
on a player-owned `TechBuilding=yes` structure VOX_TECH_UNDER_ATTACK. Each line has its own
delay of `[AudioVisual] SpeakDelay` minutes (2) of real time, as the base attack line does, on
top of the 10-second repeat delay. No radar event is added.

### Watch announcements (A12)

`announcewatch.cpp`, presentation only, local player only (not observers), only with the "New announcer lines"
option on. Each prints a message line; each kind waits a fixed real time before it speaks again.

| Event | Message | Line | Delay |
|---|---|---|---|
| An enemy unit (vehicle, soldier or aircraft of a non-allied, non-civilian house) enters `CloakRadiusInCells` of a powered sensor array of the player's (scanned every 15 frames) | "Enemy units in sensor range." | VOX_CLOAKED_DETECTED when an entrant is cloaked, VOX_SUBTERRANEAN_DETECTED when one is underground, else none | 45 s |
| A light tower of the player's starts following an enemy (`BuildingLightClass::AI`) | "Light tower has caught an enemy." | none | 30 s |

The rows that speak no original line now speak VOX_ENEMY_UNITS_DETECTED (ordinary entrants) and
VOX_ENEMY_SPOTTED on the Definitive ruleset (see "Lines added in h22"). A third watch, an enemy
capturing a tech structure that was not the player's, was removed in 0.2.23 (see "Captures and garrisons").

## Not added

- The master list's `nice` rows: no files were generated.
- No line for an ally's garrison or tech structure: the original "Our ally is under attack" only
  covers significant structures, and none was asked for.
- Original lines already cover "Our ally is under attack", "Base defenses offline", "Reinforcements
  have arrived", "Building infiltrated" and "Primary building selected"; nothing was added for them.
- No line for the oil derrick (CAOIILD) or the machine shop (CAMACH): neither has a rules entry,
  so neither appears in a game.

## Add or redo a line

1. Redo the recording with the voicegen scripts (`modernization/tools/audio/voicegen`, steps in
   `Speech\README.md`); the file keeps its name and the game picks it up at the next scenario.
2. New id: append it to `VoxType` in `vox.hh` before `VOX_COUNT` (next stem `00-I718`), add the
   stem to `Speech[]` and the name to `ExtendedNames[]` in `vox.cpp` in the same order (a
   static_assert checks the count), then call `Speak(VOX_...)` next to the event's text message,
   or `Speak(Extended_Voice_Or(VOX_..., original))` where the event already had a generic line.
3. An original line missing for one voice: add it to `MissingLines` in `vox.cpp`.
4. Add the row to `Speech\lines.csv` and the table above, then rebuild the captions table
   (`build_speech_captions.py`).

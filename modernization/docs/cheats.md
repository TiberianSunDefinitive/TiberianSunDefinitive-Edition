# Cheats (skirmish and campaign)

Five cheats for single-player play, set in the options screen. A match in which any of them was on is unrated.

User request (verbatim): "Add cheats in menu options: None of these are to work in MP settings, just Skirmish and
campaign where you can't get rated if you use them, can use if you turn them off. Flag saves with cheats on.
God mode: units and buildings invulnerable. Moneybags: Infinite credits. Social Engineering: all build technology
available. Manifest Destiny: Infinite Super weapons. I can see everything: No shroud in campaign." Later: "Social
engineering: to clarify, behaves like maxed out tech level in unholy alliance."

Status: built, not run.

## The rows

Options screen, GAME page, right column: group `CHT · CHEATS`, five toggles with a one-line description each, all
off by default. They can be changed only in the options screen opened from the main menu. The in-game settings screen
(the same `OptionsScreenClass`, `InGame` set) shows the rows read only, with the running match's cheats
(`Cheats::Is_On(PlayerPtr, ...)`), not the options' choice.

| Row | SUN.INI `[Cheats]` key | Default | Bit (`CheatType`, `cheats.h`) |
|---|---|---|---|
| God mode | `GodMode=` | `no` | `CHEAT_GOD_MODE` |
| Moneybags | `Moneybags=` | `no` | `CHEAT_MONEYBAGS` |
| Social Engineering | `SocialEngineering=` | `no` | `CHEAT_SOCIAL_ENGINEERING` |
| Manifest Destiny | `ManifestDestiny=` | `no` | `CHEAT_MANIFEST_DESTINY` |
| I can see everything | `ICanSeeEverything=` | `no` | `CHEAT_SEE_EVERYTHING` |

The keys are read and written with the other options (`OptionsClass::CheatFlags`). A new skirmish or campaign mission
takes them once, on its first game frame; nothing changes them for the rest of the match, and a change to `[Cheats]`
in `SUN.INI` during a match has no effect until the next one. Each mission of a campaign is a new match and takes the
options again.

Where the rows cannot be changed, the reason replaces the footer line: `NOT IN MULTIPLAYER` (LAN or online),
`NOT IN LAUNCHED GAMES` (a spawner/client-launched session, on the front end as well), `NOT WHILE OBSERVING` and, in
skirmish or campaign, `SET FROM THE MAIN MENU OPTIONS BEFORE A MATCH`. The footer otherwise reads
`SKIRMISH AND CAMPAIGN ONLY · A MATCH WITH CHEATS IS UNRATED`; in game, once a cheat has been used, it reads
`THIS MATCH IS UNRATED`.

## What each cheat does

All five apply to the house that turned them on (the local player's house). God mode and Manifest Destiny also
cover every other house a campaign mission flags `PlayerControl=yes` (Umagon, the mutants, Tratos, Oxanna and the
like: `Cheats::Covers_House`, `CHEAT_ALL_CONTROLLED`), because the player commands their units. Moneybags and Social
Engineering stay with the player's own house: only its purse and build lists are on the sidebar.

- **God mode.** `TechnoClass::Take_Damage` refuses positive damage to the house's units, infantry, aircraft and
  buildings (`Cheats::Turns_Away`). Forced damage the game deals with no enemy behind it (a crashing aircraft, a unit
  stuck in a cell it cannot be in, a falling bridge, the end of the match, scripted removals) still applies, so
  objects can still leave the map; forced damage from another house (C4, a laser fence) is refused. Healing works as
  before. Hazards that reach an object without a shot ask `Cheats::Spares` first and leave a covered object alone:
  crushing (`unit.cpp` `Is_Uncrushable_Here`: an enemy vehicle neither plans to drive over a covered soldier nor
  crushes one in its cell), a train running into a covered unit (`drive.cpp`), Tiberium underfoot
  (`InfantryClass::Per_Cell_Process`), crate explosions and napalm (`cell.cpp`), a Firestorm wall
  (`BuildingClass::Crossing_Firestorm`, `Update_FS_Wall_State`; a covered house's wall keeps its charge when hit), a
  structure that dies with a covered unit docked on it, and a breached or falling garrison (a covered occupant counts
  as kept, like a mission hero: it is put outside instead of killed). Wave 1300B (lane campaign-1288).
- **Moneybags.** `HouseClass::Spend_Money` takes nothing, and `HouseClass::Available_Money` reports at least
  `Cheats::MONEYBAGS_CREDITS` (1,000,000), so production, repairs and every other purchase go through and the real
  balance never falls. Harvesting and selling still add to it. The credit counter jumps to the new figure when the
  cheat is switched instead of ticking.
- **Social Engineering.** Read against the Unholy Alliance mode (`MODES.INI [UnholyAlliance]`, `DualFaction=yes`):
  that mode opens both trees by giving each player a second construction yard whose `ActLike` is the other side;
  `HouseClass::Can_Build` and `ObjectTypeClass::Who_Can_Build_Me` then accept a structure when any standing yard acts
  like one of its owners. Social Engineering reuses that gate: every one of the house's yards acts like both GDI and
  Nod for structures owned by either side. On top of that the house's tech level is raised to
  `Cheats::OPEN_TECH_LEVEL` (10, the highest `TechLevel=` in rules.ini, firestrm.ini and YRPARITY.INI) and
  prerequisites are ignored, as the brief asks ("regardless of prerequisites"). Units, infantry and aircraft still come
  from a factory of their own side, as in Unholy Alliance: build the other side's barracks or war factory from any
  yard to get its units. `TechLevel=-1`, `IsUnbuildable`, build limits and the match rules (`Is_Barred`, a WDT
  territory's MCV and super weapon bans) still apply.
- **Manifest Destiny.** `SuperClass::AI` finishes a running charge on the next frame and holds a running Firestorm
  wall at full charge, so every super weapon is ready again right after it fires. The structure must still stand and
  be powered (a suspended weapon stays suspended). One-time weapons from crates or triggers are unchanged.
- **I can see everything.** Switching it on reveals the whole map (`MapClass::Reveal_The_Map(true)`); switching it off
  covers it again and lets the units' sight push it back (`Shroud_The_Map`). While it is on, shroud regrowth, the
  blackout crate and the trigger actions that re-shroud the map do nothing, and a trigger that enlarges the playable
  area reveals the new ground. It works in skirmish as well as the campaign. Revealing ground can fire "discovered"
  triggers early in campaign missions; that is the nature of the cheat.

## Never in multiplayer

`Cheats::Session_Allows()` is true only for `GAME_NORMAL` and `GAME_SKIRMISH` without an active spawner session.

- The rows are disabled with the reason shown (above).
- `Cheats::Request_From_Options()` clears `Options.CheatFlags` and sends nothing when the session or an observer seat
  forbids cheats, so the flags are forced off when such a session starts.
- The `CHEATS` event is refused unless the session allows cheats and the sending house is human and not an observer
  (observer seats are refused before that by `EventClass::Execute`).
- `Cheats::Is_On` checks `Session_Allows()` as well, so no simulation path reads a cheat in such a session.

## Unrated matches

`Cheats::Match_Unrated()` is true once any cheat has been on in the match, and stays true after the cheats are turned
off, through saves and loads. It is cleared only with the scenario (`Clear_Scenario`), so the next match started with
the cheats off is rated normally. While it is true:

- `Play_Stats_Record` records nothing (statistics screen, service record, the files the achievements' retroactive scan
  reads).
- `Do_Win` and `Do_Lose` skip `Profiles.Record_Mission_Won/Lost`, `Record_Skirmish` and `Record_Campaign_Complete`
  (mission ranks and medals, mission times, campaign completions).
- `Last_Game_Record` still writes the last-game summary to `LASTGAME.INI` (map, result, players) but leaves its
  `[Record]` tally (`Played`, `Wins`, `Losses`, `Streak`, shown on the main menu) unchanged.
- A campaign mission won in such a match is still marked completed, through
  `ProfileClass::Record_Mission_Completed_Unrated`: `State=Completed` and `Unrated=1` in the mission's section of
  `CAMPAIGN.INI`, nothing else (no best difficulty, best time, win count, attempts or statistics). It unlocks what
  completion unlocks (the next missions, replay from the mission list) and the campaign advances as before. A mission
  already completed, rated or not, is left untouched, so it never replaces or lowers a rated record. A later rated win
  of the same mission clears `Unrated` and sets its rank and time normally. `ProfileClass::Mission_Record` reports
  `Unrated`; the mission list shows the mission as completed with the unranked ring, no time, and the detail panel
  says `UNRATED · CHEATS WERE USED` with zero wins. Losses are not recorded. Campaign completion
  (`Record_Campaign_Complete`) stays skipped.
- The retroactive achievement scan (`Read_Campaign_Facts`) skips unrated completions. Every campaign rule (`Map`,
  `RequireAllMaps`, `RequireStages`, `CAMPAIGN_COMPLETE`, with or without `MinDifficulty`) reads only that scan's
  completed-mission list and the campaign's `TimesCompleted`, so none of them can count an unrated mission. The
  fallback that infers a finished campaign from its last map is fed by the same list.
- `Achievements_Report` ignores events reported while the match runs.
- The Hall of Fame is not written: `DebriefScreenClass::Hall_Of_Fame` (v2 debrief) and the old score screen.
- A World Domination Tour battle's result is not passed to `WDT_Note_Outcome`, so its territory stays contested.
- The v2 campaign debrief banner adds `UNRATED: CHEATS WERE USED`; the v2 skirmish score screen header adds
  `UNRATED (CHEATS)`.

## Saves

`Save_Game` writes a `CHEATS` stream (version 1: the flags, the cheating house's index, the flags ever used) beside
`WEATHERSEED` and `BEACONS`. It does not change the save format version: older builds ignore the stream, and a save
without it loads with no cheats and rated. If the stream cannot be written in an unrated match, `Save_Game` deletes
the file and reports failure, so no save of that match can load as rated. `Load_Game` reads it after the swizzler resolves `PlayerPtr`, restores the
cheats and the unrated flag, and marks the match's cheats as taken, so the match resumes with the save's cheats
whatever the options say; the options are left as they are, for the next new match. A save without the stream resumes
with no cheats. The load
list (`FileEntryClass::Unrated`, `Savefile_Is_Unrated`) shows `CHEATS · UNRATED` beside the entry's kind. That one v2
list (`LoadOptionsClass::Native_Dialog`) serves load, save and delete, from the main menu and the in-game menu, and
lists autosaves and quick saves, which are ordinary files in the same folder read through the same `Read_File`. The
main menu's Archive preview (the newest six saves) also shows the flag next to each date. The old Windows load dialog
does not show it; it opens only when the v2 shell cannot draw (screen no larger than 640 x 400, or shell graphics fail
to start), which a 3840 x 2160 session never does.

## Determinism and replays

- The simulation reads only the match state in `cheats.cpp` (`_Flags`, `_House`, `_Used`) through `Cheats::Is_On`.
  It changes only in `Cheats::Execute`, the handler of the new `CHEATS` event (`EventClass::CHEATS`, payload
  `Data.General.Value`), which runs on the event's frame. Recordings store the event and playback replays it;
  `Request_From_Options` never sends one during playback.
- `OptionsClass::CheatFlags` is never read by simulation code. `Cheats::Request_From_Options` runs once a frame
  (before `Queue_AI`) but acts only on a match's first frame: it queues one `CHEATS` event when the options have
  cheats on, then does nothing until `Cheats::Reset` (with the scenario). `Cheats::Load` marks a loaded match as having
  taken its cheats. `Cheats::Execute` itself is unchanged, so recordings made by earlier builds that changed cheats
  mid-match still play back as recorded.
- The state is reset with the scenario, saved and loaded, and folded into the game CRC (`Compute_Game_CRC`) once any
  cheat has been used; a match without cheats keeps its CRC.
- The presentation side effects (sidebar recalculation, shroud reveal, credit counter, messages) run only for
  `PlayerPtr`, the same pattern as `BuildingClass::Update_Buildables` and the reveal crate.

## Files

New: `code/cheats.h`, `code/cheats.cpp`. Changed: `event.h`, `_event.cpp`, `event.cpp` (the event), `options.h`,
`options.cpp` (`CheatFlags`, `[Cheats]`), `shellsetup.cpp` (rows), `mainloop.cpp` (request), `scenario.cpp` (reset,
unrated records), `queue.cpp` (CRC), `techno.cpp` (God mode), `house.cpp` (Moneybags, Social Engineering),
`objtype.cpp` (Social Engineering), `super.cpp` (Manifest Destiny), `display.cpp`, `map.cpp`, `taction.cpp` (shroud),
`saveload.cpp`, `saveload.h`, `loaddlg.h`, `loaddlg.cpp`, `shelldialogs.cpp` (saves), `playstats.cpp`,
`achievements.cpp`, `shelldebrief.cpp`, `shellscore.cpp`, `score.cpp`, `lastgame.cpp` (unrated).

Known limits: turning Social Engineering off removes from the sidebar only what no standing factory can build; items
that needed only the cheat's tech level or prerequisites stay listed, and can still be started, because the sidebar's
recheck and `Begin_Production` test buildability with prerequisites and tech level skipped (inherited behaviour).
The match is unrated either way. The network packet test still counts the inherited event range
(`tests/netpacket`, already failing before this change).

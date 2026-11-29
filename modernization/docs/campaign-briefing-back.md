# Campaign briefing: going back

The v2 campaign briefing (the loaded mission panel, `shellload.cpp`, `LoadScreenClass` in briefing mode) shows the mission's stills, objectives, map and tip once the scenario has been read, and waits for BEGIN MISSION (EXECUTE for Nod). It now has a way back.

## What the player gets

A 440-wide footer button at the left end of the footer (the size and place of the MAIN MENU and BACK footer buttons on the other v2 screens), enabled once the mission is loaded. Esc and the right mouse button anywhere on the panel do the same. The footer text names the destination ("ESC TO CHOOSE ANOTHER MISSION", "ESC FOR THE MISSION LIST", "ESC FOR THE MAIN MENU").

| How the mission was reached | Button | Goes back to |
| --- | --- | --- |
| Next mission after a win, v2 mission selection shown (`Do_Win`) | BACK | The mission selection map, landed, with the mission just chosen highlighted. Choosing another mission or the same one starts that mission's briefing; its intro and briefing movies play again. |
| Next mission after a win with no selection screen (`SkipMapSelect=yes` in the won map: every Firestorm mission, Chem Lab and GDI 9B in the base game; old-screen fallback) | MAIN MENU | The main menu. The mission to come is already on record for Continue. No back is offered to a map that was never shown. |
| New campaign from the main menu (`Select_Game`) | MAIN MENU | The main menu. |
| Mission picked from the campaign page's mission list (replay or continue) | MISSIONS | The main menu opens on that campaign's mission list (`Mission_Replay_Returned`). |
| Restart, replay after a loss, restart from the game menu, skirmish, multiplayer, tour battle, in-mission restatement | none | Unchanged. |

## How it works

- `Shell_Load_Screen_Back(label, hint)` is set by the caller just before `Start_Scenario` and consumed by the next briefing load (`Shell_Load_Screen_Begin`); it is cleared again by the caller afterwards. `Shell_Load_Screen_Ready` returns false when the player went back.
- `Start_Scenario` then fades the music (`Theme.Stop(true)`), calls `Clear_Scenario()` so no half-loaded mission stays in memory, and returns false with `Start_Scenario_Went_Back()` true. Nothing after the briefing (autosave schedule, action movie, theme queue, elapsed timer) has run by then.
- `ShellScreenClass::ClickButton` carries the mouse button behind a click so a screen can tell a right click on empty space from a left click.
- `Do_Win`: `Clear_Scenario` resets the scenario record, so before the first selection it keeps the won mission's name, stage, house, mission number and the movie log. On back it puts them back (`Movie_Log_Set`), runs the selection again with the previous choice, and sets `Environment.Stage` to the new stage. `Environment.Store()` is not repeated (it needs the won mission's player, which `Clear_Scenario` removed); the stored money, flags and timer stay valid. The resume record (`Profiles.Record_Resume`) is written on each pass, so it always names the mission about to start.
- The side is kept by name (`CampaignHopType` in `campaignback.h`), not by house index. The back's `Clear_Scenario` runs `Delete_All_Objects`, which deletes every abstract type and so every `HouseTypeClass`: `HouseTypes` is empty when the map selection runs again. The first version restored the correct index (Nod, 1), but `HouseTypes[1]` then read a stale slot of the emptied vector (`Delete_Index` leaves the tail slots pointing at the last element deleted), a freed object that still read as the last house of the mission just cleared: `SafeHassan`, the last of NOD2A's 11 houses, and `Neutral5`, the last of NOD1A's 9 (log of 2026-11-16 00:32). `Choices.Initialize` found no such section ("There isn't any stages!") and the map selection failed. `Do_Win` now looks the saved name up in the current list and, since that list is empty after the clear, makes the side's house type again by name (`HouseTypeClass::Find_Or_Make`); the next mission's load deletes it with everything else. It also restores the required add-on if it differs, and empties the scenario name before opening the map, so a selection that cannot open is told from one that was made. The first version reset the name to the won mission before the call, which is why a failure replayed that mission.
- A back that cannot reach the map (no house name was kept, no screen can be shown) does not raise a message box (`Map_Selection(..., quiet)`) and does not start any mission: `Do_Win` ends with `GameActive = false` and the game returns to the main menu. The mission chosen is already on the resume record.
- `campaignback.h` holds the decisions (`Campaign_Hop_Button`, `Campaign_Hop_Step`, `Campaign_Hop_Find_House`); `tests/campaignback` pins them without game assets.
- `Shell_Map_Selection(scenario, &choice)` takes the choice to reopen on (-1 for a normal arrival) and returns the one picked. A reopened screen starts landed on that choice: no flight, no target fly-in sounds, no overlay sound; the camera is the framing the flight ends on.
- `init.cpp`: a back from the briefing takes the same exit as a failed load (`goto restart`); for a mission started from the mission list `_ReplayReturned` is set so the menu reopens the list, and the pending replay/continue state is cleared.

## Every transition

Read from `MAPSEL.INI` and `MAPSEL01.INI`; the stage listed is the mission just won, the targets are what the directive map then shows. Stages whose won map has `SkipMapSelect=yes` show no map.

| Campaign | Transitions | Directive map | Button on the next briefing | BACK goes to |
| --- | --- | --- | --- | --- |
| GDI | 30 stages; 17 with one target (1A to 2A, and so on) | one target | BACK | the map with that one target, chosen |
| GDI | 9 with two targets: 2A (3A, 3B), 4A (two stages: 5A, 5C), 5C (two stages: 6A, 6B), 5B (two stages: 6A, 6B), 9A (9B, 9D), 9D (10A, 10B) | two targets | BACK | the same map, the chosen one highlighted |
| GDI | 8A (9A, 9B, 9D) | three targets | BACK | the same map, the chosen one highlighted |
| GDI | 9B, two stages (to 9D, or to 9C and 9D) | none (`SkipMapSelect`) | MAIN MENU | main menu |
| GDI | 12A | end of campaign (`EndOfGame`), credits | none | not applicable |
| Nod | 32 stages; 1A to 2A and 21 more with one target | one target | BACK | the map with that one target, chosen |
| Nod | 2A (3A, 3B), 3A (two stages: 4A, 4B), 5A (6B, 6C), 6A (two stages: 7A, 7B), 8A (9A, 9B), 11A (two stages: 12A, 12B), 9 stages in all | two targets | BACK | the same map, the chosen one highlighted |
| Nod | 12A | end of campaign, credits | none | not applicable |
| Firestorm GDI | FSGDI01 to FSGDI08, 8 transitions | one target, with a short EVA briefing (every Firestorm mission has `SkipMapSelect=yes`, overridden by the option "Firestorm mission map", on by default; off: none) | BACK (MAIN MENU with the option off) | the map, the one target chosen (main menu with the option off) |
| Firestorm Nod | FSNOD01 to FSNOD08, 8 transitions | one target; CABAL briefs missions 2 to 4, from mission 5 the briefing is text only | BACK (MAIN MENU with the option off) | the map, the one target chosen (main menu with the option off) |
| Firestorm | FSGDI09, FSNOD09 | end of campaign | none | not applicable |

The map can also be absent when the shell cannot draw it (old movie-driven map, `choice` stays -1): MAIN MENU as above.

## Limits

- The mission is read before the briefing shows (objectives, tech level, map preview and difficulty come from the loaded scenario), so going back throws that load away and choosing again loads again.
- Movies that play before the briefing (intro, briefing) play again each time a mission is entered.
- The mission selection map itself has no exit to the main menu (as before); after a win the only ways on are a mission's briefing and BEGIN.
- World Domination Tour: a deployed territory has no briefing panel. The tour screen's inspector is the panel before deployment, it already has MAIN MENU / Esc and changes freely until DEPLOY builds the battle, which then starts straight away.
- Built, not run.

## Firestorm mission map

`Do_Win` shows the map after a won Firestorm mission when `[Options] FirestormMissionMap=` is on (default; options row "Firestorm mission map", Gameplay) even though the won map says `SkipMapSelect=yes`; the decision is `Firestorm_Map_Shown` in `code/fsmapsel.h` (`tests/fsmapsel`). Where the shell cannot draw the map, `Map_Selection` advances along the stage's one selection (`MapSelect::Advance_Linear`) rather than starting the old movie screen, whose Firestorm movies are not installed. The stages, territories and places were already in `MAPSEL01.INI`, `Shell\CAMPAIGNMAP.TXT` and `_Places`; the briefings are in a loose `MAPSEL01.INI` made by `modernization/tools/fsmaps/build_mapsel.py` from `briefings.py`, voices by `fsmap_voice.py` (text and speakers in `briefings.py`). Details: `_triage/progress-fsmaps-1201.md`.

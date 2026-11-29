# Disc Arena (game mode)

Disc Arena is the points mode the user asked for: "disc throwers only, points based game with time limit. Highest score wins. Dropship mode based with GDI faction lock but no loadout mechanic or control point to hold, just pvp, drops and rates are predetermined." It reuses Orbital Drop's side lock, mode table entry and dropship delivery (`dropship_mode.md`), and the King of the Hill tracker's place on screen. It has no bay, no loadout, no zones, no spikes and no purchases. Built, not run.

## Files

| File | What it holds |
|---|---|
| `C:\Westwood\SUN\MODES.INI` | `[DiscArena]`, mode 14 in `[Modes]`: `ForceSide=GDI`, `DiscArena=yes`, `Rules=DISCARENA.INI`, `Force.Bases=no`, `Force.Crates=no`, `Force.MCVRedeploy=no`, `Force.HarvesterTruce=no`, `Force.ShortGame=no`, `Force.SupportPowers=no`, `Force.Allies=no`. Fog, shroud, bridges, weather, tech level, credits and starting units stay lobby choices and change nothing that matters (there is nothing to build and no starting army). |
| `C:\Westwood\SUN\DISCARENA.INI` | Rule overlay: `[DSHP]` (`Passengers=8`, `LegalTarget=no`, `Selectable=no`) and the mode values in `[DiscArena]`. |
| `code/discarena.h` | The pure arithmetic: top-up, team score table, leader, end-of-time decision. |
| `tests/discarena` | Asset-free test of `discarena.h` (`DiscArenaTest`, ctest name `discarena`). |
| `code/gamemode.h/.cpp` | `GameModeType::DiscArena`, the match state, drops, scoring, decision, computer players, save, CRC, display queries. |
| `code/scenario.cpp` | `Create_Units`: no starting army; `Start_Arena_Match` after `Start_Drop_Match`. |
| `code/techno.cpp` | `Record_The_Kill` calls `GameModes::Arena_Note_Kill`. |
| `code/bullet.h/.cpp` | `BulletClass::PaybackHouse`, the house that fired the projectile; `Detonate` names it to the mode (`GameModes::Arena_Credit`) while its blast is applied. |
| `code/house.cpp` | The multiplayer defeat check asks `GameModes::Keeps_Alive(this)`; `Flag_To_Die` calls `GameModes::Arena_Note_Out`; `MPlayer_Defeated` does not turn the computers paranoid in the mode. |
| `code/queue.cpp` | `Arena_CRC` in the game CRC while the mode runs. |
| `code/saveload.cpp` | `SaveFormat_DiscArena = 0x00021D`. |
| `code/hud.cpp` | `Update_Arena`, the tracker. |

## Values (`[DiscArena]` in DISCARENA.INI; the code defaults are the same)

| Key | Default | Range | Meaning |
|---|---|---|---|
| `Unit=` | `E2` | an infantry type | The only soldier: the GDI Disc Thrower. |
| `MatchMinutes=` | 10 | 1-120 | Time limit. |
| `WaveSeconds=` | 45 | 5-600 | Between a player's drops. |
| `FirstDrop=` | 8 | 1-Cap | Soldiers in the first drop. |
| `WaveDrop=` | 4 | 1-Cap | Soldiers in each later drop. |
| `Cap=` | 12 | 1-64 | A drop tops a player up to at most this many living disc throwers. |
| `Points=` | 1 | 1-100 | Per enemy disc thrower killed. |

Times run on the modes' clock (`ClockMs`), the one King of the Hill and Orbital Drop use: real time in skirmish, and frames at the shared frame rate in a network game, so every machine agrees. A 10-minute match lasts 10 real minutes at any game speed.

## Rules as implemented

- Seats: every seat is GDI through the existing `ForceSide=` lock; the skirmish, LAN and CnCNet lobbies show "SIDE · GDI ONLY" as they do for Orbital Drop (`Forced_House_Type(mode)`). Bases are off, so no MCV; `Create_Units` places no starting army. With no buildings there is nothing to build and no use for credits. Crates and support powers are forced off.
- Drops: `Start_Arena_Match` sets every house's first drop due at once and the end at `MatchMinutes` from the start. Every 15 frames (`Arena_Waves_AI`, houses in stored order) a due house still in the match gets `Topup(alive, Cap, squad)` disc throwers, where `squad` is `FirstDrop` for its first drop and `WaveDrop` after, and `alive` counts its living disc throwers, those aboard a dropship included. The next drop is then due `WaveSeconds` later whether or not anything was sent. Each group of up to 8 soldiers flies in one loaned dropship (Orbital Drop's `Launch_Dropship`) to `Landing_Cell(start)`: the start position, or the nearest empty passable cell within 8 cells that no other aircraft is bound for. `Drop_Ships_AI` lands, unloads and removes the ships as in Orbital Drop. A ruleset without the dropship type, or a ship that cannot be put on the map, places the soldiers directly around the start position (`Scan_Place_Object`).
- Dropships cannot be targeted (`LegalTarget=no`). A ship lost anyway takes its soldiers with it; they no longer count as alive, so the next drop tops the player up again. A soldier killed aboard a ship scores nothing.
- Score: `TechnoClass::Record_The_Kill` calls `Arena_Note_Kill`. A kill scores `Points` for the house that owned the killer when the victim is the mode's unit, not aboard a transport, the killer's house is still in the match and the two houses are not on the same team (`Same_Team`: allied both ways). A disc that lands after its thrower died has no source object; it scores for the house that threw it (`BulletClass::PaybackHouse`, handed over by `Arena_Credit` for the length of the blast), under the same tests. Any other kill with no source (a house blown up on leaving, a creature, Tiberium) scores nothing.
- Teams: a team is a house and every house it is allied with both ways; its key is its first house in house order, in the match or out of it. Teams are the lobby's teams for the whole match: the mode forces the Allies rule off, so nobody allies or breaks an alliance in play, and a computer's defeat does not set off the stock "paranoid" realignment of the computers (`MPlayer_Defeated`). Team scores add up the houses' scores; a house that leaves keeps its points for its team.
- Time up: from the end time on, each frame the teams with at least one house still in the match are ranked by their whole score. A team ahead of all others wins: the mode announces its first house still playing with the team's score, records the winner and flags every other house still playing to die (`Flag_To_Die`). The standard multiplayer end then follows: the losers are blown up and defeated, and the remaining allied houses win. With the top score shared the match goes to sudden death (announced once; the tracker says SUDDEN DEATH): it ends at the first moment one team is strictly ahead. A point for a team that is behind does not end it.
- Nobody is eliminated before the end: the defeat check in `HouseClass::AI` asks `Keeps_Alive(this)`, which keeps a house in the match while the mode runs and the house has not been flagged to die. A house that leaves, surrenders or is removed is flagged to die (`Flag_To_Die` calls `Arena_Note_Out`), stops getting drops and is defeated as usual once its units are gone; if one team is left, the standard rule ends the match in its favour. After the decision only the winning team is still kept in the match, so a winner with no soldiers at that moment is not defeated.
- Computers: every 75 frames each computer's idle disc throwers (not in a team, not hunting or attacking, and not moving unless they stand with no destination) are put on the stock hunt mission, which takes them to the nearest enemy, and are taken out of team recruitment.

## HUD

`Update_Arena` (hud.cpp) draws the tracker in the King of the Hill tracker's gadget (`_HillGadget`), top centre below the mission timer, so the achievement toast and the message strip stack below it as they do for the hill. Rows: DISC ARENA with the time left (m:ss, red blink in the last minute), SUDDEN DEATH or FINAL; for a player still in the match, NEXT DROP m:ss (DROP INBOUND at 0) and SQUAD n/12; then one row per team, leader first, with the first house's colour, its name (`+n` for more houses on the team, WINS for the winner) and the score in that colour; a team with no house still playing is dimmed. The local player's team row is highlighted. Observers see the same without the drop row. Since the 2026-11-19 bug pass the tracker is one row, 40 units high, centred at the top edge of the battlefield (`Paint_Strip` in hud.cpp): the mode's label on the accent, then only the at-a-glance readouts; a banner or callout replaces the readouts after the first for its time, and the fuller rows listed here moved to the Tab score card (`Mode_Score_Notes`). The strip reads DISC ARENA, the time left, DROP m:ss, SQUAD n/m, YOU n and LEAD n; every team's row is on the Tab card.  The time marks at one minute and ten seconds are spoken (`VOX_TIME_1`, `VOX_TIME_10_SEC`). Display only.

## Synced state, save and CRC

Match state (gamemode.cpp), per house slot (32, by HeapID): `ArenaScore`, `ArenaWave` (drops sent), `ArenaDue` (time on the modes' clock of the next drop), `ArenaOut`; and `ArenaEnd`, `ArenaStarted`, `ArenaSudden`, `ArenaDecided`, `ArenaWinner`. All advance on game frames in `GameModes::AI` and in `Record_The_Kill`/`Flag_To_Die`, iterate houses and objects in stored order, draw no random numbers and read no `PlayerPtr`, `Options` or wall clock (the announcements and the tracker read `PlayerPtr` for display only). Saved by `GameModes::Serialize` from format `0x00021D` (`SaveFormat_DiscArena`); an older save loads with it cleared. From the same format every projectile saves `PaybackHouse` (set in all modes, read only by this one); an older save loads with none, so a disc in flight at the save scores only while its thrower lives. `Arena_Credit`'s value is set and put back inside one `Detonate` call, so it is neither saved nor in the CRC. `GameModes::Arena_CRC` is added to the game CRC (`Compute_Game_CRC`) only while the mode runs. `ArenaConfig` is read from DISCARENA.INI on first use and after every load. No new event.

Every hook tests the mode (`Is_Arena_Active`, `mode.DiscArena`, or arena state that is only set in the mode), so other modes and rulesets behave as before.

## Limits

- Maps: any multiplayer map. A house with no start position (`SpawnWaypoint < 0`) gets no drops.
- No radar: no house owns a building that gives one.
- The end-of-match score screen is the standard one; it was not run with this mode. Sole Survivor already ends matches with houses that own no buildings.
- The Tab score card has no column for the mode's points.

## What to look at in game

Skirmish, Disc Arena, any map, one or two computers: every side is GDI; within a second a dropship lands at each start and unloads 8 Disc Throwers; the tracker counts 10:00 down and NEXT DROP from 0:45; killing an enemy Disc Thrower adds a point to your row and the rows reorder leader first; after a drop with 12 alive, SQUAD stays 12/12. Lose every soldier: you are not defeated and the next drop brings 4. Computers' soldiers hunt. Let time run out level: SUDDEN DEATH shows, the next kill ends it. Save and load mid-match: scores, clock and countdown carry on. LAN: two machines, no sync error.

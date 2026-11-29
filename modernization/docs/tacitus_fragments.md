# Tacitus Fragments (game mode, prototype)

Status (unreleased): disabled. The mode is kept in MODES.INI and in the code but is not offered anywhere. Set `TACITUS_FRAGMENTS_ENABLED` in code/gamemode.cpp to true to bring it back.

The user asked for a capture-the-flag mode around the Tacitus: "Capturing a fragment unlocks tech level. Losing it sets you back. Starts from level one so tech level locked. Winner is first to max tech level", and then "I want them to be a picked up item that is carried back to the base CTF style." This prototype builds that on the recommended defaults of `_triage/plan-tacitus-fragments.md` (decisions TF-1 to TF-24). Built, not run.

## The match

Every player starts at tech level 1. Five fragments (seven with five or more players) lie on open ground, each drawn as a pulsing pale-green cell. A ground unit that drives or walks onto one picks it up; the carrier's cell is then drawn in a green tint of its house colour. A carrier moves at 75 % speed and cannot cloak or be hidden by a stealth generator. When it stands next to a store of its team, the fragment is stored there and the team's tech level rises to the next step of the ladder. A carrier that dies, enters a transport or changes owner drops the fragment on its cell (moved to the nearest open cell when the cell is blocked). An enemy unit that stands still next to a store for 6 game seconds (3 when its team stores fewer fragments than the leading team) leaves carrying one stored fragment. A store that is destroyed, sold or captured drops every fragment in it. A team that stores every fragment starts a 90-second decoding countdown; a raid or a lost store stops it. At zero every other team is flagged to die. Destroying everyone still wins.

When a team's level drops, production above the new level is cancelled with a full refund (the item in progress, its queued copies and a finished structure waiting to be placed), the sidebar drops the cameos above the level, and super weapons of structures above the level stop charging until the level is back. Units and structures already built stay.

## Files

| File | What it holds |
|---|---|
| `C:\Westwood\SUN\MODES.INI` | `[TacitusFragments]`, mode 19: `Name=Tacitus Fragments (prototype)`, `TacitusFragments=yes`, `Rules=TACITUS.INI`, `Force.Bases=yes`, `Force.ShortGame=no`. Teams are free. |
| `C:\Westwood\SUN\TACITUS.INI` | Overlay: `[TacitusFragments]` values; `[MCV]` and `[NMCV]` `TechLevel=7`. |
| `code/tacitusmath.h` | Pure arithmetic: fragment count, ladder parsing and lookup, raid time, decoding team, carrier speed. |
| `tests/tacitus` | Asset-free test of it (ctest `tacitus`). |
| `code/tacitus.h/.cpp` | Match state, placement, pickup, delivery, raids, drops, levels, countdown, computer fetching, save, CRC, drawing, display query. |
| `code/gamemode.h/.cpp` | `GameModeType::TacitusFragments` from MODES.INI; `Reset`, `AI`, `Serialize` and `Draw_Hill` call the mode; no time limit offered. |
| `code/scenario.cpp` | `Tacitus::Start_Match` after `MusicalChairs::Start_Match`. |
| `code/tracker.cpp` | `Detach_This_From_All` tells the mode an object is leaving play or changing hands. |
| `code/house.cpp` | `Can_Build` refuses types above the level (forced checks too); `Update_Present_Super_Weapons` pauses super weapons above it. |
| `code/foot.cpp` | `Current_Speed` slows carriers. |
| `code/techno.cpp` | `Is_Ready_To_Cloak` is false for a carrier. |
| `code/queue.cpp` | `Tacitus::CRC` in the game CRC while the mode runs. |
| `code/saveload.cpp` | `SaveFormat_TacitusFragments = 0x000230`. |
| `code/hud.cpp` | `Update_Tacitus`, the tracker strip. |

## Values (`[TacitusFragments]` in TACITUS.INI; the code defaults are the same)

| Key | Default | Range | Meaning |
|---|---|---|---|
| `Ladder5=` | 1,3,5,7,9,10 | 6 levels, 1-10, never falling | Tech level for 0 to 5 stored fragments. |
| `Ladder7=` | 1,3,4,5,7,8,9,10 | 8 levels | The same for 7 fragments. |
| `RaidSeconds=` | 6 | 1-120 | Game seconds a raider stands next to a store; half for a team behind the leader. |
| `DecodeSeconds=` | 90 | 0-1800 | Game seconds a team holding every fragment must keep them. |
| `CarrierSpeed=` | 75 | 10-100 | A carrier's speed in percent. |

A ladder that does not have exactly one more level than there are fragments, or that falls or leaves 1-10, is replaced by the default. Seconds are game seconds counted on `Frame` (15 a second), not the modes' clock, which reads the wall clock in skirmish.

## Rules as implemented

- Carriers: units and infantry on the map of a player taking part, with a drive, hover, walk or mech locomotor, not subterranean, not a harvester, not a base unit and not a unit that deploys into a structure. Jumpjets, aircraft, tunnelling units and teleporters cannot carry. One fragment per carrier.
- Pickup: each frame, a ground fragment goes to the first unit able to carry in its cell's occupier list that does not already carry one.
- Stores: the construction yards of the team. A team with no yard stores in its war factories, else barracks, else refineries, else power plants. Delivery is instant from any cell next to a store, to a yard of an ally too. A fragment stays in the store that took it.
- Raids: one raider per stored fragment; a unit raids one fragment at a time and must be still, able to carry, not carrying, and on an enemy team of both the fragment's owner and the store's owner.
- Drops: `Detach_This_From_All` clears the holder of any fragment it carries or stores, and the next frame drops it. The frame also drops any fragment whose holder is in limbo, dead or on another team.
- Levels: only stored fragments count. Each frame every house taking part gets `Ladder[stored by its team]`; a change sets `IsRecalcNeeded`, and a drop cancels production above the new level. The lobby's tech level is overwritten at the start.
- Placement, without random numbers: fragment 1 at the middle of the start positions in use; 2 and 3 to either side of it square to the line to the first start, at seven tenths of that distance; 4 and 5 halfway along that line in both directions; 6 and 7 on the diagonal. Each moves to the nearest cell with open ground around it that no other fragment holds, within 12 cells. The cells are logged.
- Computers: every 3 game seconds each computer orders its carriers to a cell next to its store and, when none of its units carries or is bound for a fragment, sends its nearest idle unit not in a team to the ground fragment nearest its store.
- Tracker: the top-centre strip reads `TACITUS | T3 | 2/5 STORED | 1 CARRIED | RIVAL 1`; "RIVAL" is the most any other team stores, in red when it is ahead. A decoding countdown takes the strip as a banner, "DECODING 1:12" or "ENEMY DECODING 1:12", flashing in the last 10 seconds of an enemy countdown.
- Messages: pickups, deliveries, drops, raids, level changes and the countdown are announced as text; "new construction options" plays when the local player's level rises and the stock 30- and 10-second lines during a countdown.

## Simulation and saves

Everything runs in `GameModes::AI` on game frames, iterating fragments by index, houses in house order and cell occupiers in list order, with integer arithmetic and no random numbers. `PlayerPtr` decides only messages, speech and the sidebar redraw. The fragments (state, cell, holder, owner, raider, raid time), the countdown and the winner are saved (format 0x000230; holder pointers go through the save's pointer table) and are in the game CRC with every house's tech level. Older saves load with the mode not started. The hooks in `Can_Build`, `Update_Present_Super_Weapons`, `Current_Speed`, `Is_Ready_To_Cloak` and `Detach_This_From_All` do nothing unless a match of this mode has started, so other modes, the campaign and all three rulesets elsewhere play as before.

## Not built (prototype limits)

- Fair placement by land path distance (TF-22, milestone M4); the fallback layout above is used on every map.
- The timed variant and points (TF-7, TF-8, TF-24).
- Refusing a carrier's boarding order (TF-17): a carrier that enters a transport drops the fragment at the door instead. A carryall lifting a carrier is not handled.
- Radar pips, the store's row of diamonds, the bobbing carrier marker drawn above the unit, the "(carrier)" hover label, the lobby greying the tech slider, and new EVA lines.
- Computer escort, intercept, defence and raids (M3 beyond fetching). A computer's base plan is drawn once when its yard deploys, at level 1, so its base does not grow with its level; its unit production does follow the level.
- Production in a build queue that is not selected (multiple build queues) is not cancelled on a level drop.
- `ReturnSeconds=` (fragments sent home after lying untouched).

## Review corrections

- A store that cloaks (a Stealth Generator's field) keeps its fragments: `Tacitus::Detach` ignores a partial detach.
- A ground fragment always lies on open land: a drop or start placement that finds no cell in its first search looks out to 64 cells, and a fragment whose cell is later closed by a building, a wall or a fallen bridge moves to the nearest open cell.
- A spectator's strip shows the watched house's team, or `LEAD n/5` when watching nobody.

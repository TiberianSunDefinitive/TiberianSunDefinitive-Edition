# Musical Chairs (game mode, prototype)

Status (unreleased): cancelled. The mode is removed from MODES.INI and no key enables it. The code stays because saves carry its state; MUSCHAIR.INI is left beside the game unused.

The user asked for "a musical chair game mechanic that have players swap between each other at random intervals (no warnings)", then for a deathmatch variant ("whoever survives ... no time condition"), and allowed the conceptual modes as prototypes. This is that deathmatch variant (variant B of `_triage/plan-musical-chairs.md`). The score variant (A) is not built. Built, not run.

## How it differs from the plan

The plan moves the players: a seat/house split in the network path, `PlayerPtr` re-pointed at each swap, events re-stamped and translated, a quarantine for orders in flight, `IsHuman` handed between houses and the sidebar and side archives rebuilt. The prototype moves the holdings instead. Every player keeps their house, colour, side, network identity and `PlayerPtr`; at a swap their base, army, walls and credits change owner through the engine's own capture path (`TechnoClass::Captured`, `BuildingClass::Captured`), which already handles tracking counts, power, storage, construction yards, factories, radar and sight. No event, packet, lockstep or save-reconcile code changes. What the player sees differs in two ways: the holdings take the receiving player's colour (the plan had the player take the house's colour), and production under way is cancelled and refunded at a swap instead of carrying on.

## Files

| File | What it holds |
|---|---|
| `C:\Westwood\SUN\MODES.INI` | `[MusicalChairs]`, mode 17: `Name=Musical Chairs (prototype)`, `MusicalChairs=yes`, `Rules=MUSCHAIR.INI`, `Teams=None`, `Force.Allies=no`, `Force.Bases=yes`. |
| `C:\Westwood\SUN\MUSCHAIR.INI` | Overlay: `[MusicalChairs]` values and `[AI] Paranoid=no`. |
| `code/musicalchairsmath.h` | Pure arithmetic: the mode's random stream, the swap permutation, the shrinking gap. |
| `tests/musicalchairs` | Asset-free test of it (ctest `musicalchairs`). |
| `code/musicalchairs.h/.cpp` | Match state, swap, save, CRC, display query. |
| `code/gamemode.h/.cpp` | `GameModeType::MusicalChairs`, read from MODES.INI; `Reset`, `AI`, `Serialize` call the mode; no time limit offered. |
| `code/scenario.cpp` | `MusicalChairs::Start_Match` after `Horde::Start_Match`. |
| `code/techno.cpp`, `code/building.cpp` | `Captured` skips what belongs to a capture while `MusicalChairs::Is_Swapping()`. |
| `code/queue.cpp` | `MusicalChairs::CRC` in the game CRC while the mode runs. |
| `code/saveload.cpp` | `SaveFormat_MusicalChairs = 0x00022E`. |
| `code/hud.cpp` | `Update_Chairs`, the tracker. |

## Values (`[MusicalChairs]` in MUSCHAIR.INI; the code defaults are the same)

| Key | Default | Range | Meaning |
|---|---|---|---|
| `FirstSwapSeconds=` | 240-360 | 10-3600 | The first swap, drawn from this range. |
| `SwapSeconds=` | 120-300 | 10-3600 | The gap after the first swap. |
| `SwapShrink=` | 0.85 | 0.1-1 | After every swap both ends of the gap are multiplied by this. |
| `SwapFloorSeconds=` | 45-90 | 10-3600 | The gap never shrinks below this. |

Seconds are game seconds: 15 game frames each, counted on `Frame`, not on the modes' clock, which reads the wall clock in skirmish. At a faster game speed swaps come sooner in real time. With the defaults the floor is reached after about 9 swaps, roughly 25-30 game minutes in.

## Rules as implemented

- Seats: every house that is a multiplayer seat, not an observer, not defeated and not flagged to die, in house order (`Is_Seat`). Computers take part and can win. A player who leaves is handed to the computer by the stock rule and stays in the rotation.
- Swap: on the due frame, in `GameModes::AI` (before the houses' AI and before the frame's events), with two or more seats left, a derangement is drawn from the mode's own stream (Fisher-Yates, redrawn up to 32 times while a seat keeps its place, then a rotation by one): seat i takes the holdings of seat perm[i]. With two seats left they trade every time.
- In order: every factory of a seat is suspended, abandoned (refunded to the house that paid) and deleted, as `AI_Takeover` does, the local player's sidebar buttons are unlinked from theirs first, and a computer seat's pending build choices (`BuildStructure`, `BuildUnit`, `BuildInfantry`, `BuildAircraft`) are cleared so it chooses again for the base it receives; every active techno of a seat, in `Technos` order and including objects in transports or limbo, is captured by the receiving seat; its control group is cleared and a soldier or vehicle leaves its computer team; every wall cell owned by a seat goes to the receiver; credits move with the holdings (stored Tiberium already moves with the buildings that hold it). Each seat's `ToCapture` is cleared and its centre recalculated. A computer seat's base plan is put on the base it now holds: each node goes onto a different building of its type that the computer now owns, and the rest move by the distance between its old and its new construction yard.
- While the swap runs, `Captured` skips the trigger spring, the kill record, `PointTotal`, the kill counters and `WhoLastHurtMe`; for buildings the capture voice, achievements, threat sensor, tech-captured announcements, the derrick start-up cash, the internet capture statistic and the computer's sale of upgrades.
- Out and win: the stock defeat check. Whoever holds a house when it is defeated is out and watches; the last house standing wins by the stock multiplayer end. No grace, no time limit, no sell lock.
- Next swap: drawn from the current gap range, then the range shrinks.
- No warning: nothing shows or sounds before a swap, and the next swap's frame is never displayed.

## Local presentation

After a swap each machine whose player took part, and only it, cancels building placement and super weapon targeting, clears the selection, moves the camera to its new construction yard (or any of its objects), adds a chat line naming whose holdings it took, and the v2 HUD shows a three-second banner on the tracker with one sound (`Rule->CloakSound`). None of this writes match state.

## HUD

`Update_Chairs` (hud.cpp) draws one strip in the King of the Hill tracker's gadget: MUSICAL CHAIRS, then `n LEFT` (seats still in), and OUT for a defeated player. The swap banner replaces the readouts for three seconds. Display only.

## Synced state, save and CRC

`musicalchairs.cpp`: `Started`, the stream's state `Random` (seeded from the session seed `Seed`, never `Scen->RandomNumber`), `NextSwapFrame`, `Swaps`, the current gap `GapLo`/`GapHi` in frames, and `Received` per house slot (32). All change only in `MusicalChairs::AI` on game frames, read houses and objects in stored order and use integer arithmetic. `PlayerPtr` is read only to decide the local presentation, which writes nothing synchronised (selection, placement cursor, camera, chat). Saved by `GameModes::Serialize` from format `0x00022E`; an older save loads with the mode not started. `MusicalChairs::CRC` is added to the game CRC only while the mode runs. The configuration is read from MUSCHAIR.INI at the start and after a load. No new event. Every hook tests the mode, so other modes, the campaign and every ruleset behave as before; the only change outside a swap is the `Is_Swapping` test in `Captured`, which is false at all other times.

## Limits and what is left out

- Score variant (A, personal score and 30-minute limit): not built.
- Super weapons and support powers charge afresh for the receiver, as after an engineer capture; their timers do not travel.
- Production is lost (refunded), not carried into the new base.
- Orders given within about one frame of a swap in skirmish can act on objects that just changed hands; in network play the ownership check on events refuses them.
- Achievements and profile statistics are not suppressed; capture-related ones are skipped during a swap.
- No result screen listing seats by placing; the stock score screen shows per-house numbers.
- Not offered to CnCNet rooms with older builds; every machine needs the same MODES.INI and MUSCHAIR.INI.
- How fast a computer picks up a base it did not build is untested.

## In game

Skirmish, Musical Chairs (prototype), you and three computers. After 4-6 game minutes your camera jumps to another base, which turns your colour, with the banner and chat line; your old base turns another player's colour. Check that its sidebar offers the new base's buildings, power matches, and the computer that took your base keeps building there. Destroy houses until two are left and watch them trade every swap; the last one standing wins.

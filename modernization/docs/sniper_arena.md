# Sniper Arena (game mode, prototype) and proximity uncloaking

Status (unreleased): cancelled. The mode, its overlay entry in MODES.INI and the proximity uncloaking code are removed. SNIPER.INI is left beside the game unused.

Sniper Arena is concept A of `_triage/ideas-assassin-modes.md`, built as a prototype after the user allowed the conceptual modes as prototypes. It is a Disc Arena match (`disc_arena.md`) with another soldier, its own title and a new mechanic, proximity uncloaking. Built, not run.

## Files

| File | What it holds |
|---|---|
| `C:\Westwood\SUN\MODES.INI` | `[SniperArena]`, mode 18: `Name=Sniper Arena (prototype)`, `ForceSide=GDI`, `DiscArena=yes`, `Rules=SNIPER.INI` and Disc Arena's forced lobby rules. |
| `C:\Westwood\SUN\SNIPER.INI` | Overlay: `[DSHP]` as in Disc Arena, the arena values in `[DiscArena]`, `[General] ProximityReveal=3`, `ProximityRevealStill=1.5`, the marksman (`[UMAGON]`), `[CAOLDWF] Capturable=no`. |
| `code/sniperreveal.h` | Pure arithmetic of the reveal: radii in leptons, the radius that applies, the distance test. |
| `tests/sniperarena` | Asset-free test of it (ctest `sniperarena`). |
| `code/sniperarena.h/.cpp` | `SniperArena::Proximity_Reveals`. |
| `code/rules.h/.cpp`, `code/saveload.cpp` | `RulesClass::ProximityReveal`, `ProximityRevealStill` (leptons), read from `[General]` and re-read after a load like the other behaviour keys. |
| `code/techno.cpp` | The reveal joins the sensed-cell test in `Is_Sensed_By_Player`, `Is_Sensed_By_House`, `Is_Stealth_Hidden_From`, the raw branch of `Visual_Character` and the cloak branch of `Evaluate_Object`. |
| `code/gamemode.h/.cpp` | `[DiscArena] Title=` (`GameModes::Arena_Title`), used in the arena announcements. |
| `code/hud.cpp` | The arena strip and score card label read the title in capitals. |

## Match

| Key (`[DiscArena]` in SNIPER.INI) | Value |
|---|---|
| `Title=` | Sniper Arena |
| `Unit=` | UMAGON |
| `MatchMinutes=` | 10 |
| `WaveSeconds=` | 30 |
| `FirstDrop=` | 4 |
| `WaveDrop=` | 4 |
| `Cap=` | 6 |
| `Points=` | 1 |

The marksman is the Umagon with `Cloakable=yes`, `Armor=none`, `Strength=100` and `TiberiumHeal=no`. Her `Sniper` rifle does 150 against no armour, so one hit kills; it fires every 4 game seconds at 6.75 cells. Everything else (drops by dropship, points per kill, team table, clock, sudden death, the computers' hunt, no elimination before the end) is Disc Arena's, unchanged. `Title=` defaults to `Disc Arena`, so Disc Arena is unchanged.

## Proximity uncloaking

`[General] ProximityReveal=` and `ProximityRevealStill=`, in cells (0-10; code default 0, off). A cloaked unit or soldier (`Cloak` not `UNCLOAKED`; never a building) is revealed to a house while that house has a ground unit or soldier within `ProximityReveal` cells of it if it is moving (its locomotor reports movement), or within `ProximityRevealStill` cells if it stands. The spotter must be on the map, alive and not `Insignificant`; it may itself be cloaked, since in the arena every soldier is. The owner and its allies are not revealed to. Distances are centre to centre in leptons, `dx*dx + dy*dy <= R*R` in 64-bit integers, over the cells within the radius, ground and bridge occupiers, in fixed order.

Revealed means the same as standing on a cell that house senses: drawn shadowy, targetable by its units, shown on its radar, and drawn in the GPU world view (which asks `Is_Sensed_By_House`). It does not uncloak the unit for anyone else. The test is computed on demand from positions and movement, which are synchronised, so it adds no per-object state, no save data and no CRC entry. With both keys 0 it returns at once; only the Sniper Arena overlay sets them.

## The computer's soldiers

While `ProximityReveal` is above 0, a computer's arena soldier with no target and no destination that stands still is sent to the cell of the nearest living enemy arena soldier (`Arena_House_AI`, gamemode.cpp; squared lepton distance, `Infantry` order, the first of equals). It cannot shoot until the enemy is revealed to it, and it is revealed first because it moves. Without this the computers stand cloaked where they land on the Classic and CnCNet rulesets, and a match between them stays in sudden death. Disc Arena never sets the key and is unchanged.

## Save and CRC

The match state is Disc Arena's (saved from `0x00021D`, `Arena_CRC`). The two rules values are not saved; they are re-read from the ruleset and the mode overlay after a load, like `ProneHoldDetection`. No new save format, no new event.

## Limits and what is left out

- The camping reveal (a soldier still and silent for 45 s pings on every radar, AS-4): not built.
- The paper's 3-second "recently fired" window: firing already uncloaks, so the moving/standing test alone decides.
- Proximity uncloaking stays out of YRPARITY.INI (AS-2) until the mode has been played.
- An attacker keeps its target (`TarCom`) through the target's recloak while the proximity reveal holds (`TechnoClass::Detach`). A unit's move target (`NavCom`) on a cloaked object is still cleared by the stock sensed-cell test in `FootClass::Detach`, and aircraft and super weapon target filters use only sensed cells. Neither matters in the arena (no aircraft, no super weapons).
- No mode-specific marksman art or name: she is the Umagon.
- As in every stealth mode on lockstep, a modified client can draw cloaked units.

## In game

Skirmish, Sniper Arena (prototype), against two computers. The tracker reads SNIPER ARENA. Four marksmen land and cloak. Walk one towards an enemy: it should appear (shadowy) on the enemy's side and be shot from about 3 cells; stand it still and an enemy must come within 1.5 cells to see it. One hit kills; each kill scores a point; the top score at 10 minutes wins.

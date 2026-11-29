---
title: Sole Survivor shrinking zone
summary: "Shrinks the playable ground of a one-life Sole Survivor match in phases and destroys whatever stays outside the safe zone for too long."
category: multiplayer-networking
keys: []
related:
  - type: system
    id: crates
  - type: system
    id: observers
  - type: system
    id: map-visibility
  - type: format
    id: save-games
---

Sole Survivor gives every player one unit and no base. With the shrinking zone on, a circle of safe ground starts as the whole map and closes in phases until nothing is safe, so a match always ends. A player whose every unit is gone is out by the mode's own rule, and the last team standing wins.

The zone applies to Sole Survivor with one life (`RespawnSeconds=0`). Sole Survivor: Deathmatch respawns players and ends on a kill count, so it has no zone. The lobby shows a "Shrinking zone" row for the mode, on by default; the host turns it off for a match. A save made before the zone existed (save format 0x00023A or older) loads with it off.

## The zone

The zone is a circle in cell space, which draws as the usual 2:1 ellipse on the ground. The first zone is the circle through the corners of the play area. Each phase has a wait, in which the next zone is already marked, and a shrink, in which the boundary moves smoothly to it. Each next zone lies inside the current one. Its centre comes from the synchronised random generator on the frame the wait begins, pushed away from the middle of the current zone so the last zone does not always end at the map centre. A zone must hold at least `MinLand` cells of the movement zone the starting units stand on, so it always contains ground the players can reach; a pick that fails is drawn again, and after twelve failures the centre moves to the nearest such cell. After the last phase the zone collapses to nothing.

The zone runs on simulation frames and is identical on every machine. Settings are seconds at the match's frame rate, which the zone samples once when it starts.

## Outside the zone

A unit, aircraft or structure of a playing house whose position is outside the boundary starts a timer of its own. Passengers count with their transport; underground and burrowed units count by their position. While outside, an object loses a share of its full health each second (rising to twice that as the timer runs down), and when it has been outside continuously for the kill time it is destroyed. Coming back inside holds the timer for the recovery time and then clears it. Later phases have shorter kill times and heavier damage. Neutral and civilian objects, and Tiberium, are unaffected. Crates are placed only inside the zone the next shrink leads to.

Zone deaths credit nobody. If the objects destroyed on one frame are the last of every team, the team that most recently had an object inside the zone keeps its objects and wins; on equal frames the team with the lowest house index wins. Once one team is left the zone stops.

## Settings

The settings are in the mode's rules file, `SOLESURV.INI`, section `[ShrinkingZone]`, and are part of the match hash: players with different files cannot start together.

| Key | Default | Meaning |
|---|---|---|
| `ShrinkingZone` | yes | The mode plays with the zone. |
| `Preset` | yes | Scales every wait and shrink time to the map and the player count. |
| `Phases` | 7 | Shrinks before the final collapse, 1 to 12. |
| `FirstWait` | 120 | Seconds before the first shrink. |
| `Wait` | 60,55,50,45,40,35,30 | Seconds each later stage waits. |
| `Shrink` | 45,45,40,40,35,35,30,25 | Seconds each boundary move takes, collapse last. |
| `Size` | 78,72,68,64,62,60,55 | Percent of the previous radius. |
| `Kill` | 40,35,30,25,20,15,12,10 | Seconds outside before destruction. |
| `Damage` | 1,2,3,4,6,8,12,16 | Percent of full health lost each second outside. |
| `RecoverySeconds` | 3 | Seconds inside before the timer clears. |
| `MinRadius` | 5 | Smallest zone before the collapse, in cells. |
| `MinLand` | 12 | Cells of starting ground a new zone must hold. |
| `Warhead` | Super | Warhead of the damage. |

A list may be shorter than the stages; its last value repeats. With the preset, wait and shrink times are scaled by the square root of the first circle's radius against a 100 cell map, and by 4 percent per player either side of four (never below 88 or above 120 percent), within 50 to 200 percent. Kill and damage settings are not scaled. A four player map with a 100 cell radius takes 730 seconds from start to the end of the collapse, plus the kill time; a small two player map (radius 60) 507 seconds (8.5 minutes), and a large eight player map (radius 150) 1023 seconds (17 minutes), against 730 seconds (12.2 minutes) for the medium map.

## What the players see and hear

In the GPU world view the boundary is a wall of light on the ground with a dark edge, a bright core and a faint top, the ground outside is tinted red, and the next zone is a thinner dashed outline. Both show on the radar. The strip at the top of the view shows the zone number, the time until the next shrink or until it stops, and, when a unit of the player's team is outside, the least time left. An arrow points toward the zone then, and each exposed unit shows the seconds left beside it. Observers and players who are out see all of this for every team. Text notices mark each phase, and the stock lines "Thirty seconds remaining", "Ten seconds remaining" and "Unit lost" are spoken for the shrink countdown and for a unit lost outside the zone.

Computer players move any unit outside the next zone into it, one after another while the zone is only marked and all at once once it moves, and ignore crates outside it. They do not plan routes around the outside and do not leave a fight to retreat.

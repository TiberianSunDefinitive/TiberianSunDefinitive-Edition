---
title: Keep the program running in rare moments of a match
category: fix
release: 26.12.20
targets:
- type: key
  id: WallTower
  effect: changed
- type: event
  id: TEVENT_ENEMY_IN_SPOTLIGHT
  effect: changed
- type: event
  id: TEVENT_ENEMY_IN_SPOTLIGHT_REPEATING
  effect: changed
---

The program could stop in these moments, and play goes on now:

- A second construction yard of a computer player finishes a `WallTower` for which the base plan has no open entry.
- A soldier with a jump jet dies as he lands, an aircraft is destroyed as it lands, or a trigger destroys a vehicle on a bridge that falls.
- Of two high bridges that stand side by side, one falls and a blast hits the other.
- A player sells the only factory of a kind while it builds and switches its power before it is gone, or presses a build key of the grid after the factory has gone.
- A searchlight sees a unit in the Firestorm mission "Tratos' Final Act".

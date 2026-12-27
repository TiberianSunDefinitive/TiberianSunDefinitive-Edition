---
key: Official
scope: scenarios-2
label: Starting-point selection
when_omitted:
  kind: value
  value: "no"
---

```ini title="map file"
[Basic]
Official=yes
```

In a multiplayer or skirmish game — and not on a generated random map — the same assignment decides which of the placed waypoints `0` through `7` the [start positions](/systems/starting-forces/#the-start-position) are drawn from, when no seat in the launch file named a position by number. Those waypoints are the pool each house draws from: the first house takes one at random, and every house after it takes whichever open one lies furthest from those already held.

Marked official, the pass draws from waypoint `0` onward for as many as there are players and computer players together, or for however many are placed without a gap, whichever number is larger; a placed waypoint past that run is not drawn from. Left at the default, every placed waypoint is drawn from. A seat that named a position makes every placed waypoint eligible whatever this assignment says.

A house left over once the eligible waypoints have all been taken starts on a random cell of open ground, found as the scenario finishes loading.

The search ends after 400 tries, counted over all such houses together, and [`RankedRandomStartPositions=yes`](/keys/rankedrandomstartpositions/) puts a limit of its own in place of that. A house it finds no cell for starts at the center of the map.

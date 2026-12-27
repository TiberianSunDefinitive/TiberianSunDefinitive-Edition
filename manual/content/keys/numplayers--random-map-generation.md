---
key: NumPlayers
scope: random-map-generation
label: Players the map is built for
see_also: [Width, Height, Seed, TiberiumLayout, Tiberium]
when_omitted:
  kind: unchanged
  note: The read passes the current setting through, and the generator's settings outlive one map, so an omitted assignment keeps whatever the last map built in this session left behind.
---

The figure is the number of start points the generator must find, and it also chooses the row of the size tables that [`Height`](/keys/height/#scope-random-map-generation) interpolates within, so it decides how large a map of a given size index comes out. [Map seed files](/formats/map-seed/) covers the section it is written in.

```ini title="map seed file"
[RandomMap]
NumPlayers=4
Width=2
Height=2
```

Finding the start points comes late in generation, after the terrain and its regions are settled. Fifteen candidate cells per player are gathered from the largest regions reachable from one another, the most widely separated of them are taken, and the first of those become the start points. Each start point then has to flood exactly four hundred clear cells around itself; if any player's flood runs dry sooner the start points are all discarded and picked again from the next state of the random sequence — the terrain itself is kept. At most twenty selections are made on one terrain. Where none of them fits, the map is laid out again on fresh terrain, up to four times, and after that the map does not load, so a player count that finds no room needs another [`Seed`](/keys/seed/) or a larger map.

The figure reaches the tiberium as well. The spread that supplied the start points supplies the map's tiberium fields from what is left over, and the amount of tiberium each field is grown to is multiplied by the player count, so a map built for more players is not left thinner. [`TiberiumLayout`](/keys/tiberiumlayout/) covers how many fields there are, which the player count does not change.

The figure is held to `2` through `8`, and one outside that range counts as the nearer end. Only a Sole Survivor game takes a larger one, up to the number of players the mode seats, and it builds the eight-player map for them.

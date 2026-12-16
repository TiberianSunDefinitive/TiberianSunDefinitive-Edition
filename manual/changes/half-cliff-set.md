---
title: Half-height cliff set with its own ramp pieces
category: feature
release: 26.12.17
targets:
- type: key
  id: HalfCliffSet
  effect: added
- type: key
  id: HalfCliffRamps
  effect: added
- type: key
  id: HalfCliffSight
  effect: added
- type: key
  id: CliffBackImpassability
  effect: changed
- type: format
  id: theater-control
  effect: changed
---

The temperate and snow theatres gain a second cliff set whose faces are two levels tall: the forty shapes of the cliff set at half the height, and eight ramp pieces that carry a two-cell lane through such a cliff. A map maker places them by hand, and the random map generator builds free-standing half-height plateaus with them.

Both sets have fixed tile numbers that are the same in every theatre, 1300 to 1339 and 1340 to 1347, read after the theatre's own sets and the generated ground sets. No existing tile number moves, so stock maps and saves are unchanged. A map that uses the sets needs this release or later: an older game, or a theatre file without the two sections, draws other ground in their place and the debug log of this release names the loss.

A half cliff closes the row of cells behind and beside its top edge as a full cliff does: with `CliffBackImpassability=2` a flat cell that has a rock cell of either set two or more levels above it, among five of the six neighbours the full cliff rule tests, becomes rock, so no unit stands there and nothing is built there. The row is one cell deep, which is what a face of two levels hides. Only cells next to the two sets are affected. A unit at the foot of a half cliff loses half of the ground on top that a full cliff would hide from it (`HalfCliffSight`, 50 by default); a full cliff hides its top as before. Both rules change play only on maps that hold the sets.

The multiplayer match check now covers the loaded theater's control file and the tile files of both sets, with their lettered alternates. Two machines whose `TEMPERAT.INI` or `SNOW.INI` differ, or whose half cliff pieces differ by one byte, are refused at the first sync as a rules mismatch instead of playing on different ground. Pavement levelling does not lower a cell into the row a half cliff closes.

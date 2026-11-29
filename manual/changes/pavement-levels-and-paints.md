---
title: Level the ground with pavement and paint it over an area
category: feature
release: 0.2.22
targets:
- type: key
  id: PaveLevels
  effect: added
- type: key
  id: PaveLevelReach
  effect: added
- type: key
  id: PaveLevelCost
  effect: added
- type: key
  id: PaveMaxSpan
  effect: added
- type: key
  id: PaveSlopeSpan
  effect: added
- type: key
  id: LevelsTerrain
  effect: removed
- type: key
  id: LevelRate
  effect: removed
- type: key
  id: LevelAnim
  effect: removed
- type: key
  id: LevelCharges
  effect: removed
- type: key
  id: LevelCooldown
  effect: removed
- type: system
  id: production
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Under the Definitive ruleset, pavement (`GAPAVE`) replaces the excavator. A click places the 4x4 pad
as before but first levels its footprint, at once, to the height of the cell under the pointer, for
`PaveLevelCost=` credits (`10`) per levelled cell. A drag paints the rectangle between the press and
the release, at most `PaveMaxSpan=` cells a side (`16`), levelled to the start cell's height and paved
at once, for the pad's price per pad's worth of paved cells (75 for every 16 or part) plus the level
fee; the pad stays on the cursor. A corner moves at most `PaveLevelReach=` levels (`2`), ground
outside the plan slopes at most `PaveSlopeSpan=` cells out (`4`), and cells under structures, trees,
walls, Tiberium, crates, bridges, water, cliffs, roads and pavement never move. Units ride the new
ground. A plan short of credits is refused whole. Computer players do not level or paint.
`PaveLevels=yes` (default `no`) turns this on for a type and is read only under the Definitive
ruleset; the drag is the new network order `PAVE_PLAN` (49). The excavators `GEXC` and `NEXC` and
their levelling keys are gone. Saves from this version carry the five keys (format `0x000232`); an
older save loads with the keys off, and any excavator on its map leaves the game as it loads. Classic and CnCNet are
unchanged.

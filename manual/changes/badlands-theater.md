---
title: Add the Badlands theater and random maps
category: feature
release: 26.12.20
targets:
- type: key
  id: Theater
  effect: changed
- type: key
  id: Biome
  effect: changed
- type: key
  id: WaterAmount
  effect: changed
- type: format
  id: theater-control
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

Random map setup offers Badlands when its theater files are installed. Use `[Map] Theater=BADLANDS` in a map or `[RandomMap] Biome=7` in a seed file.

The generator skips open seas. It tries to place a seasonal wash at `WaterAmount=1` through `64` if the dry river tiles are available, or a perennial river at `65` and above. It favors dense vegetation along the banks, mutated desert plants near Tiberium, and crystal veins and venting hoodoos along cliffs.

Large green and blue Tiberium outcrops grow only against cliff faces on newly generated maps. Handcrafted maps and previously saved maps keep their existing placements.

Heavy rain can close Badlands washes for twelve seconds after a three-second warning. Bridge decks stay open, and stranded ground units try to reach a bank, taking damage until they do. Units may cross and fight in a dry wash, but nothing can be built, deployed or mined there. Older saves start dry.

Random maps can now include sandstone arches, painted cliff bands, stepped hills, salt pans, road tunnels and a quarry railway. The generator checks the route from every start with the wash closed.

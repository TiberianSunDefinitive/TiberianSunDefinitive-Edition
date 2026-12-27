---
key: CrystalTile
summary: Tile set whose first tile is a theater's plain crystal ground.
see_also: [ClearToCrystalLat]
when_omitted:
  kind: value
  value: "-1"
  note: No tile set is selected, so the role stays unresolved.
---

Only the set's first tile is used, as the unbroken crystal that [`ClearToCrystalLat`](/keys/cleartocrystallat/) blends against and the tile a crystal cell reverts to when crystal surrounds it.

The random map generator places crystal on mutated maps, which are built in the temperate theater, and with the Firestorm addon in a few patches on Pacific Northwest maps. It floods a spread of cells with this tile, then makes up to five random draws among those cells, dressing each drawn cell that is still plain crystal — and not reserved for something else — with a crystal terrain object.

---
title: Let the ground vents of the Pacific Northwest poison infantry a little
category: feature
release: 26.12.20
targets:
- type: key
  id: GasVent
  effect: added
- type: format
  id: theater-control
  effect: changed
- type: key
  id: HdArtwork
  effect: changed
---

The ground vents near Tiberium in the Pacific Northwest let off a puff of gas every 45 seconds or so. Infantry without protection loses 4 strength in each of its four seconds and always keeps 30 percent; vehicles, cyborgs, the native animals and everybody Tiberium does not hurt are safe. A TerrainType becomes such a vent with `GasVent=yes`, and `[GasVents]` in the theater's control file or in a map sets the damage, the pace and the reach. `Damage=0` turns it off.

The mouths of the Tiberium growth on cliffs, bogs and shores cough up small rags of gas now and then too, one mouth of a cluster after another, more often at night, near Tiberium and in an ion storm. That gas is drawing alone and hurts nobody.

---
title: Add one-shot super weapon crates to Sole Survivor
category: feature
release: 0.2.4
targets:
- type: system
  id: crates
  effect: changed
---

`[Powerups]` reads three new entries, `IonCannon=`, `MultiMissile=` and `ChemMissile=` (share,
animation, no data value). They are drawn only in Sole Survivor modes; elsewhere their shares do not
count and the crate draw is the same as before. The house of the unit that finds one gets that super
weapon once, charged, with its sidebar button and ready announcement; it does not need a building, is
kept when the unit dies, is gone after it is fired, and is taken away when the house is defeated. A
kind the house already holds, or one the active rules do not define, is left out of the draw. An
entry the rules do not name has share 0. The Sole Survivor overlay sets 4 each and sets `ICBM=` to 0.

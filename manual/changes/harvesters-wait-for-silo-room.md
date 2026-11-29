---
title: Harvesters wait for silo room clear of the refinery bays
category: balance
release: 26.11.4
targets:
- type: system
  id: tiberium
  effect: changed
---

A harvester whose house has no room for its whole load keeps the load and waits, as in 0.2.37, but now parks
at a free cell at least three cells clear of every refinery's pad lane, so it never blocks a bay or its
approach. It docks again in line order, nearest the pad first, once the silos can take the load. A
harvester that stands in front of a bay when the silos fill drives clear of it. A harvester that cannot find a
cell clear of the lanes takes the nearest free cell it can, rather than standing on the pad. Only a human
player's harvesters wait; the silo capacity stays doubled. This replaces the 0.2.38 change that unloaded into
full silos and lost the excess.

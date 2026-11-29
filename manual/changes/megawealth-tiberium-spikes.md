---
title: Megawealth plays every map without Tiberium
category: feature
release: 0.2.0
targets:
- type: system
  id: tiberium
  effect: changed
- type: system
  id: starting-forces
  effect: changed
---

A Megawealth match (`Economy=Derricks` in `MODES.INI`) now converts the map when it starts. Every Tiberium tree becomes one Tiberium Spike at or beside its cell, and every Tiberium field of 8 cells or more that no tree feeds gets a spike of its own. Then all Tiberium and the trees are removed. For the rest of the match no Tiberium can grow, spread or be seeded, whatever the source. Veins and veinholes are not Tiberium and stay. This works on every map, generated maps included, and writes no files. Only a map whose Tiberium gives fewer spikes than there are players still gets the spikes the mode places around each start position.

Computer players in Megawealth no longer sell their base to raise money for a refinery they cannot build.

The Tiberium Spike (`TSPIKE`) is now defined once, in `TSPIKE.INI`, which Megawealth and Orbital Drop both load. A mode's `Rules=` key now takes a comma-separated list of rule files, applied in order.

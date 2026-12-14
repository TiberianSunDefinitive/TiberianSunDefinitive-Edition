---
title: A crate no longer "arrives" over water
category: fix
release: 26.12.13
targets:
- type: system
  id: crates
  effect: changed
---

Tiberian Sun has no water crate, and a crate cannot be put down on water, a cliff or a cell something stands on. A random crate that picked such a cell used to play its arrival effect there with no crate, and its slot counted as a crate on the map until it expired, so the map carried fewer crates than it should. It now picks another cell, and the effect plays only where a crate lands. The amber warning ring before a crate expires, and the arrival burst with its light, are drawn only on a cell that holds a crate.

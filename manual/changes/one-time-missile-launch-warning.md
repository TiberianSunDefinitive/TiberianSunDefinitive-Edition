---
title: A missile from a crate is announced like a silo launch
category: fix
release: 26.12.13
targets:
- type: system
  id: superweapons
  effect: changed
---

A cluster or chemical missile that a house fires from a one-time grant (the missile crate) flies in from the edge of the map, with no silo to open. It was launched in silence: the "Missile launch detected" warning was spoken only when a silo fired. It is now spoken for these missiles too, to the same players as a silo launch: everyone but the player who fired it.

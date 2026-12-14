---
title: Empty Orbital Drop dropships leave in one climb
category: fix
release: 26.12.13
targets:
- type: system
  id: aircraft-operations
  effect: changed
---

An Orbital Drop dropship that has unloaded now climbs once and flies off the map. Before, a computer player's periodic "everybody hunt" order also reached its dropships; an unarmed dropship cannot hunt, so it dropped into idle, landed on the nearest open cell and started its exit again, rising and settling over and over near the drop zone (seen most on Grand Canyon). Unarmed loaned dropships outside a team (Orbital Drop, Disc Arena and Horde deliveries, support-power transports) no longer take that order. On the way out a dropship that is leaving the map also keeps its cruise height: it no longer sinks toward the exit point or follows the ground down into a canyon.

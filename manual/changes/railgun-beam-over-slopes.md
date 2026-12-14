---
title: Railgun beams no longer stop short when fired down a cliff or up a slope
category: fix
release: 26.12.14
targets:
- type: system
  id: projectile-flight
  effect: changed
---

A railgun beam stopped gathering targets as soon as it crossed a cell higher than its impact point, so a shot from a cliff top at a target below, or up a slope, could end in the ground and hit nothing. The beam now stops only where the ground rises above both its start and its end by more than half a level. This changes which targets a railgun hits, so games are not compatible with older builds.

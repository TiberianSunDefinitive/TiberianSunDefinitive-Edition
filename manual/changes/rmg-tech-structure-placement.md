---
title: Place random map tech structures by role, fairness and setting
category: feature
release: 0.2.0
targets:
- type: system
  id: map-generation
  effect: changed
---

Under the Definitive rules, generated maps no longer put tech structures in
the towns' building pool, so a settlement cannot fill up with hospitals. A
separate pass spreads them across the capturable tech roles the rules define,
caps each role (one each up to four structures, two above), places each site
at an equal land path distance from every start or as a mirrored pair on a
two-player map (between two neighboring starts when a larger map has no such
site), and only where the role fits: hospitals at settlements, mech
bays by a road, the Armory and the Civilian Array clear of buildings.
`[General] TechStructureSpacing=` (default 32 cells) keeps two of one role
apart. A tech type with no art in the map's theater is not placed. Maps from
an existing seed differ from before.

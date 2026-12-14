---
title: Meat Grinder's starting army starts veteran on every map
category: fix
release: 26.12.13
targets:
- type: system
  id: veterancy
  effect: changed
---

Meat Grinder's starting army was made rookie on every map that states
`[SpecialFlags] InitialVeteran=no`, which every shipped map does, because the map's flag was read
over the mode's veteran start just before the army was created. The mode's start now takes effect
on every map, random maps included, and it makes the starting army veteran (one chevron), as the
mode's description says; Elite is left to earn in play, on a unit's fourth kill of a unit of its own
price. A map that itself says `InitialVeteran=yes` still starts its army elite, in every mode. Other
modes still follow the map.

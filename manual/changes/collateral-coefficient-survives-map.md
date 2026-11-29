---
title: A map section keeps the collateral damage coefficient from the rules
category: fix
release: 26.11.1
targets: []
---

A map that overrides some other key of a unit, building or aircraft type no longer resets that type's `CollateralDamageCoefficient=` to its built-in default. This changes the simulation.

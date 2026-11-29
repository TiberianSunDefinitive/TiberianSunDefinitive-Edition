---
title: Save tour battles and fix their settings
category: fix
release: 0.2.0
targets:
- type: system
  id: world-domination
  effect: changed
---

A saved tour battle now keeps its territory, so loading it counts the result
for that territory, and loading any other save leaves the tour. Saves also
keep the Weather option. Tour battles always use the Definitive ruleset, the
standard AI style, no capture the flag or ghosts, and fixed tech structures,
and they carry the territory's name. With `Superweapons=no`, superweapon
structures and the types that need them can no longer be built.

---
title: Firestorm walls hide damage
category: feature
release: 0.2.39
targets:
- type: system
  id: laser-fences
  effect: changed
---

A Firestorm wall section looks the same at any health, active or not. It no longer shows fire, smoke, sparks, burn glow, damage marks or heat shimmer as it loses strength. Its strength, the damage it takes and when it is destroyed are unchanged, and ordinary walls and gates still show damage as before. Because the smoke, sparks and fire an injured section used to start are no longer created, those draws no longer take their share of the game's random numbers, so a replay recorded in an earlier build does not follow a game that damaged a Firestorm wall.

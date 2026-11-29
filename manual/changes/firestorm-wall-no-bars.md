---
title: Firestorm wall sections show damage but no bars
category: fix
release: 26.11.4
targets:
- type: system
  id: laser-fences
  effect: changed
---

A Firestorm wall section shows fire, smoke, sparks and burn glow as it loses strength again. It draws no selection box, health bar or pips, as an ordinary wall. It can still be sold, and it is still powered and toggled with the rest of the Firestorm defense. This reverses the 0.2.39 change that hid Firestorm wall damage: an injured section again starts its smoke, sparks and fire, and those draws take their share of the game's random numbers again, so a replay recorded in 0.2.39 or later up to 26.11.3 does not follow a game that damaged a Firestorm wall.

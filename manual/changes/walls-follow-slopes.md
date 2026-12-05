---
title: Walls on sloped ground follow the slope
category: fix
release: 26.12.1
targets:
- type: system
  id: rendering
  effect: changed
---

A wall section (sandbags, concrete, Nod wall, Firestorm wall, fences) standing on sloped ground was drawn flat, lifted half a level on a straight ramp and not at all on other ramps. It is now drawn along the ground: each thin column of the wall is lifted to the height of the ground under the wall's run, so its foot and top follow the slope and meet the neighbouring section on flat ground at the shared cell edge without a step. Straight, corner, inside-corner, steep and double ramps are all handled; a T or cross piece takes the mean of its two arms. The shadow and the rise animation follow the same slope. Drawing only: placement and the game are unchanged.

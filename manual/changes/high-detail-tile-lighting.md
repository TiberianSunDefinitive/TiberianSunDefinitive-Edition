---
title: Keep high-detail lighting tints exact
category: feature
release: 0.2.0
targets:
- type: key
  id: DetailLevel
  effect: changed
---

High detail no longer rounds cell lighting tints before picking a tile drawer,
so neighboring shades keep their own color. Vehicles, infantry, aircraft, and
structures use that cell's brightness and its color tint, so a lamp that
lifts or colors the terrain lifts or colors them with it.

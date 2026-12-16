---
title: Maps can hold 32,767 waypoints
category: feature
release: 26.12.17
targets:
- type: key
  id: Waypoint
  effect: changed
- type: key
  id: HomeCell
  effect: changed
- type: key
  id: AltHomeCell
  effect: changed
---

The limit was 101. Waypoint labels now run past two letters, and a number or label outside the range names no waypoint instead of reaching past the list.

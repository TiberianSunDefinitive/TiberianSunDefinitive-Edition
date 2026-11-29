---
title: Campaign Civilian Arrays are plain buildings again; the threat sensor is its own type
category: fix
release: 0.2.35
targets:
- type: system
  id: capture
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

The capturable Civilian Array with the threat sensor is now its own building type,
`CASENSOR`, with the original array's art, name and stats. It carries
`ThreatSensor=yes`, `Capturable=yes`, `TechBuilding=yes` and the Civilian Array
capture line. The random map generator places it, and in skirmish and multiplayer a
map's `CAARAY` is placed as `CASENSOR`.

The original `CAARAY` is back to the original rules: no threat sensor, not a
tech building, capturable only where a campaign map makes it so, and the generic
"Building captured" line. A campaign mission's captured TV station or
control station is no longer a threat sensor.

---
title: Show the garrison holder's colour on the roof and barricades, and sound garrison changes
category: feature
release: 0.2.20
targets:
- type: key
  id: GarrisonEnterSound
  effect: added
- type: key
  id: GarrisonJoinSound
  effect: added
- type: key
  id: GarrisonLeaveSound
  effect: added
---

A garrisoned civilian structure shows its holder's house colour on the window barricade plates and, for structures
with a designed flat roof, on the roof's parapet band and rooftop fixtures. Walls and sandbags keep their own colours.

`GarrisonEnterSound=`, `GarrisonJoinSound=` and `GarrisonLeaveSound=` in `[AudioVisual]` name the sounds played at the
structure when it is taken, when each further soldier joins, and when soldiers leave or die inside. A missing key is
silent. The Definitive ruleset sets all three; Classic and CnCNet cannot garrison structures and are unchanged.

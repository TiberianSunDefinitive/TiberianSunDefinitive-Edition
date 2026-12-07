---
title: The Buggy's car mode drives curves between cell centres
category: fix
release: 26.12.9
targets:
- type: key
  id: WheeledCarTurn
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
---

With `WheeledCarTurn` on in Developer mode, the Buggy no longer snaps or rubberbands on move orders. It drives a curve from its actual position and heading through each cell centre, slows for tight curves, and brakes into a stop. A turn of more than 90° becomes a short reverse or a three-point turn in its own cell. Car mode now only runs in campaign and skirmish games.

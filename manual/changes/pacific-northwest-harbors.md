---
title: Lay small harbors on random maps of the Pacific Northwest
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
- type: format
  id: theater-control
  effect: changed
---

Random maps of the Pacific Northwest can have small harbors: a village with a quay, a wharf on piles, floating docks and a breakwater, a wharf before a cannery, or a landing with a boat ramp. Derelict boats lie in them, moored, sunk or on the beach. Units drive onto the wharves over a slope, and soldiers can enter the net sheds and ice houses. A harbor closes no way on land or water, and every side of a symmetric map gets the same one. A `[Harbors]` section in the theater control file lists the boats and sheds; a theater without one generates the same maps as before.

Open water with its waves and reflections is drawn below the deck of a wharf, and round a boat that lies in it. With HD artwork on, the deck shades that water, and its piles are mirrored in it with foam round them.

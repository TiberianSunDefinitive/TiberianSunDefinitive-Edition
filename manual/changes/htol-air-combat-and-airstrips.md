---
title: Fixed-wing air-to-air dogfights and 10x5 airstrips
category: fix
release: 26.12.20
targets:
- type: system
  id: aircraft-operations
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

Under the Definitive rules, fixed-wing aircraft (`HTOL=yes`) can now pursue and fight airborne targets instead of refusing airborne destinations and looping without firing. A fixed-wing fighter leads an airborne enemy at full cruise speed and altitude, fires in range and within the forward cone, presses pursuit when behind an enemy's tail, breaks off asymmetrically by crossing geometry when closing head-on or abeam, comes round for varied passes, and returns to base when empty or idle. Ground strafing runs and hovering aircraft are unchanged.

This also stops scrambled fixed-wing fighters from diving to ground height in mid-flight, limits automatic air-threat acquisition on guard to weapon range rather than full guard range, draws opposing fixed-wing aircraft clear of one another in the GPU world view, and aligns the drawn nose and bank angle with the flight path during turns without altering flight speed, turn rate or orbit radius.

The 10x5 GDI Airfield (`GAAIRS`) and Nod Airstrip (`NAAIRS`) join with four recessed bays per strip and the Nod Fury (`FURY`) fixed-wing fighter. Jets ride the lifts of the Nod strip, and the Firehawk X draws in its wheels after take-off.

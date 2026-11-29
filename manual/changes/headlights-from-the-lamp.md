---
title: Throw unit headlights from the lamp on the model
category: feature
release: 0.2.19
targets:
- type: key
  id: HeadlightOffset
  effect: added
- type: key
  id: HeadlightOnTurret
  effect: added
---

In the GPU world view, a unit's headlight starts at the lamp drawn on its model: its height above the ground,
its side offset and its distance ahead of the centre. A higher lamp throws its light further out and lights
nothing nearer than about its own height ahead. The Titan's lamp turns with its turret. The classic view is
unchanged.

Art keys under a unit's image or ID set the lamp by hand: `HeadlightOffset=forward,side,height` in leptons
(side to the unit's right; for a pair of lamps, half their spacing) and `HeadlightOnTurret=yes` to turn it
with the turret. Without them the lamp found in the art is used, or a height from the model's size.

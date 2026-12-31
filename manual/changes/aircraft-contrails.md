---
title: Aircraft leave contrails that linger
category: feature
release: 26.12.16
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view a healthy Orca, Orca Bomber, Orca Transport, Carryall, Banshee or fixed-wing aircraft at speed leaves a pair of pale contrails in the sky. They come off the hull where its shape sheds them, as wide as the exhaust there: the Orca's two rear fans, the Orca Bomber's wing fans, the aft lift ducts of the Orca Transport and the Carryall, and the trailing edges of the Banshee's crescent, whose trails are thinner and faintly blue. They replace the short streak that was fixed to the exhaust.

The vapour stays where it was laid, also after the aircraft has turned away, landed or been shot down. It starts as two dense lines that meander toward and away from each other, widen, merge and break up into loose puffs that drift apart and downwind, and it is gone after 150 simulation ticks (10 seconds at the normal 15 ticks a second, less at faster game speeds). An aircraft or jumpjet soldier that flies through it, the Harpy included, drags it along and tears it open.

A hovering aircraft lays none, nor does one at yellow health or worse, which trails smoke instead. A cloaked aircraft the player cannot see lays none and does not stir any, and no contrail shows under shroud or fog of war. The Harpy, a helicopter, leaves no contrail of its own. Contrails dim at night. With more than about a dozen aircraft trailing at once each trail is fainter, so that a fleet's do not hide the ground.

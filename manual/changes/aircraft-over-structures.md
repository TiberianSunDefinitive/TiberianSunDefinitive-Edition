---
title: Aircraft pass over structures instead of through them
category: fix
release: 26.12.15
targets:
- type: system
  id: aircraft-operations
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

An aircraft flying over a structure no longer vanishes into its art and reappears on the other side. Every structure is depth-keyed as if it were an endless upright box on its footprint's front corner, so an aircraft over or behind the footprint used to lose to any part of the art it overlapped, whatever the real heights. An aircraft is now drawn in front of every visible structure that is lower than it or behind it. Over a visible structure taller than its flight (city towers, the Temple of Nod, tall civilian blocks), it is drawn higher: it rises smoothly as it comes near the footprint, passes over the top with one height level to spare, and comes down again on the far side. Structures hidden from the player by stealth, shroud or fog of war do not lift aircraft. Its shadow (and any vehicle shadow carried beneath a Carryall) stays at the real position on the ground, while its selection box, health bar and Carryall cargo follow the drawn body. Only the body picture changes: flight height, weapons, shots, attached effects, order lines, targeting and the paths aircraft take stay at the simulated flight position. This applies to the GPU world view and the classic view.

---
title: Stop ion storm and ambient sound effects when leaving a match
category: fix
release: 0.2.36
targets:
- type: system
  id: ion-storms
  effect: changed
---

Leaving a match for the main menu, clearing a scenario, or finishing a game now stops all active
spatial emitters and looping sound effects, resets ambient and unit-chatter state, and keeps the
ion-storm end path from restarting scenario music when no scenario player is active.

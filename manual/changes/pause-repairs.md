---
title: Repairs wait for credits instead of stopping
category: balance
release: 26.12.17
targets:
- type: key
  id: PauseRepairs
  effect: added
---

Under the Definitive rules, a human player's repair now stays on when the credits run out and continues when there is money again. Its wrench blinks meanwhile. `PauseRepairs=no` restores the old behavior. This changes the simulation.

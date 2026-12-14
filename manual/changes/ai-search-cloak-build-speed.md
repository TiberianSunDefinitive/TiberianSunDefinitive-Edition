---
title: Computer search expects stealth bases sooner in fast-building modes
category: fix
release: 26.12.14
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

A computer player expects that a stealth generator may hide an enemy base from a frame that now follows the match's build speed: 8,000 frames at the normal build speed, 3,000 in Meat Grinder. From then on it sends a sensor where an ordinary scout saw nothing. Campaign missions play as before.

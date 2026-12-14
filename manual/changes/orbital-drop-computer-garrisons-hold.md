---
title: Orbital Drop computer garrisons hold their drop zones
category: fix
release: 26.12.13
targets:
- type: system
  id: ai-team-production
  effect: changed
---

In Orbital Drop a computer player's ground units now stay in the drop zones it sends them to. The computer has no refinery in this mode, so whenever its credits were below a refinery's price, about every seven seconds, its "raise money" emergency sent every ground unit to hunt, garrisons and engineers included, and the zones emptied again. That emergency no longer runs in Orbital Drop, as the fire sale already did not. Units the zones do not need still go hunting, and the endgame still sends everything. That order also made the computer's units treat every house but its chosen enemy as the least worthy target for the rest of the match; without it, they pick targets by threat, whoever owns them.

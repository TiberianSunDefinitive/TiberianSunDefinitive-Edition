---
title: Resume active movement orders after EMP stun ends
category: fix
release: 26.12.9
targets:
  - type: system
    id: emp-pulse
    effect: changed
---

Powered vehicles, cyborg infantry, and aircraft—including subterranean vehicles finishing a dig abort or emerge step, patrolling objects with queued legs, grounded aircraft, grounded jumpjets, guard-leash or scatter moves, and steps finished mid-coast—retain their active navigation target and queued route while EMP-stunned and resume traveling once stun and any overlapping immobilization end. Hover vehicles ignore move orders while stunned even while still off the ground.

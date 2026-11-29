---
title: Ignore passive houses when checking skirmish team victory
category: fix
release: 0.2.36
targets:
- type: system
  id: leaving-a-match
  effect: changed
---

Skirmish defeat checks now always skip passive houses such as `Neutral` and `Special` when testing
whether every remaining active house is mutually allied. Allied teams now win as expected once all
enemy combatants are defeated.

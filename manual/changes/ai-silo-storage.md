---
title: Computer players keep harvested Tiberium in storage and build silos
category: fix
release: 26.12.17
targets:
- type: system
  id: ai-base-building
  effect: changed
---

A skirmish computer player on the new AI is now bound by Tiberium storage exactly as a human player is: what its harvesters bring in is stored in its refineries and silos up to their capacity, and its harvesters wait by the refinery when there is no room, instead of every load being paid straight into its credits. When fewer than two full harvester loads still fit, it puts a silo at the front of its build plan (at most ten standing), so the rule does not stall its economy. Computer players that defend in Horde Defence, co-op or versus, follow the same rule and build silos the same way; the horde itself is no player and has no storage. The difficulty advantages (build speed and the Hard start-money bonus) are unchanged. Computer players on the classic AI in a skirmish, and those in campaign missions, play as before.

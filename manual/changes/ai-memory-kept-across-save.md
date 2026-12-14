---
title: Computer players remember what they saw across a save
category: fix
release: 26.12.14
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

Under the Definitive rules, after you load a skirmish or network save, the computer still knows the ground it had scouted, the enemy units it had seen lately and the enemy buildings it had found. Before, a loaded game left the computer knowing none of it, so it searched again ground it had already explored and forgot bases it had already found. A save made before this release loads with the computer knowing nothing, as before, and it starts looking again from there. Campaign missions keep their previous behaviour. This changes the simulation after a load under the Definitive rules.

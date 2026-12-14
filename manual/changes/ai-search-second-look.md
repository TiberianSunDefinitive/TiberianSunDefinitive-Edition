---
title: Computer players find bases behind walls and under a stealth generator, and their scouts no longer stall
category: fix
release: 26.12.14
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

In skirmish and network matches under the Definitive rules, a computer player's search no longer drops a possible start that a ring of walls has closed off: its scout looks from as close as it can get, and an enemy wall it sees there makes that start its best guess, so its attack teams go there and break in. A start the scout could not see clearly (walls in the way, or a stealth generator possible there later in the match) gets a second look from a unit that can settle it: an aircraft or a unit that sees over walls, or a Mobile Sensor Array that deploys within reach of the start. A scout that keeps failing to get somewhere, or stands still while it should be moving, is called home and replaced instead of trying the same place again and again. An aircraft built as a scout leaves its pad at once and counts a start as looked at once it has flown over it. The first scout of a match is one of the units the match started with; after that it is a fast unit, and if a computer still has sent no scout long after the start, an idle armed unit goes. Campaign missions keep their previous behaviour. This changes the simulation under the Definitive rules.

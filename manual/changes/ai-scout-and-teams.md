---
title: Computer players send a scout and keep their attack teams from waiting in the open
category: fix
release: 26.12.14
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

In skirmish and network matches under the Definitive rules, a computer player now sends a scout of its own at the start of the match: one of its starting units, or an idle fast unit, or else the cheapest fast unit it can build (a Wolverine for GDI, an Attack Buggy for Nod), ordered as soon as a factory can build it. No attack team, base defence or King of the Hill hill takes the scout away. The scout moves rather than fights, and turns back home when it is hit. A lost scout is replaced at once, then after one, two and four game minutes while it learns nothing new; a scout lost near a possible start or near an enemy base it came upon counts as news and is replaced at once, but a scout lost while only taking another look at a base already found never does. After two scouts are lost on the same way, the next one is a hover unit or an aircraft, or a small armed group. With no factory or no money left, an idle armed unit goes, never a harvester or the construction vehicle.

Attack teams and hunters that know of no target now head for the computer's best guess of where an enemy is, and several teams of one computer spread over different possible starts instead of all heading for the same one. An attack team that runs out of time or finds nothing at its goal goes home and breaks up there instead of standing in the middle of the map. Campaign missions, Sole Survivor, Disc Arena, Orbital Drop and Horde Defence keep their previous behaviour. This changes the simulation under the Definitive rules.

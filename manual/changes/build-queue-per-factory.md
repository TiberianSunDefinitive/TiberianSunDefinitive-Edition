---
title: A build queue for each factory, on by default
category: feature
release: 26.11.5
targets:
- type: system
  id: production
  effect: changed
- type: system
  id: sidebar
  effect: changed
---

The "Multiple build queues" rule, added in 0.2.12 and off by default, is now on by default under the Definitive rules in skirmish, LAN and CnCNet games, and the host can still switch it off in the lobby. Campaign missions follow a new row in the options menu, Gameplay, "Campaign queue per factory" (`[Options] CampaignBuildQueues=`, on by default), read when a mission starts and saved with the game. With the rule on, each human player's construction yard, barracks, war factory and helipad has its own queue, and the queues run side by side. Queue 1 belongs to the primary factory of its kind and the others to the remaining buildings in the order the game holds them, usually the order they were built. A vehicle, infantry unit or aircraft leaves from the building of the queue that built it, and clicking one of your factory buildings switches the sidebar to its tab and queue. Computer players keep one queue per kind. This changes the simulation under the Definitive rules; saves made before 0.2.12 load with the rule off. This record supersedes "off by default" in the 0.2.12 record, Multiple build queues lobby rule.

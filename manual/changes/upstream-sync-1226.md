---
title: Sync upstream fixes, aircraft AttackController and Salvo, AIRepairBaseNodes, and hospital queuing
category: feature
release: 26.12.20
targets:
- type: key
  id: AttackController
  effect: added
- type: key
  id: Salvo
  effect: added
- type: key
  id: AIRepairBaseNodes
  effect: added
- type: key
  id: CurleyShuffle
  effect: changed
credit:
- Kirill Andriiashin
- JoyfulShush
---

Aircraft types accept `AttackController=` (`Auto`, `Hover`, `Shuffle`, `Strafe`) and `Salvo=` (shots or strafing attempts per round of ammunition). Hovering aircraft with `CurleyShuffle=no` or `AttackController=Hover` now spend one round of ammunition at the end of each salvo instead of firing without spending rounds, and queued orders given during a strafing pass are preserved when the pass ends.

`[AI] AIRepairBaseNodes=yes` lets computer houses repair structures they build during a campaign. Injured or non-elite infantry can queue outside a busy hospital or armory, and negative `Ammo` on an armory allows unlimited promotions. Loaded aircraft transports and carryalls in flight over a structure can receive the deploy order, while empty transports and non-garrisoned structures ignore it. INI decimal reads use double precision, objects with no active mission read default mission settings, and airborne non-aircraft units keep refreshing Fog of War sight.

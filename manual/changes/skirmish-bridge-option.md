---
title: Start every game from its own settings
category: fix
release: 26.12.20
targets:
- type: key
  id: BridgeDestruction
  effect: changed
- type: key
  id: BaseUnit
  effect: changed
- type: system
  id: leaving-a-match
  effect: changed
---

A skirmish with bridge destruction off no longer leaves bridges indestructible in the skirmishes after it. A skirmish and a match from the classic network lobby start with building beside allies off and with the computer taking over the base of a player who leaves, whatever a save loaded before held and whatever `[HostGame] AITakeover=` in `SUN.INI` says.

A saved game loaded right after the program starts takes `BaseUnit=` and the `SelfHeal...` values from the rules again. Before, Nod's MCV did not count as a base unit there, and a captured civilian hospital or repair bay healed at the built-in pace.

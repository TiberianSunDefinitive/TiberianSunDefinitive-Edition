---
title: Computer players defend their base with one measured group
category: feature
release: 26.12.14
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

In skirmish and network matches, a computer player now treats every attack on its base within a short time as one fight, including attacks on its units inside the base, such as a harvester unloading at its refinery. It answers with one group about as strong as the attack it can see, and never sends more than half of its free army unless its construction yard or a factory is hit. If that group loses, it does not keep sending more of the same: it either sends everything it has left once, or holds its units at its defensive structures and builds units that are good against the attacker. Defenders chase no further than about 15 cells from the base and then go back to where they were. When its base is shot from out of sight, the computer sends its defenders to where the fire came from, within that same distance. Attack groups already on their way and units on special duty (such as on a King of the Hill hill) are no longer pulled back to defend. Campaign missions keep their previous behaviour.

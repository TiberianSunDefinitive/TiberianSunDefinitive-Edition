---
title: GDI computer defence pool teams fill again
category: fix
release: 26.12.13
targets:
- type: system
  id: ai-team-production
  effect: changed
- type: key
  id: SkirmishGroup
  effect: added
---

Six GDI defence pool team types in `AI.INI` (the Easy hover, jumpjet infantry, titan, wolverine and light infantry pools, and the disc thrower pool that both the Medium and the Hard computer use) carried `Group=-40094`, a value from the original data. A team recruits only units of its own group and new units have group -1, so these teams never gained a member: the computer built a unit or two for them that then stood idle, and each team was dissolved empty after `DissolveUnfilledTeamDelay`. Because the computer waits for `MinimumAIDefensiveTeams` defence teams before it raises an attack team, an Easy GDI computer was slow to raise attack teams. In skirmish and multiplayer these pools now fill: the six team types keep `Group=-40094` and gain `SkirmishGroup=-1`, a new team-type key that replaces `Group` in every game that is not a campaign mission. The campaign keeps `Group=-40094` and plays as before; with `Group=-1` there, the pools took placed base guards from several Nod missions with a GDI computer (NOD7A, NOD9B and others) and changed how those missions play. Every player in a match needs the same `AI.INI`.

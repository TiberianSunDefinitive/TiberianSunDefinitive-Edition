---
title: Skirmish commanders remember your habits across matches
category: feature
release: 26.12.15
targets:
- type: system
  id: ai-team-production
  effect: changed
- type: key
  id: RememberHabits
  effect: added
---

In standard single-player skirmish matches lasting at least ten game minutes, computer players now remember the habits their own units actually saw of you across matches — when your first attacks usually arrive, whether you lean on infantry, vehicles, aircraft, artillery, stealth or engineers, whether you raid harvesters early, how fast you expand, and whether you usually strike from the front, a flank, behind, or by air. Named GDI and Nod commanders can be chosen per computer seat on the skirmish setup screen (or left on automatic or generic pooled memory), where each seat shows how many matches it remembers and what it expects, and the score screen notes what stood out at the end of an eligible match. Before sightings in the new match take over, Medium and Hard commanders use that memory gently (up to 15% influence on Medium and 30% on Hard after three or more matches, 0% on Easy) to watch an expected flank and slightly favour dual-use early teams while still waiting for real sightings before committing heavy single-purpose counters. A Commander Dossier screen beside the Service Record shows everything noted so far, each commander's win-loss record, and a Reset button that clears `COMMANDERS.INI`, while "Computers remember your habits" under Gameplay options (`[Options] RememberHabits=yes`) turns cross-match memory on or off per profile. Campaign missions, network games, replays, observer games, and special modes never read or update this memory.

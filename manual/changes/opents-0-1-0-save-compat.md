---
title: Load OpenTS 0.1.0 saved games under 0.2.0
category: fix
release: 0.2.0
targets:
- type: format
  id: save-games
  effect: changed
---

OpenTS 0.1.0 saves list and load under 0.2.0. Members added after 0.1.0 —
`IsMPAIBaseNodes`, house `IsObserver` and `SpawnWaypoint`, session `CoachMode`
and `AITakeover`, misc `Session.ObiWan` and `Session.AIOnly`, and autosave ring
slots — are read only when the save stamp is 0.2.0 or newer. Session options
in a 0.1.0 save are read only for skirmish, matching how that build wrote them.
Older entries show as `(old)` in the load dialog. Vanilla Tiberian Sun saves
remain refused.

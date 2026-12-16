---
title: Run Horde Defence levels and timers on game time
category: fix
release: 26.12.17
targets:
- type: key
  id: LevelSeconds
  effect: changed
- type: key
  id: ClearedSeconds
  effect: changed
- type: key
  id: StuckSeconds
  effect: changed
---

Both Horde Defence modes now count every match time in game time, 15 game frames to the second, in skirmish and in network games alike: the build-up, rests, level length, the gaps between groups and air raids, stuck checks and the on-screen countdowns. A faster game speed brings levels sooner, a slower one later, and a paused game holds them. Until now a skirmish counted wall time, so levels came at the same real pace whatever the game speed. Horde saves made before this change still load and continue with the time they had left.

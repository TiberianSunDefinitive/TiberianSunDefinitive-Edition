---
title: Guard trigger text lookup, random sound waypoint bounds, and null tag triggers
category: fix
release: 0.2.37
targets:
- type: action
  id: TACTION_TEXT_TRIGGER
  effect: changed
- type: action
  id: TACTION_PLAY_SOUND_RANDOM
  effect: changed
---

Guarded `TAction_TEXT_TRIGGER` against missing `TUTORIAL.INI` ids, fixed `TAction_PLAY_SOUND_RANDOM`
to bound its waypoint list by element count (`ARRAY_SIZE`) instead of byte size and skip empty lists,
and guarded `TagClass` timer-reset hooks against null trigger pointers.

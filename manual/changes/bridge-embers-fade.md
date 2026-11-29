---
title: Broken bridge ends stop smouldering after a short time
category: fix
release: 26.11.26
targets:
- type: key
  id: DamageDetail
  effect: changed
---

In the GPU world view the embers, glow and smoke at the broken ends of a destroyed bridge span, and the ember specks on a broken bridge head tile, now last twenty seconds after the span broke and fade out over the last eight, instead of burning for the rest of the game. A bridge that is already broken when the map loads stays quiet.

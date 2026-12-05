---
title: Repaired bridge segments appear one after another
category: fix
release: 26.12.0
targets:
- type: key
  id: DamageDetail
  effect: changed
---

In the GPU world view in true colour, a bridge an engineer repairs no longer builds in as a scatter of glowing blocks. The restored segments appear whole, one after another every 0.2 seconds, starting with the segment nearest the repair hut. On a partly destroyed bridge only the missing segments take part: the deck that was still standing stays drawn, and the broken ends and damaged pieces become whole at once, as before. A segment's shadow appears with it.

The Damage detail row on the video options page turns it off, which restores the instant swap. Only the picture is staggered: the bridge is passable the moment the game says so, and maps, saves and the simulation are untouched.

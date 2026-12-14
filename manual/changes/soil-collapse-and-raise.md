---
title: Sinking and rising ground show a collapse or a settle
category: feature
release: 26.12.13
targets:
- type: key
  id: DamageDetail
  effect: changed
- type: key
  id: Deform
  effect: changed
- type: key
  id: CraterLevel
  effect: changed
- type: key
  id: PaveLevels
  effect: changed
---

In the GPU world view, ground that changes height in play no longer jumps to its new shape in one frame. Where a crater lowers the ground (a warhead with `Deform=`, an ion storm bolt, a meteor, or the pit of a veinhole monster placed during a mission), the old surface stays on screen for about a second, trembles and cracks, then drops into the hole in slabs while the new ground shows beneath; a dust ring spreads on the ground round it, and a low dust bank gathers over the hole and drifts off with the weather's wind for about ten seconds. Where the ground rises, and on every cell the pavement levelling tool reshapes, the new surface heaves up a few pixels, cracks, and settles with a small rebound while low earth and dust puffs roll out round it and clods tumble off its edges.

The Damage detail row on the video options page turns it off. The map change, passability, saves, replays and the simulation are untouched.

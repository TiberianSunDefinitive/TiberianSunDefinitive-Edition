---
title: Intensify Blue Tiberium field and loaded-harvester explosions
category: feature
release: 26.12.18
targets:
- type: system
  id: tiberium
  effect: changed
- type: system
  id: destruction-and-debris
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

Under the Definitive ruleset, Blue Tiberium chain reactions detonate single-stage crystal overlays as well as multi-stage patches from stage 1 upward, propagate across neighboring cells in 4 to 16 frames, and throw explosive `Debris` crystal shards. Destroyed `TiberiumExplosive=yes` vehicles carrying Blue Tiberium scale their blast radius up to three cells with load share, launch crystal shards and delayed perimeter blasts, restore spilled cargo cleared by the initial detonation, and set delayed fuses on half of the spilled Blue Tiberium cells.

In the GPU world view, explosion shockwaves propagate as anisotropic, terrain-impeded 3D dust surges with fleeting transonic condensation wisps and N-wave air refraction rather than closed radial rings, while Blue Tiberium field blasts, crystal shard impacts, and Blue-Tiberium-loaded harvester destructions draw blue crystalline plasma fireballs, cyan dynamic lights, pre-detonation crystal arcs on chained cells, faceted crystal shard wakes, and directional ruptured-hopper blowout plumes.

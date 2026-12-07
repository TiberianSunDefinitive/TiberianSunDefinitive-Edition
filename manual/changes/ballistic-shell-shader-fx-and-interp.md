---
title: Ballistic shell shader FX, infantry tick stepping, and underground dust suppression
category: feature
release: 26.12.5
targets:
  - type: key
    id: SmoothStructureAnims
    effect: changed
  - type: system
    id: projectile-flight
    effect: changed
  - type: system
    id: infantry-animation
    effect: changed
---

Replaces flat 2D artillery and Juggernaut shells (`155mm` and `Jugg90mm`) with GPU shader projectiles featuring trails, glow, and cast ground shadows, suppresses surface tracks, dust, and water wakes while vehicles travel underground, and reverts infantry walk frame smoothing and inter-tick motion interpolation so infantry step on simulation ticks while vehicles, aircraft, and projectiles continue to glide smoothly.

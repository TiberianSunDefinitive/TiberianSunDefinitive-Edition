---
title: Preserve speed, corner splines, and forward convoy flow on wheeled vehicles
category: fix
release: 26.12.4
targets:
- type: system
  id: movement-and-terrain
  effect: changed
- type: key
  id: SmoothTurning
  effect: changed
---

Wheeled vehicles on the Drive locomotor keep cruising speed across cell-boundary re-checks and mid-track
move updates, zeroing speed on straight-track completion only upon arrival or loss of navigation. Re-pathing
when the current and destination cells already match no longer cancels movement, and friendly movers following
another unit on a matching heading steer around it softly rather than entering reverse oscillation loops.
In the GPU world view, `SmoothTurning=` also retains 3-cell diagonal corner points on turn splines instead
of dropping the outer corner cell. Saves and network matches remain compatible and unchanged.

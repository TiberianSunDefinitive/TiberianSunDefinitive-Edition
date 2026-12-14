---
title: Lasers, railguns and cannon shells throw sharp sparks off what they hit
category: feature
release: 26.12.13
targets:
- type: key
  id: ImpactSparks
  effect: added
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, a vehicle or structure struck by a laser, a railgun, an energy weapon or a cannon shell throws
sharp sparks from the point where the shot meets it, on the side facing the shot. There are two kinds: hot orange-white
metal sparks that fly and fall, and thin blue-white electric arcs that crackle round the hit. Laser turrets and cannon
shells throw metal sparks; the Obelisk, railguns and plasma throw both. An Ion Cannon strike crackles on every vehicle
and structure caught in its blast, an EMP pulse on every vehicle and structure it disables, and the Firestorm wall and a
Floater's discharge crackle where they strike. A beam held on its target keeps sparking for as long as it is drawn.
Only the target a shot lands on sparks: a neighbour caught in the blast does not, and a shot on open ground throws
none. Infantry, the ground and hidden or shrouded targets get none; bullets keep their ricochets, and missiles,
grenades, flame and gas add none.

The "Impact sparks" row on the second Video page (Animation and destruction) sets `[Video] ImpactSparks=` in `SUN.INI`:
`Off`, `Normal` (default) or `Strong`. Only what is drawn changes; saves, replays and multiplayer checksums are unchanged.

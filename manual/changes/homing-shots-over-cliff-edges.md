---
title: Cyborg Commando shots and other missiles no longer burst on the cliff between shooter and target
category: fix
release: 26.12.15
targets:
- type: system
  id: projectile-flight
  effect: changed
---

The Cyborg Commando's plasma shot and the other homing projectiles (rocket soldiers, Attack Cycle, Stealth Tank, Hover MLRS, Cyborg Reaper, Orca and Banshee missiles) fly a straight line to a nearby target and burst on any ground they meet. A shot from the foot of a cliff at a target on top hit the cliff face, and a shot from a cliff top at a target below hit the plateau edge. They now follow the railgun's rule: only ground that rises above both the shooter's and the target's ground by more than half a level stops them. A railgun, or a projectile that flies straight at its target, treats a target behind such a ridge as out of range, so the unit moves to a clear shot instead of firing into the rock. This changes which shots hit, so games are not compatible with older builds; saves from older builds still load.

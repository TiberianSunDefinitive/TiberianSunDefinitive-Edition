---
title: Vehicle idle animations
category: feature
release: 0.2.1
targets:
- type: system
  id: v2-shell
  effect: changed
---

A vehicle that has stood idle in view for 12 seconds now and then moves on the spot: subtle
motions every 30 to 45 seconds (a turret scans to one side and back, a hull settles on its
suspension, a hover craft drifts, a walker shifts its weight), and every 3 to 5 minutes a
character piece, such as the Titan jogging on the spot, the Wolverine moonwalking, the Attack
Buggy spinning a doughnut or the Attack Cycle pulling a wheelie. Only one character piece plays
on screen at a time. Any order, target or hit ends a motion at once. It is drawing only: the
game plays the same with it on or off, in every ruleset and online. `[Video]
VehicleIdleAnimations=` (`All`, `Subtle` or `Off`; default `All`), also the row "Vehicle idle
animations" in the Quality group of the Video options page, chooses it. `IDLEANIM.INI` in the
game folder sets the rates and which unit types play which motions; without it the built-in
table applies.

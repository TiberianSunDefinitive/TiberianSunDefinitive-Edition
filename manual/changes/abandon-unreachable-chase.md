---
title: Stop chasing targets that terrain puts out of reach
category: feature
release: 0.2.0
targets:
- type: system
  id: target-selection
  effect: changed
---

A ground unit drops its target when no spot it could fire from is reachable in
its movement zone, for example a target on a cliff it cannot climb or on water
it cannot cross, and that has stayed true for `[General] ApproachGiveUpFrames=`
game frames. The code default is `180` (about 12 seconds); `0` never gives up.
The unit then guards, and it does not pick the same target up again or
retaliate against it for about a minute unless the target comes within weapon
range. A target that only moves, flees or is blocked by other units is not
dropped. Jumpjets and aircraft are not affected. A new order from the owner
restarts the timer.

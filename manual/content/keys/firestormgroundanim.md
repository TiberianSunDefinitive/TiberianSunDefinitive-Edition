---
key: FirestormGroundAnim
summary: The animation a raised firestorm wall creates when what it catches is at or below 100 leptons above the ground.
see_also: ["system:laser-fences"]
when_omitted:
  kind: value
  value: none
---

It is created at the wall section's own position rather than the victim's, centered and drawn in front of it, and it runs its animation type's own [`LoopCount`](/keys/loopcount/), which is a single repetition unless the type sets one. [`FirestormAirAnim`](/keys/firestormairanim/) is the alternative taken above that height and covers which paths create either.

The [approach sweep](/systems/laser-fences/#what-a-raised-section-destroys) is the one lethal path that produces no animation at all: something destroyed while walking toward a raised section, rather than in its cell, dies without either of these.

With the key unset whatever the wall catches at or below that height goes without an animation.

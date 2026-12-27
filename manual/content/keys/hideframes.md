---
key: HideFrames
summary: "The number of pictures a sprite creature hides with, per facing."
see_also: [StartHideFrame, WildBehavior, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "0"
---

Set in a unit type's art section. The block follows the attack frames; picture 0 is almost up and the last one is hidden. It plays backwards when the creature comes up. Each picture lasts 4 frames. Without the block a `WildBehavior=Ambush` type stays up.

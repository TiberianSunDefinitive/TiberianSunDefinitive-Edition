---
key: FirestormActiveAnim
summary: The animation a raised firestorm wall section carries while it is not part of a straight run.
see_also: ["system:laser-fences"]
when_omitted:
  kind: value
  value: none
---

The animation is created half a cell up and to the left of the section, centered and drawn in front of it, and it inherits the section's fogged state. A section takes one when its house has [raised the wall](/systems/laser-fences/#raising-and-lowering-the-wall) and its connection shape is neither of the two straight runs — north-to-south and east-to-west — so corners, tees, crossings and isolated sections are lit and a plain stretch of wall is not. A refresh that finds a section already carrying one removes it rather than leaving it in place, so a section refreshed twice in a row ends up unlit.

With the key unset no section carries this animation, and what a raised wall destroys does not change.

---
key: FirestormIdleAnim
summary: The animation a raised firestorm wall section flickers over itself at random.
see_also: ["system:laser-fences"]
when_omitted:
  kind: value
  value: none
---

Every eighth frame, a section whose house has [raised the wall](/systems/laser-fences/#raising-and-lowering-the-wall) and whose connection shape is neither of the two straight runs rolls a one-in-sixteen chance to start one. It is drawn half-transparent, nearly three cells up and to the left of the section, and only one is carried at a time — the roll is skipped while the previous one is still playing.

With the key unset this animation is never started, and what a raised wall destroys does not change.

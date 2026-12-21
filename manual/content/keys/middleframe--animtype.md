---
key: MiddleFrame
scope: animtype
summary: "Explicit frame list where animation Middle effects run."
when_omitted:
  kind: computed
  note: "Omitted uses the loaded shape's Biggest frame."
---

An explicit list overrides automatic `Biggest` timing; an empty list disables Middle effects while preserving start sound. Values `< -1` are dropped, `-1` resolves to half the usable frame count after image load, and duplicates are removed. Frame `0` fires once per type start.

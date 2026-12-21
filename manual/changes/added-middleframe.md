---
title: Animation MiddleFrame list
category: feature
release: 26.12.18
targets:
  - type: key
    id: MiddleFrame
    effect: added
---

An explicit list overrides automatic `Biggest` timing; an empty list disables Middle effects while preserving start sound. Values `< -1` are dropped, `-1` resolves to half the usable frame count after image load, and duplicates are removed. Frame `0` fires once per type start.

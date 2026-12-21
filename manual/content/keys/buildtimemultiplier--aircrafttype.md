---
key: BuildTimeMultiplier
scope: aircrafttype
summary: "Per-type multiplier applied to production build time."
when_omitted:
  kind: value
  value: "1.0"
---

Scales the calculated build time by this factor while leaving the integer untouched at the default `1.0`. Non-positive or non-finite values fall back to `1.0`; values above `1000.0` clamp to `1000.0`, positive results floor at `1`, and overflowing products clamp to `INT_MAX`.

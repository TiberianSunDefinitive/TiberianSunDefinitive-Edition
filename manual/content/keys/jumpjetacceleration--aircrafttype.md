---
key: JumpjetAcceleration
scope: aircrafttype
summary: "Per-type jumpjet acceleration override."
when_omitted:
  kind: inherited
  note: "Uses [JumpjetControls] Acceleration."
---

Overrides `[JumpjetControls] Acceleration` for this techno type. Braking uses `1.5x` this rate. Negative values clamp to `0.0`.

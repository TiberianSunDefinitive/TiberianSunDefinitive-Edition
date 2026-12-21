---
key: JumpjetClimb
scope: aircrafttype
summary: "Per-type jumpjet vertical climb and descent rate override."
when_omitted:
  kind: inherited
  note: "Uses [JumpjetControls] Climb."
---

Overrides `[JumpjetControls] Climb` for this techno type. Negative values clamp to `0.0`.

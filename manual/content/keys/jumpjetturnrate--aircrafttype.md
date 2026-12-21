---
key: JumpjetTurnRate
scope: aircrafttype
summary: "Per-type jumpjet turning rate override."
when_omitted:
  kind: inherited
  note: "Uses [JumpjetControls] TurnRate."
---

Overrides `[JumpjetControls] TurnRate` for this techno type. Negative values clamp to `0`.

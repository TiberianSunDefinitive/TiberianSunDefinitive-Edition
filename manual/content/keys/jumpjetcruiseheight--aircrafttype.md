---
key: JumpjetCruiseHeight
scope: aircrafttype
summary: "Per-type jumpjet cruising altitude override, in leptons."
when_omitted:
  kind: inherited
  note: "Uses [JumpjetControls] CruiseHeight."
---

Overrides `[JumpjetControls] CruiseHeight` for this techno type. Values below `1` clamp to `1`.

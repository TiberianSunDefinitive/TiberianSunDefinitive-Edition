---
key: JumpjetCloakDetectionRadius
scope: aircrafttype
summary: "Per-type jumpjet cloak detection radius override, in cells."
when_omitted:
  kind: inherited
  note: "Uses [JumpjetControls] CloakDetectionRadius."
---

Overrides `[JumpjetControls] CloakDetectionRadius` for this techno type. `0` checks only the unit's cell; negative values skip the shimmer scan.

---
key: TransformsInto
scope: unittype
summary: "Vehicle type that this vehicle transforms into when deployed without `DeploysInto`."
when_omitted:
  kind: value
  value: "none"
---

Building deployment via `DeploysInto` takes priority when both keys are set. Preserves position, facings, health ratio, veterancy, group, biases, ammo (clamped), tag, limpet state, selection, and valid targets. Counts toward the source type's `BuildLimit`.

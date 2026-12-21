---
key: BuiltAt
scope: aircrafttype
summary: "Restricts which factory building types can produce this techno type."
when_omitted:
  kind: computed
  note: "Any matching non-exclusive factory can build this type."
---

Comma-separated list of building type INI names. When non-empty, only listed factories (including factories with `ExclusiveFactory=yes`) may produce this type. Applies to aircraft, buildings (Construction Yards), infantry, and vehicles.

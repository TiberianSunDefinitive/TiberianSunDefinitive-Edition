---
key: ExclusiveFactory
scope: buildingtype
summary: "Restricts a factory building to techno types that explicitly list it in `BuiltAt=`."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, techno types without a `BuiltAt=` list cannot be produced at this factory. Techno types with a `BuiltAt=` list must include this building to build here.

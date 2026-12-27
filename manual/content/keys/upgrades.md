---
key: Upgrades
summary: How many upgrade plugs the structure accepts.
see_also: ["system:power"]
when_omitted:
  kind: value
  value: "0"
---

A structure accepts plugs until the count is reached, and each plug it holds contributes its own [`Power=`](/keys/power/#scope-buildingtype), weapon and superweapon to the host. Reading this value also decides how many `PowerUp1Anim` through `PowerUp<n>Anim` art entries, with their damaged forms and offsets, are read for the type.

```ini title="rules.ini"
[MYPOWR]   ; example power plant that accepts one turbine
Upgrades=1

[MYTURBINE] ; example turbine plug
PowersUpBuilding=MYPOWR
Power=50
```

Three plugs is the limit. A larger value is read as `3` and a negative one as `0`.

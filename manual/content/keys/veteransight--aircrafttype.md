---
key: VeteranSight
scope: aircrafttype
label: Sight of a veteran of this type
see_also: [EliteSight, Sight, "system:map-visibility"]
when_omitted:
  kind: context-dependent
  note: "A veteran sees as far as Sight."
---

A count of cells that takes the place of [`Sight`](/keys/sight/) once the object is a veteran. An elite uses it as well, unless the type sets [`EliteSight`](/keys/elitesight/). Zero or less is the same as leaving the key out.

Everything that changes sight range applies to it as it does to `Sight`: the height bonus, the `SIGHT` ability with [the multiplier of the same name](/keys/veteransight/#scope-global-rules) under `[General]`, and the cap of ten cells. A type whose veterans have the `SIGHT` ability therefore gets both.

```ini title="rules.ini"
[MYSCOUT] ; example UnitType
Sight=6
VeteranSight=7
EliteSight=9
```

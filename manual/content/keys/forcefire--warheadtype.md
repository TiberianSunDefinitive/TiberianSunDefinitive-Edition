---
key: ForceFire
scope: warheadtype
label: Warhead force-fire armor permissions
summary: Comma-separated boolean list controlling whether force-fire orders are permitted against each registered armor type.
when_omitted:
  kind: value
  value: "yes"
---

Lists booleans in armor registry order (built-in `none`, `wood`, `light`, `heavy`, `concrete`, followed by any custom `[ArmorTypes]` entries). A `no` entry blocks force-fire targeting with this warhead against that armor. Individual entries can also be overridden with `ForceFire.<ArmorName>=` and inherit through `BaseArmor` when omitted.

```ini title="rules.ini"
[DummyWH]
ForceFire=yes,yes,no,no,yes
ForceFire.Reactive=no
```

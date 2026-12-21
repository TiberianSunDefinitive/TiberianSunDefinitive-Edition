---
key: PassiveAcquire
scope: warheadtype
label: Warhead passive-acquisition armor permissions
summary: Comma-separated boolean list controlling whether units passively acquire targets with each registered armor type.
when_omitted:
  kind: value
  value: "yes"
---

Lists booleans in armor registry order (built-in `none`, `wood`, `light`, `heavy`, `concrete`, followed by any custom `[ArmorTypes]` entries). A `no` entry suppresses passive target acquisition with this warhead against that armor. Individual entries can also be overridden with `PassiveAcquire.<ArmorName>=` and inherit through `BaseArmor` when omitted.

```ini title="rules.ini"
[AntiAirWH]
PassiveAcquire=yes,no,no,no,no
```

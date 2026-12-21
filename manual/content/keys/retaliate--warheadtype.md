---
key: Retaliate
scope: warheadtype
label: Warhead retaliation armor permissions
summary: Comma-separated boolean list controlling whether units retaliate with this warhead against each registered armor type.
when_omitted:
  kind: value
  value: "yes"
---

Lists booleans in armor registry order (built-in `none`, `wood`, `light`, `heavy`, `concrete`, followed by any custom `[ArmorTypes]` entries). A `no` entry prevents automatic retaliation with this warhead against attackers wearing that armor. Individual entries can also be overridden with `Retaliate.<ArmorName>=` and inherit through `BaseArmor` when omitted.

```ini title="rules.ini"
[LightWH]
Retaliate=yes,yes,yes,no,no
```

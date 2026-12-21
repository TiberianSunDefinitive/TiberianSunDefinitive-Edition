---
key: SortSuperWeaponsByRecharge
scope: global-rules
label: Sort super weapons by recharge time
summary: Orders super weapon cameos without CameoSortOrder by ascending recharge time.
see_also: ["CameoSortOrder"]
when_omitted:
  kind: value
  value: "no"
---

Read from `[General]` in `RULES.INI`. When `yes`, super weapon cameos lacking an explicit `CameoSortOrder=` sort by ascending `RechargeTime`, breaking ties by rules index.

```ini title="rules.ini"
[General]
SortSuperWeaponsByRecharge=yes
```

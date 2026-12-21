---
key: CameoSortOrder
scope: superweapontype
label: Super weapon cameo sort priority
summary: Explicit integer priority placing this super weapon ahead of implicit sidebar ordering.
see_also: ["SortSuperWeaponsByRecharge"]
when_omitted:
  kind: computed
  note: "Falls back to optional recharge-time order and rules order."
---

Read from the super weapon type's `RULES.INI` section. Items specifying `CameoSortOrder=` sort ahead of omitted items in ascending integer order, with ties broken by optional recharge-time order and rules order.

```ini title="rules.ini"
[MultiMissileSpecial]
CameoSortOrder=5
```

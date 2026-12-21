---
key: CameoSortOrder
scope: aircrafttype
label: Techno cameo sort priority
summary: Explicit integer priority placing this techno type ahead of implicit sidebar group ordering.
see_also: ["SortSuperWeaponsByRecharge"]
when_omitted:
  kind: computed
  note: "Falls back to group, tech level, cost, kind, and rules order."
---

Read from the techno type's `RULES.INI` section. Items specifying `CameoSortOrder=` sort ahead of omitted items in ascending integer order, with ties broken by group, tech level, cost, kind, and rules order.

```ini title="rules.ini"
[E1]
CameoSortOrder=10
```

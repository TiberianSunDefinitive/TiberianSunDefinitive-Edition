---
key: Retaliate
scope: mission-behavior
label: Mission retaliation permission
summary: Whether an object in this mission fires back at whatever damages it.
when_omitted:
  kind: value
  value: "yes"
---

Controls whether an object assigned to this mission acquires an attacker in response to damage. At `no`, the object keeps its orders and absorbs the hit without retaliating (except against a `Veinhole=yes` warhead when not already traveling under human orders).

```ini title="rules.ini"
[Sleep]
Retaliate=no
```

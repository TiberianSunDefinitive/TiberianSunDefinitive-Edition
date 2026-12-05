---
key: PlayerReturnFire
summary: Lets human-owned objects fire back automatically outside the guard missions.
see_also: ["system:target-selection"]
when_omitted:
  kind: value
  value: "no"
---

At `no`, a human-owned aircraft answers damage only while its current mission is Guard, Area Guard or Patrol. A human-owned vehicle or soldier does not read the key: it answers whenever it is free to, as [target selection](/systems/target-selection/#retaliation) sets out. At `yes` that mission restriction is lifted and any human-owned object that clears the remaining retaliation tests answers.

```ini title="rules.ini"
[CombatDamage]
PlayerReturnFire=yes
```

Buildings are exempt from that mission restriction, but the setting reaches them on a second path: a damaged human-owned building left idle acquires its attacker directly only at `yes` — unless the attacker is an aircraft, which it answers regardless. A computer house never consults the setting on either path.

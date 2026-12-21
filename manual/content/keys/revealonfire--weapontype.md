---
key: RevealOnFire
scope: weapontype
label: Reveal spawner on fire
summary: Reveals a hidden aircraft spawner to the human target house when its spawner weapon fires.
see_also: ["Spawner", "Spawns"]
when_omitted:
  kind: value
  value: "no"
---

Read from the weapon's `RULES.INI` section. When `yes` on a `Spawner=yes` weapon, firing checks visibility rules for the target house and reveals a two-cell radius around the firing spawner to that target house (and records the shot in `Explored`).

```ini title="rules.ini"
[HornetLauncher]
Spawner=yes
RevealOnFire=yes
```

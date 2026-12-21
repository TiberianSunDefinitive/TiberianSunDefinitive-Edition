---
key: Spawner
scope: weapontype
label: Spawner weapon
summary: Marks a weapon as launching aircraft from the firing unit's spawner bay instead of a projectile.
see_also: ["Spawns", "SpawnsNumber"]
when_omitted:
  kind: value
  value: "no"
---

Read from the weapon's `RULES.INI` section. When `yes`, firing checks spawner configuration and ion-storm sensitivity and assigns the target to the owner's spawner bay instead of spawning a bullet.

```ini title="rules.ini"
[HornetLauncher]
Spawner=yes
```

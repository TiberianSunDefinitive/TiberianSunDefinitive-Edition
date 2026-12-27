---
key: AttackController
scope: aircrafttype
label: "Aircraft type attack controller"
summary: "Selects whether an aircraft hovers, shuffles between salvos, or strafes regardless of projectile settings."
when_omitted:
  kind: value
  value: "Auto"
---

Selects how an aircraft performs attacks. Accepted values (case-insensitive) are `Auto`, `Hover`, `Shuffle`, and `Strafe`:

- `Auto`: projectile settings (`ROT<=1` and visible) decide strafing, and per-type [`CurleyShuffle=`](/keys/curleyshuffle/#scope-aircrafttype) or [`[General]` `CurleyShuffle=`](/keys/curleyshuffle/#scope-global-rules) decides shuffling.
- `Hover`: fires successive salvos from one hovering position.
- `Shuffle`: picks a new hovering firing position after each salvo.
- `Strafe`: fires while flying straight over the target even when the weapon uses a guided or invisible projectile.

```ini title="rules.ini"
[ORCA] ; AircraftType ID
AttackController=Strafe
```

Any value other than `Auto` overrides per-type and global `CurleyShuffle=`. Fixed-wing aircraft with `HTOL=yes` cannot hover, so `Hover` and `Shuffle` fall back to the projectile's strafing rule on those types while `Strafe` forces strafing runs.

---
key: Salvo
scope: aircrafttype
label: "Aircraft type salvo size"
summary: "How many shots or strafing attempts an aircraft gets for one round of ammunition."
when_omitted:
  kind: value
  value: "-1"
  note: "Zero and negative values give two shots per hovering salvo or five firing attempts per strafing pass."
---

A positive integer sets how many shots a hovering aircraft fires per round of [`Ammo`](/keys/ammo/) or how many firing attempts a strafing aircraft makes on each pass.

```ini title="rules.ini"
[ORCA] ; AircraftType ID
Salvo=3
```

One round of ammunition is spent when the salvo finishes, when the aircraft picks a new firing position or returns to base, or when a hovering aircraft with [`CurleyShuffle=no`](/keys/curleyshuffle/#scope-aircrafttype) changes targets. For hovering aircraft, [`AttackController=`](/keys/attackcontroller/#scope-aircrafttype) and `CurleyShuffle=` decide whether the aircraft moves between salvos.

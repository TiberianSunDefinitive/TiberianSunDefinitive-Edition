---
key: LockTurret
summary: Fixes a vehicle's turret over its hull, so the whole vehicle turns to aim.
see_also: ["Turret", "TurretArc"]
when_omitted:
  kind: value
  value: "no"
---

Only a UnitType reads the key, and only together with [`Turret=yes`](/keys/turret/): the turret model is still loaded and drawn, but it points where the hull points. The vehicle aims as one without a turret does: it brings its hull round onto the target before it fires, and only while it is stopped and holds no move order. A vehicle without a turret is always locked, whatever the key says.

A section that sets `Turret=` again in a later file without `LockTurret=` starts from a free turret. The Definitive rules use it for the Field Artillery, whose barrel is part of the carriage.

---
key: Spawned
scope: aircrafttype
label: "Suppress loss announcements"
see_also: ["Insignificant"]
when_omitted:
  kind: value
  value: "no"
---

```ini title="rules.ini"
[DRON]
Spawned=yes
```

Marks a unit, infantry, aircraft, or building type as spawned (`IsSpawned`). When `Spawned=yes`, `FootClass::Death_Announcement` suppresses EVA loss announcements ("Unit lost", "Harvester lost", "MCV lost", "Engineer lost") and the radar event when the player loses an object of this type, without hiding it from score/statistics the way [`Insignificant=yes`](/keys/insignificant/) does. Defaults to `no`.

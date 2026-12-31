---
key: FlareType
summary: Selects the kind of tactical flare an infantry unit carries.
see_also: [Flares]
when_omitted:
  kind: value
  value: ""
---

Read on an `InfantryType` in `rules.ini`. Accepts `IllumFlare` (`Illumination`, `Lighting`) or `EmergencyFlare` (`Emergency`, `Distress`). When omitted or unrecognized, the unit carries no tactical flare type even if `Flares` is set.

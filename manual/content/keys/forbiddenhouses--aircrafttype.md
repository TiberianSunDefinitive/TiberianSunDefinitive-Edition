---
key: ForbiddenHouses
scope: aircrafttype
summary: "Denylist of acting houses barred from producing or starting with this techno type."
when_omitted:
  kind: computed
  note: "No house denylist restriction is applied."
---

Comma-separated list of house type INI names matched against the house's acting country (`ActLike`). Listed houses cannot build or receive this type as a multiplayer starting unit, even if listed in `RequiredHouses=`.

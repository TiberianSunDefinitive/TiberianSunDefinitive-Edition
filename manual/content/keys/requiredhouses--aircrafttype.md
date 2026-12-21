---
key: RequiredHouses
scope: aircrafttype
summary: "Allowlist of acting houses permitted to produce or start with this techno type."
when_omitted:
  kind: computed
  note: "No house allowlist restriction is applied."
---

Comma-separated list of house type INI names matched against the house's acting country (`ActLike`). When non-empty, only listed houses pass. `ForbiddenHouses=` takes precedence if a house appears in both lists.
